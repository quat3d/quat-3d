//! Landing an import (#293): a staged directory replaces the destination in
//! one step, and only an earlier import may be replaced.
//!
//! The swap renames the old destination aside, renames the staged one in,
//! and deletes the old one only once the caller commits (after the credits
//! line is written). Any failure before the commit puts the old directory
//! back, so a failed import never loses or half-deletes an earlier one.

use std::io;
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicU64, Ordering};

use serde::Deserialize;

use super::{ImportError, io_err};
use crate::assets::paths::slash_path;

/// What every `provenance.json` the importer writes says in `imported_by`.
const IMPORTED_BY_PREFIX: &str = "quat-mcp ";

#[derive(Deserialize)]
struct Marker {
    #[serde(default)]
    imported_by: String,
}

/// Whether `dir` holds an earlier `asset_import`: its `provenance.json`
/// parses and names quat-mcp as the importer.
fn is_import(dir: &Path) -> bool {
    std::fs::read(dir.join("provenance.json"))
        .ok()
        .and_then(|bytes| serde_json::from_slice::<Marker>(&bytes).ok())
        .is_some_and(|m| m.imported_by.starts_with(IMPORTED_BY_PREFIX))
}

/// Checks that `target` (at the project-relative `dest`) may be written:
/// it does not exist, or `overwrite` is set and it is an earlier import.
///
/// # Errors
/// [`ImportError::Exists`] for an import without `overwrite`;
/// [`ImportError::NotAnImport`] for anything else in the way.
pub fn check_target(target: &Path, dest: &Path, overwrite: bool) -> Result<(), ImportError> {
    let dest = || slash_path(dest);
    if !target.exists() {
        return Ok(());
    }
    if !target.is_dir() || !is_import(target) {
        return Err(ImportError::NotAnImport { dest: dest() });
    }
    if overwrite {
        Ok(())
    } else {
        Err(ImportError::Exists { dest: dest() })
    }
}

/// A landed import whose previous contents (if any) are kept aside until
/// [`Swap::commit`] or [`Swap::rollback`].
#[must_use = "commit or roll back the swap"]
pub(super) struct Swap {
    target: PathBuf,
    backup: Option<PathBuf>,
}

/// A free sibling name for `target`'s backup: `.<name>.<pid>-<n>.old`.
fn backup_path(target: &Path) -> PathBuf {
    static NEXT: AtomicU64 = AtomicU64::new(0);
    let name = target
        .file_name()
        .map(|n| n.to_string_lossy().into_owned())
        .unwrap_or_default();
    loop {
        let n = NEXT.fetch_add(1, Ordering::Relaxed);
        let candidate = target.with_file_name(format!(".{name}.{}-{n}.old", std::process::id()));
        if !candidate.exists() {
            return candidate;
        }
    }
}

/// Moves `staged` to `target` with `rename`, keeping what was at `target`
/// aside. On failure `staged` is removed and `target` is as it was.
/// Blocking.
///
/// # Errors
/// The failed rename (and, if even the restore fails, where the old
/// directory was left).
pub(super) fn swap_in(
    staged: &Path,
    target: &Path,
    rename: &impl Fn(&Path, &Path) -> io::Result<()>,
) -> Result<Swap, ImportError> {
    let discard_staged = || {
        let _ = std::fs::remove_dir_all(staged);
    };
    let backup = if target.exists() {
        let backup = backup_path(target);
        if let Err(e) = rename(target, &backup) {
            discard_staged();
            return Err(io_err(target)(e));
        }
        Some(backup)
    } else {
        None
    };
    if let Err(e) = rename(staged, target) {
        discard_staged();
        if let Some(backup) = &backup
            && let Err(restore) = rename(backup, target)
        {
            return Err(ImportError::Io {
                path: target.display().to_string(),
                source: io::Error::other(format!(
                    "{e}; the earlier import could not be restored ({restore}) and is at {}",
                    backup.display()
                )),
            });
        }
        return Err(io_err(target)(e));
    }
    Ok(Swap {
        target: target.to_owned(),
        backup,
    })
}

impl Swap {
    /// Keeps the new contents and deletes the old ones. Blocking. A backup
    /// that cannot be deleted is left as a hidden sibling and reported in
    /// the log; the import itself has succeeded.
    pub(super) fn commit(self) {
        if let Some(backup) = &self.backup
            && let Err(e) = std::fs::remove_dir_all(backup)
        {
            tracing::warn!(
                "asset_import: could not delete the replaced import at {}: {e}",
                backup.display()
            );
        }
    }

    /// Removes the new contents and puts the old ones back. Blocking.
    ///
    /// # Errors
    /// When the old directory cannot be restored (it stays at its backup
    /// path, which the error names).
    pub(super) fn rollback(self) -> Result<(), ImportError> {
        let removed = std::fs::remove_dir_all(&self.target);
        let Some(backup) = &self.backup else {
            return removed.map_err(io_err(&self.target));
        };
        let restored = if removed.is_ok() {
            std::fs::rename(backup, &self.target)
        } else {
            removed
        };
        restored.map_err(|e| ImportError::Io {
            path: self.target.display().to_string(),
            source: io::Error::other(format!(
                "{e}; the earlier import is at {}",
                backup.display()
            )),
        })
    }
}

#[cfg(test)]
mod tests {
    use std::cell::Cell;

    use super::*;

    fn dir_with(root: &Path, name: &str, file: &str, body: &str) -> PathBuf {
        let dir = root.join(name);
        std::fs::create_dir_all(&dir).unwrap();
        std::fs::write(dir.join(file), body).unwrap();
        dir
    }

    fn mark_import(dir: &Path) {
        std::fs::write(
            dir.join("provenance.json"),
            r#"{"imported_by": "quat-mcp 0.1.0 asset_import"}"#,
        )
        .unwrap();
    }

    fn entries(dir: &Path) -> Vec<String> {
        let mut out: Vec<String> = std::fs::read_dir(dir)
            .unwrap()
            .map(|e| e.unwrap().file_name().to_string_lossy().into_owned())
            .collect();
        out.sort();
        out
    }

    #[test]
    fn only_earlier_imports_may_be_replaced() {
        let root = tempfile::tempdir().unwrap();
        let dest = Path::new("assets/x");
        let missing = root.path().join("missing");
        assert!(check_target(&missing, dest, false).is_ok());

        let scenes = dir_with(root.path(), "scenes", "main.json", "{}");
        let err = check_target(&scenes, dest, true).unwrap_err();
        assert!(matches!(err, ImportError::NotAnImport { .. }), "{err}");
        // A provenance.json someone else wrote does not count.
        std::fs::write(scenes.join("provenance.json"), r#"{"source": "x"}"#).unwrap();
        assert!(matches!(
            check_target(&scenes, dest, true),
            Err(ImportError::NotAnImport { .. })
        ));
        let file = root.path().join("file.txt");
        std::fs::write(&file, "x").unwrap();
        assert!(matches!(
            check_target(&file, dest, true),
            Err(ImportError::NotAnImport { .. })
        ));

        let old = dir_with(root.path(), "old", "a.glb", "old");
        mark_import(&old);
        assert!(matches!(
            check_target(&old, dest, false),
            Err(ImportError::Exists { .. })
        ));
        assert!(check_target(&old, dest, true).is_ok());
    }

    #[test]
    fn swap_replaces_and_commit_deletes_the_old_contents() {
        let root = tempfile::tempdir().unwrap();
        let target = dir_with(root.path(), "target", "old.glb", "old");
        let staged = dir_with(root.path(), "staged", "new.glb", "new");
        let swap = swap_in(&staged, &target, &|a, b| std::fs::rename(a, b)).unwrap();
        assert_eq!(entries(&target), ["new.glb"]);
        swap.commit();
        assert_eq!(entries(root.path()), ["target"]);
    }

    #[test]
    fn rollback_restores_the_old_contents() {
        let root = tempfile::tempdir().unwrap();
        let target = dir_with(root.path(), "target", "old.glb", "old");
        let staged = dir_with(root.path(), "staged", "new.glb", "new");
        let swap = swap_in(&staged, &target, &|a, b| std::fs::rename(a, b)).unwrap();
        swap.rollback().unwrap();
        assert_eq!(entries(&target), ["old.glb"]);
        assert_eq!(entries(root.path()), ["target"]);

        // A fresh destination rolls back to nothing.
        let fresh = root.path().join("fresh");
        let staged = dir_with(root.path(), "staged", "new.glb", "new");
        swap_in(&staged, &fresh, &|a, b| std::fs::rename(a, b))
            .unwrap()
            .rollback()
            .unwrap();
        assert_eq!(entries(root.path()), ["target"]);
    }

    #[test]
    fn a_failed_rename_keeps_the_old_import() {
        for fail_at in [0, 1] {
            let root = tempfile::tempdir().unwrap();
            let target = dir_with(root.path(), "target", "old.glb", "old");
            let staged = dir_with(root.path(), "staged", "new.glb", "new");
            let calls = Cell::new(0);
            let rename = |a: &Path, b: &Path| {
                let n = calls.get();
                calls.set(n + 1);
                if n == fail_at {
                    Err(io::Error::other("simulated: file in use"))
                } else {
                    std::fs::rename(a, b)
                }
            };
            let err = swap_in(&staged, &target, &rename).err().unwrap();
            assert!(err.to_string().contains("simulated"), "{err}");
            assert_eq!(entries(&target), ["old.glb"], "fail_at {fail_at}");
            assert_eq!(entries(root.path()), ["target"], "fail_at {fail_at}");
        }
    }
}
