//! Project terrain texture sets (issue #295): a terrain material layer's
//! `texture` may name a folder of PBR maps under the project's `assets/`
//! (what `asset_import` writes for a texture). Before `terrain_set` sends
//! such a material to the engine, each set that is not cooked yet, or whose
//! sources are newer than its cooked maps, is cooked with
//! `quat-cook --terrain-set <folder>` (`engine/terrain/texture_set.hpp` has
//! the layout; the engine checks the sets again).

use std::path::{Path, PathBuf};
use std::time::{Duration, SystemTime};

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

/// The set's folder under `root`, if `name` is a safe path under `assets/`.
fn folder(root: &Path, name: &str) -> Result<PathBuf, TerrainSetError> {
    let rel = safe_relative(name).ok_or_else(|| TerrainSetError::BadName(name.to_owned()))?;
    if !rel.starts_with("assets") || rel.components().count() < 2 {
        return Err(TerrainSetError::BadName(name.to_owned()));
    }
    Ok(root.join(rel))
}

fn modified(path: &Path) -> Option<SystemTime> {
    std::fs::metadata(path).and_then(|m| m.modified()).ok()
}

/// True when a cooked map is missing, or an image or `terrain_set.json` in
/// the folder is newer than the oldest cooked map.
#[must_use]
pub fn needs_cook(dir: &Path) -> bool {
    let mut oldest: Option<SystemTime> = None;
    for f in COOKED {
        let Some(t) = modified(&dir.join(f)) else {
            return true;
        };
        oldest = Some(oldest.map_or(t, |o| o.min(t)));
    }
    let Some(oldest) = oldest else { return true };
    let Ok(entries) = std::fs::read_dir(dir) else {
        return true;
    };
    entries.flatten().any(|e| {
        let p = e.path();
        let name = p
            .file_name()
            .and_then(|n| n.to_str())
            .unwrap_or_default()
            .to_ascii_lowercase();
        let input = name == "terrain_set.json"
            || [".png", ".jpg", ".jpeg"]
                .iter()
                .any(|ext| name.ends_with(ext));
        input && modified(&p).is_some_and(|t| t > oldest)
    })
}

/// quat-cook next to this executable (an engine package or SDK), else on PATH.
fn cooker() -> Option<PathBuf> {
    let sibling = std::env::current_exe()
        .ok()
        .and_then(|exe| exe.parent().map(|d| d.join(COOKER)))
        .filter(|p| p.is_file());
    sibling.or_else(|| which::which("quat-cook").ok())
}

/// Cooks `name` under `root` when it needs it; `Ok(true)` when it ran.
///
/// # Errors
/// A bad or missing folder, no cooker, or a failed cook (quat-cook's own
/// message names the set and the map).
pub async fn cook_if_needed(root: &Path, name: &str) -> Result<bool, TerrainSetError> {
    let dir = folder(root, name)?;
    if !dir.is_dir() {
        return Err(TerrainSetError::Missing(name.to_owned()));
    }
    if !needs_cook(&dir) {
        return Ok(false);
    }
    let exe = cooker().ok_or_else(|| TerrainSetError::NoCooker(name.to_owned()))?;
    let run = tokio::process::Command::new(exe)
        .arg("--terrain-set")
        .arg(&dir)
        .kill_on_drop(true)
        .output();
    match tokio::time::timeout(COOK_TIMEOUT, run).await {
        Ok(Ok(out)) if out.status.success() => Ok(true),
        Ok(Ok(out)) => {
            let text = String::from_utf8_lossy(&out.stderr);
            Err(TerrainSetError::CookFailed {
                name: name.to_owned(),
                status: out.status.to_string(),
                output: text.trim().chars().take(600).collect(),
            })
        }
        Ok(Err(source)) => Err(TerrainSetError::Spawn {
            name: name.to_owned(),
            source,
        }),
        Err(_) => Err(TerrainSetError::TimedOut(name.to_owned())),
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
    fn a_set_needs_a_cook_until_every_map_is_newer_than_its_sources() {
        let dir = tempfile::tempdir().unwrap();
        let p = dir.path();
        std::fs::write(p.join("rock_diff_1k.jpg"), b"x").unwrap();
        assert!(needs_cook(p));
        std::thread::sleep(Duration::from_millis(20));
        for f in COOKED {
            std::fs::write(p.join(f), b"k").unwrap();
        }
        assert!(!needs_cook(p));
        std::thread::sleep(Duration::from_millis(20));
        std::fs::write(p.join("terrain_set.json"), b"{}").unwrap();
        assert!(needs_cook(p));
    }

    #[tokio::test]
    async fn a_missing_folder_is_a_precise_error() {
        let dir = tempfile::tempdir().unwrap();
        let e = cook_if_needed(dir.path(), "assets/nope").await.unwrap_err();
        assert!(e.to_string().contains("no folder 'assets/nope'"), "{e}");
    }
}
