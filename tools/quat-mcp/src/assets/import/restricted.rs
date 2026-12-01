//! The project's registry of files that must never be committed (#338).
//! A commercial import's folder is git-ignored and its `provenance.json`
//! says it is not redistributable, but both live only in the importer's
//! working tree: a `git add -f` of the files alone would reach CI unseen.
//! Each such import therefore also appends its files' SHA-256 hashes and sizes
//! to `assets/.restricted-hashes`, a small committed file that
//! `scripts/check-commercial-assets.py` matches every tracked file against.

use std::collections::BTreeSet;
use std::path::Path;

use super::{FileRecord, ImportError, io_err};
use crate::assets::paths::slash_path;
use crate::content;

/// The registry, relative to the project root.
pub const RESTRICTED_HASHES_FILE: &str = "assets/.restricted-hashes";

/// Files smaller than this are not registered: they carry no asset content,
/// and an empty or near-empty file would match unrelated files.
pub const MIN_REGISTERED_BYTES: u64 = 64;

/// The registry line for `file` of the import at `dest`.
fn line(dest: &Path, file: &FileRecord) -> String {
    let path: String = slash_path(&dest.join(&file.path))
        .chars()
        .filter(|c| !c.is_control())
        .collect();
    format!("{} {} {path}", file.sha256, file.bytes)
}

/// Appends the hashes of `files` (the import at `dest`) to the project's
/// registry, creating it with its header; lines already there are not
/// repeated. Returns how many files are registered.
///
/// # Errors
/// Filesystem errors.
pub(super) async fn register(
    root: &Path,
    dest: &Path,
    files: &[FileRecord],
) -> Result<usize, ImportError> {
    // Concurrent imports in this process would drop each other's lines.
    static LOCK: tokio::sync::Mutex<()> = tokio::sync::Mutex::const_new(());
    let _guard = LOCK.lock().await;
    let path = root.join(RESTRICTED_HASHES_FILE);
    let mut text = match tokio::fs::read_to_string(&path).await {
        Ok(t) => t,
        Err(e) if e.kind() == std::io::ErrorKind::NotFound => {
            content::render_document("asset_restricted_hashes_header", serde_json::json!({}))
                .map_err(|e| ImportError::Io {
                    path: RESTRICTED_HASHES_FILE.to_owned(),
                    source: std::io::Error::other(e.to_string()),
                })?
        }
        Err(e) => return Err(io_err(&path)(e)),
    };
    let present: BTreeSet<&str> = text.lines().collect();
    let new: Vec<String> = files
        .iter()
        .filter(|f| f.bytes >= MIN_REGISTERED_BYTES)
        .map(|f| line(dest, f))
        .filter(|l| !present.contains(l.as_str()))
        .collect();
    let registered = files
        .iter()
        .filter(|f| f.bytes >= MIN_REGISTERED_BYTES)
        .count();
    if !text.is_empty() && !text.ends_with('\n') {
        text.push('\n');
    }
    for l in new {
        text.push_str(&l);
        text.push('\n');
    }
    tokio::fs::write(&path, text).await.map_err(io_err(&path))?;
    Ok(registered)
}

#[cfg(test)]
mod tests {
    use super::*;

    fn record(path: &str, bytes: u64, sha: char) -> FileRecord {
        FileRecord {
            path: path.to_owned(),
            bytes,
            sha256: sha.to_string().repeat(64),
        }
    }

    #[tokio::test]
    async fn imports_register_their_hashes_once() {
        let root = tempfile::tempdir().unwrap();
        std::fs::create_dir(root.path().join("assets")).unwrap();
        let dest = Path::new("assets/imported/local/army");
        let files = [
            record("FBX/Soldier.glb", 4096, 'a'),
            record("Textures/s.png", 900, 'b'),
            record("empty.txt", 0, 'c'),
        ];
        assert_eq!(register(root.path(), dest, &files).await.unwrap(), 2);
        // Importing again adds nothing new.
        assert_eq!(register(root.path(), dest, &files).await.unwrap(), 2);
        let text = std::fs::read_to_string(root.path().join(RESTRICTED_HASHES_FILE)).unwrap();
        assert!(text.starts_with('#'), "{text}");
        let entries: Vec<&str> = text.lines().filter(|l| !l.starts_with('#')).collect();
        assert_eq!(
            entries,
            vec![
                format!(
                    "{} 4096 assets/imported/local/army/FBX/Soldier.glb",
                    "a".repeat(64)
                ),
                format!(
                    "{} 900 assets/imported/local/army/Textures/s.png",
                    "b".repeat(64)
                ),
            ]
        );
    }
}
