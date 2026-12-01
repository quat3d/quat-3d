//! Project terrain texture sets (issue #295): a terrain material layer's
//! `texture` may name a folder of PBR maps under the project's `assets/`
//! (what `asset_import` writes for a texture). Before `terrain_set` sends
//! such a material to the engine, each set that `quat-cook --terrain-set
//! <folder> --check` reports as uncooked or stale is cooked with
//! `quat-cook --terrain-set <folder>` (`engine/terrain/texture_set.hpp` has
//! the layout; the engine checks the sets again). The folder is resolved and
//! confined to the project first, links included.

use std::path::{Path, PathBuf};
use std::time::Duration;

use serde_json::Value;

use super::paths::safe_relative;

/// The cooked files of a set.
const COOKED: [&str; 3] = ["albedo.ktx2", "normal.ktx2", "packed.ktx2"];
/// How long one set's cook may run (a 4K set takes about a minute).
const COOK_TIMEOUT: Duration = Duration::from_secs(600);
/// The quat-cook executable's name.
const COOKER: &str = if cfg!(windows) {
    "quat-cook.exe"
} else {
    "quat-cook"
};

#[derive(Debug, thiserror::Error)]
pub enum TerrainSetError {
    #[error("'{0}' is not a project texture-set folder (a relative path under assets/)")]
    BadName(String),
    #[error("no folder '{0}' in the project (import or copy the texture set there first)")]
    Missing(String),
    #[error("'{0}' resolves outside the project (a link?); texture sets must live in it")]
    Outside(String),
    #[error(
        "terrain set '{0}' must be cooked, and quat-cook was not found next to quat-mcp or on \
         PATH; run `quat-cook --terrain-set {0}` in the project"
    )]
    NoCooker(String),
    #[error("quat-cook --terrain-set {name} failed ({status}): {output}")]
    CookFailed {
        name: String,
        status: String,
        output: String,
    },
    #[error("quat-cook --terrain-set {0} timed out")]
    TimedOut(String),
    #[error("quat-cook --terrain-set {name} did not start: {source}")]
    Spawn {
        name: String,
        #[source]
        source: std::io::Error,
    },
}

/// The project sets (layer `texture`s holding a `/`) a `material` value
/// names, in layer order, without duplicates.
#[must_use]
pub fn project_sets(material: &Value) -> Vec<String> {
    let mut out: Vec<String> = Vec::new();
    let layers = material.get("layers").and_then(Value::as_array);
    for layer in layers.into_iter().flatten() {
        if let Some(t) = layer.get("texture").and_then(Value::as_str)
            && t.contains('/')
            && !out.iter().any(|o| o == t)
        {
            out.push(t.to_owned());
        }
    }
    out
}

/// The set's folder under `root`, if `name` is a safe path under `assets/`
/// (by spelling only; [`confined_folder`] resolves links).
fn folder(root: &Path, name: &str) -> Result<PathBuf, TerrainSetError> {
    let rel = safe_relative(name).ok_or_else(|| TerrainSetError::BadName(name.to_owned()))?;
    if !rel.starts_with("assets") || rel.components().count() < 2 {
        return Err(TerrainSetError::BadName(name.to_owned()));
    }
    Ok(root.join(rel))
}

/// The set's folder with every link resolved, if it exists and stays inside
/// the project: a symlinked `assets/` sub-folder must not let the cook write
/// outside it. quat-cook is then run on this canonical path.
fn confined_folder(root: &Path, name: &str) -> Result<PathBuf, TerrainSetError> {
    let dir = folder(root, name)?;
    let Ok(canon) = std::fs::canonicalize(&dir) else {
        return Err(TerrainSetError::Missing(name.to_owned()));
    };
    let root =
        std::fs::canonicalize(root).map_err(|_| TerrainSetError::Missing(name.to_owned()))?;
    if !canon.starts_with(&root) {
        return Err(TerrainSetError::Outside(name.to_owned()));
    }
    if !canon.is_dir() {
        return Err(TerrainSetError::Missing(name.to_owned()));
    }
    Ok(canon)
}

/// True when all three cooked maps exist (the check quat-mcp can make
/// without quat-cook; the engine judges staleness and warns).
#[must_use]
pub fn has_cooked_maps(dir: &Path) -> bool {
    COOKED.iter().all(|f| dir.join(f).is_file())
}

/// quat-cook next to this executable (an engine package or SDK), else on PATH.
fn cooker() -> Option<PathBuf> {
    let sibling = std::env::current_exe()
        .ok()
        .and_then(|exe| exe.parent().map(|d| d.join(COOKER)))
        .filter(|p| p.is_file());
    sibling.or_else(|| which::which("quat-cook").ok())
}

/// Runs `quat-cook --terrain-set <dir> [extra]` with the cook timeout.
async fn run_cooker(
    exe: &Path,
    dir: &Path,
    extra: &[&str],
    name: &str,
) -> Result<std::process::Output, TerrainSetError> {
    let run = tokio::process::Command::new(exe)
        .arg("--terrain-set")
        .arg(dir)
        .args(extra)
        .kill_on_drop(true)
        .output();
    match tokio::time::timeout(COOK_TIMEOUT, run).await {
        Ok(Ok(out)) => Ok(out),
        Ok(Err(source)) => Err(TerrainSetError::Spawn {
            name: name.to_owned(),
            source,
        }),
        Err(_) => Err(TerrainSetError::TimedOut(name.to_owned())),
    }
}

fn cook_failed(name: &str, out: &std::process::Output) -> TerrainSetError {
    let text = String::from_utf8_lossy(&out.stderr);
    TerrainSetError::CookFailed {
        name: name.to_owned(),
        status: out.status.to_string(),
        output: text.trim().chars().take(600).collect(),
    }
}

/// Cooks `name` under `root` when it needs it; `Ok(true)` when it ran.
///
/// Whether it needs a cook is quat-cook's own `--check` (the set's
/// cook-stamp: cook version, settings, and each input's name, size and
/// time), so quat-mcp keeps no second copy of the rule. Without quat-cook, a
/// set with all three cooked maps is sent as is.
///
/// # Errors
/// A bad, missing or out-of-project folder, no cooker for an uncooked set,
/// or a failed cook (quat-cook's own message names the set and the map).
pub async fn cook_if_needed(root: &Path, name: &str) -> Result<bool, TerrainSetError> {
    let dir = confined_folder(root, name)?;
    let Some(exe) = cooker() else {
        return if has_cooked_maps(&dir) {
            Ok(false)
        } else {
            Err(TerrainSetError::NoCooker(name.to_owned()))
        };
    };
    let check = run_cooker(&exe, &dir, &["--check"], name).await?;
    match check.status.code() {
        Some(0) => return Ok(false),
        Some(1) => {}
        _ => return Err(cook_failed(name, &check)),
    }
    let out = run_cooker(&exe, &dir, &[], name).await?;
    if out.status.success() {
        Ok(true)
    } else {
        Err(cook_failed(name, &out))
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use serde_json::json;

    #[test]
    fn project_sets_are_the_folder_textures() {
        let m = json!({"layers": [{"texture": "grass"}, {"texture": "assets/x/rock"},
                                  {}, {"texture": "assets/x/rock"}, {"texture": "assets/y"}]});
        assert_eq!(project_sets(&m), vec!["assets/x/rock", "assets/y"]);
        assert!(project_sets(&json!("alpine")).is_empty());
    }

    #[test]
    fn names_must_be_safe_folders_under_assets() {
        let root = Path::new("/p");
        assert!(folder(root, "assets/imported/ambientcg/rock023").is_ok());
        for bad in [
            "assets",
            "../assets/x",
            "/assets/x",
            "models/x",
            "assets/../x",
            "assets\\x",
        ] {
            assert!(folder(root, bad).is_err(), "{bad}");
        }
    }

    #[test]
    fn cooked_maps_are_all_three() {
        let dir = tempfile::tempdir().unwrap();
        let p = dir.path();
        assert!(!has_cooked_maps(p));
        for f in COOKED {
            std::fs::write(p.join(f), b"k").unwrap();
        }
        assert!(has_cooked_maps(p));
    }

    #[test]
    fn the_folder_is_resolved_inside_the_project() {
        let project = tempfile::tempdir().unwrap();
        let set = project.path().join("assets/ground/rock");
        std::fs::create_dir_all(&set).unwrap();
        let got = confined_folder(project.path(), "assets/ground/rock").unwrap();
        assert_eq!(got, std::fs::canonicalize(&set).unwrap());
        let e = confined_folder(project.path(), "assets/ground/nope").unwrap_err();
        assert!(e.to_string().contains("no folder"), "{e}");
    }

    #[cfg(unix)]
    #[tokio::test]
    async fn a_linked_folder_out_of_the_project_is_refused_before_any_cook() {
        let project = tempfile::tempdir().unwrap();
        let outside = tempfile::tempdir().unwrap();
        std::fs::create_dir_all(outside.path().join("rock")).unwrap();
        std::fs::write(outside.path().join("rock/rock_diff.png"), b"x").unwrap();
        std::fs::create_dir_all(project.path().join("assets")).unwrap();
        std::os::unix::fs::symlink(outside.path(), project.path().join("assets/ground")).unwrap();
        let e = cook_if_needed(project.path(), "assets/ground/rock")
            .await
            .unwrap_err();
        assert!(matches!(e, TerrainSetError::Outside(_)), "{e}");
        assert!(e.to_string().contains("outside the project"), "{e}");
        let written: Vec<_> = std::fs::read_dir(outside.path().join("rock"))
            .unwrap()
            .flatten()
            .map(|e| e.file_name())
            .collect();
        assert_eq!(written, vec![std::ffi::OsString::from("rock_diff.png")]);

        // A link that stays inside the project is fine.
        std::fs::create_dir_all(project.path().join("assets/real/rock")).unwrap();
        std::os::unix::fs::symlink(
            project.path().join("assets/real"),
            project.path().join("assets/alias"),
        )
        .unwrap();
        assert!(confined_folder(project.path(), "assets/alias/rock").is_ok());
    }

    #[tokio::test]
    async fn a_missing_folder_is_a_precise_error() {
        let dir = tempfile::tempdir().unwrap();
        let e = cook_if_needed(dir.path(), "assets/nope").await.unwrap_err();
        assert!(e.to_string().contains("no folder 'assets/nope'"), "{e}");
    }
}
