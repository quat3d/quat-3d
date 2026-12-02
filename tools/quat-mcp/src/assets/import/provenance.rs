//! What an import records (#293): every landed file validated and hashed,
//! `provenance.json` (source, page, authors, SPDX licence, date, each file's
//! SHA-256), `LICENSE.md` beside the files, and for attribution licences a
//! line in the project's `assets/CREDITS.md`, which ships with the game. A
//! declared commercial licence (#338) is recorded with `redistributable:
//! false` (which `quat-pack` and `scripts/check-commercial-assets.py` read),
//! gets no credits line, and its folder a `.gitignore` that keeps it out of
//! version control.

use std::collections::BTreeSet;
use std::path::{Path, PathBuf};
use std::time::SystemTime;

use serde::Serialize;
use sha2::{Digest, Sha256};

use super::{
    FileRecord, ImportError, Landed, LicenseOrigin, MAX_NAME_CHARS, Resolved, io_err, one_line,
};
use crate::assets::archive;
use crate::assets::paths::slash_path;
use crate::assets::validate::{self, gltf};
use crate::content;

/// The project's credits file, relative to the project root.
pub const CREDITS_FILE: &str = "assets/CREDITS.md";

/// Lowercase hex SHA-256 of `bytes`.
#[must_use]
pub fn sha256_hex(bytes: &[u8]) -> String {
    use std::fmt::Write as _;
    Sha256::digest(bytes)
        .iter()
        .fold(String::with_capacity(64), |mut s, b| {
            let _ = write!(s, "{b:02x}");
            s
        })
}

/// Every file under `dir`, relative to it, sorted.
fn walk(dir: &Path) -> Result<Vec<PathBuf>, ImportError> {
    let mut out = Vec::new();
    let mut stack = vec![PathBuf::new()];
    while let Some(rel) = stack.pop() {
        let abs = dir.join(&rel);
        for entry in std::fs::read_dir(&abs).map_err(io_err(&abs))? {
            let entry = entry.map_err(io_err(&abs))?;
            let kind = entry.file_type().map_err(io_err(&abs))?;
            let child = rel.join(entry.file_name());
            if kind.is_dir() {
                stack.push(child);
            } else if kind.is_file() {
                out.push(child);
            }
        }
    }
    out.sort();
    Ok(out)
}

/// Validates and hashes every file in `staging`: models parse within bounds
/// and only reference files of the import, images decode, maps and audio
/// carry their headers. Blocking.
pub(super) fn check_and_hash(
    staging: &Path,
    skipped: Vec<String>,
    other_models: Vec<String>,
) -> Result<Landed, ImportError> {
    let files = walk(staging)?;
    let sizes: Vec<(PathBuf, u64)> = files
        .iter()
        .map(|f| {
            let len = std::fs::metadata(staging.join(f)).map_or(0, |m| m.len());
            (f.clone(), len)
        })
        .collect();
    let file_len = |p: &Path| sizes.iter().find(|(q, _)| q == p).map(|(_, n)| *n);

    let mut landed = Landed {
        records: Vec::with_capacity(files.len()),
        models: Vec::new(),
        textures: 0,
        audio: 0,
        skipped,
        other_models,
    };
    let mut referenced = BTreeSet::new();
    for rel in &files {
        let path = staging.join(rel);
        let bytes = std::fs::read(&path).map_err(io_err(&path))?;
        let invalid = |reason: String| ImportError::Invalid {
            file: slash_path(rel),
            reason,
        };
        let ext = validate::ext_of(rel);
        match ext.as_str() {
            "gltf" | "glb" => {
                referenced.extend(gltf::check(rel, &bytes, &file_len).map_err(invalid)?);
                landed.models.push(rel.clone());
            }
            "png" | "jpg" | "jpeg" | "ktx2" | "hdr" | "exr" | "tga" | "bmp" | "psd" => {
                validate::check_media(&ext, &bytes).map_err(invalid)?;
                landed.textures += 1;
            }
            "ogg" | "wav" => {
                validate::check_media(&ext, &bytes).map_err(invalid)?;
                landed.audio += 1;
            }
            // FBX sources (#338): converted beside themselves before this.
            "fbx" => validate::check_media(&ext, &bytes).map_err(invalid)?,
            _ => {}
        }
        landed.records.push(FileRecord {
            path: slash_path(rel),
            bytes: bytes.len() as u64,
            sha256: sha256_hex(&bytes),
        });
    }
    // A model's textures count as part of it, not as loose textures.
    landed.textures = landed.textures.saturating_sub(
        referenced
            .iter()
            .filter(|p| !matches!(validate::ext_of(p).as_str(), "bin"))
            .count(),
    );
    debug_assert!(files.iter().all(|f| archive::allowed(f)));
    Ok(landed)
}

#[derive(Serialize)]
struct Provenance<'a> {
    source: &'static str,
    id: &'a str,
    title: &'a str,
    #[serde(skip_serializing_if = "Option::is_none")]
    source_url: Option<&'a str>,
    authors: &'a [String],
    license: &'static str,
    #[serde(skip_serializing_if = "Option::is_none")]
    license_url: Option<&'static str>,
    #[serde(skip_serializing_if = "Option::is_none")]
    license_name: Option<&'a str>,
    #[serde(skip_serializing_if = "Option::is_none")]
    license_proof: Option<&'a str>,
    /// False for a declared commercial licence: never committed, shipped
    /// only cooked.
    redistributable: bool,
    license_origin: LicenseOrigin,
    attribution_required: bool,
    downloads: Vec<String>,
    imported_at: String,
    imported_by: &'static str,
    dest: String,
    files: &'a [FileRecord],
}

/// Writes `provenance.json` and `LICENSE.md` into `staging`.
///
/// # Errors
/// Filesystem errors.
pub(super) async fn write(
    staging: &Path,
    r: &Resolved,
    dest: &Path,
    records: &[FileRecord],
) -> Result<(), ImportError> {
    let p = Provenance {
        source: r.source.name(),
        id: &r.id,
        title: &r.title,
        source_url: r.page_url.as_deref(),
        authors: &r.authors,
        license: r.license.spdx(),
        license_url: r.license.url(),
        license_name: r.license.commercial().map(|c| c.name.as_str()),
        license_proof: r.license.commercial().and_then(|c| c.proof.as_deref()),
        redistributable: r.license.redistributable(),
        license_origin: r.license_origin,
        attribution_required: r.license.requires_attribution(),
        downloads: r
            .items
            .iter()
            .map(|i| match &i.origin {
                super::Origin::Url(u) => u.clone(),
                // Only the name: the user's directory layout stays private.
                super::Origin::File(f) => format!(
                    "local file {}",
                    f.file_name().unwrap_or_default().to_string_lossy()
                ),
            })
            .collect(),
        imported_at: humantime::format_rfc3339_seconds(SystemTime::now()).to_string(),
        imported_by: concat!("quat-mcp ", env!("CARGO_PKG_VERSION"), " asset_import"),
        dest: slash_path(dest),
        files: records,
    };
    let json = serde_json::to_vec_pretty(&p).map_err(|e| ImportError::Io {
        path: "provenance.json".to_owned(),
        source: std::io::Error::other(e.to_string()),
    })?;
    let path = staging.join("provenance.json");
    tokio::fs::write(&path, json).await.map_err(io_err(&path))?;
    let license =
        content::render_document("asset_import_license", &p).map_err(|e| ImportError::Io {
            path: "LICENSE.md".to_owned(),
            source: std::io::Error::other(e.to_string()),
        })?;
    let path = staging.join("LICENSE.md");
    tokio::fs::write(&path, license)
        .await
        .map_err(io_err(&path))?;
    if !p.redistributable {
        let ignore = content::render_document("asset_import_gitignore", &p).map_err(|e| {
            ImportError::Io {
                path: ".gitignore".to_owned(),
                source: std::io::Error::other(e.to_string()),
            }
        })?;
        let path = staging.join(".gitignore");
        tokio::fs::write(&path, ignore)
            .await
            .map_err(io_err(&path))?;
    }
    Ok(())
}

/// The credits line for `r` landed at `dest`.
#[must_use]
pub fn credit_line(r: &Resolved, dest: &Path) -> String {
    let clean = |t: &str| one_line(t, MAX_NAME_CHARS);
    let authors = if r.authors.is_empty() {
        "unknown author".to_owned()
    } else {
        r.authors
            .iter()
            .map(|a| clean(a))
            .collect::<Vec<_>>()
            .join(", ")
    };
    let page = r
        .page_url
        .as_deref()
        .map_or_else(String::new, |u| format!(" ({u})"));
    format!(
        "- \"{}\" by {authors}{page}, {} ({}), from {}; `{}`",
        clean(&r.title),
        r.license.spdx(),
        r.license.url().unwrap_or_default(),
        r.source.name(),
        slash_path(dest)
    )
}

/// Appends the credits line for `r` to `<root>/assets/CREDITS.md` (created
/// with its header when missing; a line already present is not repeated).
/// Returns the line.
///
/// # Errors
/// Filesystem errors.
pub(super) async fn credit(
    root: &Path,
    r: &Resolved,
    dest: &Path,
) -> Result<Option<String>, ImportError> {
    // Concurrent imports in this process would each read the file and the
    // later write would drop the earlier one's line.
    static CREDITS_LOCK: tokio::sync::Mutex<()> = tokio::sync::Mutex::const_new(());
    let _guard = CREDITS_LOCK.lock().await;
    let path = root.join(CREDITS_FILE);
    let line = credit_line(r, dest);
    let mut text = match tokio::fs::read_to_string(&path).await {
        Ok(t) => t,
        Err(e) if e.kind() == std::io::ErrorKind::NotFound => {
            content::render_document("asset_credits_header", serde_json::json!({})).map_err(
                |e| ImportError::Io {
                    path: CREDITS_FILE.to_owned(),
                    source: std::io::Error::other(e.to_string()),
                },
            )?
        }
        Err(e) => return Err(io_err(&path)(e)),
    };
    if text.lines().any(|l| l == line) {
        return Ok(Some(line));
    }
    if !text.is_empty() && !text.ends_with('\n') {
        text.push('\n');
    }
    text.push_str(&line);
    text.push('\n');
    tokio::fs::write(&path, text).await.map_err(io_err(&path))?;
    Ok(Some(line))
}

/// What an import writes outside its own folder, after the swap: the
/// registry line of a commercial import and the credits line of an
/// attribution licence. Returns the credits line.
pub(super) async fn record_outside(
    root: &Path,
    r: &Resolved,
    dest: &Path,
    records: &[FileRecord],
) -> Result<Option<String>, ImportError> {
    if !r.license.redistributable() {
        super::restricted::register(root, dest, records).await?;
    }
    if r.license.requires_attribution() {
        credit(root, r, dest).await
    } else {
        Ok(None)
    }
}
