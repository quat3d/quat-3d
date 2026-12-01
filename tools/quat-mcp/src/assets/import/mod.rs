//! The `asset_import` pipeline (#293): what a source adapter resolved
//! ([`Resolved`]) is downloaded (or read from a local file), unpacked when it
//! is an archive, validated, recorded (provenance, licence, credits) and
//! moved into the project in one step. Nothing lands unless every file
//! passes.
//!
//! - [`plan`]: the resolved import and its destination, before anything is
//!   downloaded (what `preview` shows).
//! - [`run`]: the import itself.
//! - [`provenance`]: `provenance.json`, `LICENSE.md` and `assets/CREDITS.md`.

pub mod provenance;
mod resolved;
mod swap;

pub use resolved::{Item, LicenseOrigin, Origin, Refresh, Resolved, SourceKind};
pub use swap::check_target;

use std::path::{Path, PathBuf};
use std::sync::Arc;

use serde::Serialize;
use thiserror::Error;

use super::archive::{self, ArchiveError, Limits};
use super::fbx::{self, FbxConverter, FbxFile, FbxPreview};
use super::http::{Http, HttpError};
use super::paths::{safe_pack_relative, safe_relative, slash_path, url_file_name};
use super::validate;

/// Where imports land by default, relative to the project root:
/// `assets/imported/<source>/<id>/`.
pub const IMPORT_DIR: &str = "assets/imported";

/// How an import runs.
#[derive(Debug, Clone)]
pub struct ImportOptions {
    /// Cap on the downloaded (or read) bytes, archives before unpacking.
    pub max_bytes: u64,
    /// Caps on unpacking.
    pub limits: Limits,
    /// Replace an earlier import at the same destination.
    pub overwrite: bool,
    /// Directories local files may be read from (canonical paths).
    pub local_roots: Vec<PathBuf>,
    /// Converts FBX files (#338); `None` refuses imports that need it.
    pub fbx: Option<Arc<dyn FbxConverter>>,
}

/// Why an import failed.
#[derive(Debug, Error)]
pub enum ImportError {
    #[error(transparent)]
    Http(#[from] HttpError),
    #[error(transparent)]
    Archive(#[from] ArchiveError),
    #[error("{0}")]
    License(String),
    #[error("{0}")]
    Source(String),
    #[error("unexpected response from {url}: {reason}")]
    BadResponse { url: String, reason: String },
    #[error("`{path}` is not a safe destination: {reason}")]
    BadDestination { path: String, reason: &'static str },
    #[error(
        "{dest} already exists (an earlier import); pass `overwrite: true` to replace it, or \
         another `dest`"
    )]
    Exists { dest: String },
    #[error(
        "{dest} already exists and is not an earlier asset_import (it has no provenance.json \
         written by quat-mcp), so it is never replaced; choose another `dest`"
    )]
    NotAnImport { dest: String },
    #[error("`{file}` failed validation: {reason}")]
    Invalid { file: String, reason: String },
    #[error(
        "nothing importable: the download has no glTF/GLB, texture or audio files{}",
        other_models_hint(.other_models)
    )]
    NoUsableFiles { other_models: Vec<String> },
    #[error(
        "the import has FBX models ({}) but no converter: {}",
        files.join(", "),
        fbx::NO_CONVERTER
    )]
    NoFbxConverter { files: Vec<String> },
    #[error("the import is {bytes} bytes, over the {limit}-byte limit")]
    TooLarge { bytes: u64, limit: u64 },
    #[error("`{0}` is not inside a directory local imports may read from")]
    LocalNotAllowed(String),
    #[error("{path}: {source}")]
    Io {
        path: String,
        source: std::io::Error,
    },
    #[error(
        "the project root {0} has no assets/ directory; start quat-mcp in the project or pass \
         --project-root"
    )]
    NoAssetsDir(String),
}

fn md5_hex(bytes: &[u8]) -> String {
    use md5::{Digest, Md5};
    format!("{:x}", Md5::digest(bytes))
}

fn other_models_hint(other: &[String]) -> String {
    if other.is_empty() {
        String::new()
    } else {
        format!(
            "; it only has models the engine cannot load ({}). Convert them to glTF (for example \
             with Blender's glTF exporter) and import the result as a local file; FBX files \
             are converted on import",
            other.iter().take(5).cloned().collect::<Vec<_>>().join(", ")
        )
    }
}

fn io_err(path: &Path) -> impl FnOnce(std::io::Error) -> ImportError + '_ {
    move |source| ImportError::Io {
        path: path.display().to_string(),
        source,
    }
}

/// Longest title or author name kept from a source (the confirmation
/// question, provenance and credits quote them).
pub const MAX_NAME_CHARS: usize = 100;
/// Most authors kept from a source.
pub const MAX_AUTHORS: usize = 8;

/// `text` as one line of at most `max` characters: control characters
/// (newlines included) become spaces, runs of whitespace collapse, and a
/// longer text ends in `…`. Remote titles and authors pass through it.
#[must_use]
pub fn one_line(text: &str, max: usize) -> String {
    let words: Vec<&str> = text
        .split(|c: char| c.is_whitespace() || c.is_control())
        .filter(|w| !w.is_empty())
        .collect();
    let line = words.join(" ");
    if line.chars().count() <= max {
        return line;
    }
    let mut out: String = line.chars().take(max.saturating_sub(1)).collect();
    out.truncate(out.trim_end().len());
    out.push('…');
    out
}

impl Resolved {
    /// Makes the source-supplied title and authors safe to quote: one line
    /// each, clamped, empty authors dropped, at most [`MAX_AUTHORS`].
    pub fn sanitize(&mut self) {
        self.title = one_line(&self.title, MAX_NAME_CHARS);
        let authors = std::mem::take(&mut self.authors);
        self.authors = authors
            .iter()
            .map(|a| one_line(a, MAX_NAME_CHARS))
            .filter(|a| !a.is_empty())
            .take(MAX_AUTHORS)
            .collect();
    }
}

/// A destination folder id from free text: lowercase `[a-z0-9_-]`, runs of
/// anything else as one `-`, at most 64 characters; `asset` when nothing is
/// left.
#[must_use]
pub fn slug(text: &str) -> String {
    let mut out = String::new();
    for c in text.chars() {
        if c.is_ascii_alphanumeric() || c == '_' {
            out.push(c.to_ascii_lowercase());
        } else if !out.ends_with('-') && !out.is_empty() {
            out.push('-');
        }
        if out.len() >= 64 {
            break;
        }
    }
    let out = out.trim_matches('-').to_owned();
    if out.is_empty() {
        "asset".to_owned()
    } else {
        out
    }
}

/// The project-relative destination: `dest` if given (it must lie under
/// `assets/`), else `assets/imported/<source>/<id>`.
///
/// # Errors
/// [`ImportError::BadDestination`] for an unsafe or out-of-tree `dest`.
pub fn destination(dest: Option<&str>, r: &Resolved) -> Result<PathBuf, ImportError> {
    let Some(dest) = dest else {
        return Ok(Path::new(IMPORT_DIR).join(r.source.slug()).join(&r.id));
    };
    let bad = |reason| ImportError::BadDestination {
        path: dest.to_owned(),
        reason,
    };
    let rel =
        safe_relative(dest.trim_end_matches('/')).ok_or_else(|| bad("not a safe relative path"))?;
    if !rel.starts_with("assets") || rel.components().count() < 2 {
        return Err(bad("it must be a folder under assets/"));
    }
    Ok(rel)
}

/// The resolved import with its destination and announced size: what
/// `preview` shows and the confirmation question names.
#[derive(Debug, Clone, Serialize)]
pub struct Plan {
    pub source: &'static str,
    pub id: String,
    pub title: String,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub page_url: Option<String>,
    pub authors: Vec<String>,
    pub license: &'static str,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub license_url: Option<&'static str>,
    /// A declared commercial licence's name and proof (#338).
    #[serde(skip_serializing_if = "Option::is_none")]
    pub license_name: Option<String>,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub license_proof: Option<String>,
    /// The files may be redistributed (committed, shipped as they are).
    pub redistributable: bool,
    pub license_origin: LicenseOrigin,
    /// Every download is a local file (a declared licence was not read
    /// from it).
    pub local: bool,
    /// Credits are required (attribution licence).
    pub attribution: bool,
    pub dest: String,
    /// The downloads (URLs or local files).
    pub downloads: Vec<String>,
    /// Announced total size, when every download states one.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub bytes: Option<u64>,
    /// The FBX files of a local import and what they hold (#338).
    #[serde(skip_serializing_if = "Option::is_none")]
    pub fbx: Option<FbxPreview>,
    pub notes: Vec<String>,
}

/// The plan of `r` into `dest`.
#[must_use]
pub fn plan(r: &Resolved, dest: &Path) -> Plan {
    let bytes = r
        .items
        .iter()
        .map(|i| i.size)
        .try_fold(0u64, |acc, s| s.map(|s| acc + s));
    Plan {
        source: r.source.name(),
        id: r.id.clone(),
        title: r.title.clone(),
        page_url: r.page_url.clone(),
        authors: r.authors.clone(),
        license: r.license.spdx(),
        license_url: r.license.url(),
        license_name: r.license.commercial().map(|c| c.name.clone()),
        license_proof: r.license.commercial().and_then(|c| c.proof.clone()),
        redistributable: r.license.redistributable(),
        license_origin: r.license_origin,
        local: r.items.iter().all(|i| matches!(i.origin, Origin::File(_))),
        attribution: r.license.requires_attribution(),
        dest: slash_path(dest),
        downloads: r.items.iter().map(|i| i.origin.label()).collect(),
        bytes,
        fbx: None,
        notes: r.notes.clone(),
    }
}

/// What landed.
#[derive(Debug, Clone, Serialize)]
pub struct ImportReport {
    pub source: &'static str,
    pub title: String,
    pub dest: String,
    /// Spawnable models (`asset_spawn_model {"path": ..}`), project-relative.
    pub models: Vec<String>,
    pub textures: usize,
    pub audio: usize,
    pub files: usize,
    pub bytes: u64,
    pub license: &'static str,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub license_name: Option<String>,
    /// False for a declared commercial licence: the folder is git-ignored
    /// and packages ship only its cooked form.
    pub redistributable: bool,
    pub authors: Vec<String>,
    /// FBX files converted to GLB (each one's GLB is in `models`).
    #[serde(skip_serializing_if = "Option::is_none")]
    pub fbx_converted: Option<usize>,
    /// The converted FBX files: meshes, skins, clips, materials and every
    /// change or approximation (first 200).
    #[serde(skip_serializing_if = "Vec::is_empty")]
    pub fbx: Vec<FbxFile>,
    /// The line added to `assets/CREDITS.md` (attribution licences).
    #[serde(skip_serializing_if = "Option::is_none")]
    pub credits: Option<String>,
    /// Archive entries left out because of their type (first 50).
    #[serde(skip_serializing_if = "Vec::is_empty")]
    pub skipped: Vec<String>,
    /// Models in formats the engine cannot load (FBX, OBJ, ...).
    #[serde(skip_serializing_if = "Vec::is_empty")]
    pub other_models: Vec<String>,
    #[serde(skip_serializing_if = "Vec::is_empty")]
    pub notes: Vec<String>,
}

/// Longest model list in a report (the count is in `files`).
const MAX_LISTED_MODELS: usize = 200;

/// Runs the import of `r` into `<root>/<dest>`.
///
/// # Errors
/// Downloads, unpacking, validation, licence, size and filesystem errors;
/// nothing is left in the project when it fails.
pub async fn run<H: Http>(
    http: &H,
    root: &Path,
    r: &Resolved,
    dest: &Path,
    opts: &ImportOptions,
) -> Result<ImportReport, ImportError> {
    if !root.join("assets").is_dir() {
        return Err(ImportError::NoAssetsDir(root.display().to_string()));
    }
    let target = root.join(dest);
    check_target(&target, dest, opts.overwrite)?;
    let parent = target.parent().unwrap_or(root).to_owned();
    tokio::fs::create_dir_all(&parent)
        .await
        .map_err(io_err(&parent))?;
    let staging = tempfile::Builder::new()
        .prefix(&format!(".{}.", r.id))
        .suffix(".partial")
        .tempdir_in(&parent)
        .map_err(io_err(&parent))?;

    let mut fetched = Vec::new();
    let mut budget = opts.max_bytes;
    for item in &r.items {
        let bytes = fetch_item(http, item, budget, opts).await?;
        if let Some(want) = &item.md5
            && !md5_hex(&bytes).eq_ignore_ascii_case(want)
        {
            return Err(ImportError::Invalid {
                file: item.origin.label(),
                reason: "the download does not match the MD5 checksum the source publishes"
                    .to_owned(),
            });
        }
        budget = budget.saturating_sub(bytes.len() as u64);
        fetched.push((item.clone(), bytes));
    }

    let staged = staging.path().to_owned();
    let limits = opts.limits;
    let (skipped, mut other_models) = blocking(move || land(&staged, fetched, limits)).await?;
    let converted = fbx::convert_all(staging.path(), dest, opts.fbx.as_ref()).await?;
    other_models.extend(converted.duplicates);
    let staged = staging.path().to_owned();
    let landed = blocking(move || {
        let landed = provenance::check_and_hash(&staged, skipped, other_models)?;
        if landed.records.is_empty()
            || (landed.models.is_empty() && landed.textures == 0 && landed.audio == 0)
        {
            return Err(ImportError::NoUsableFiles {
                other_models: landed.other_models,
            });
        }
        Ok(landed)
    })
    .await?;

    provenance::write(staging.path(), r, dest, &landed.records).await?;

    // Checked again right before the swap: the destination may have
    // changed since the start of the download.
    check_target(&target, dest, opts.overwrite)?;
    let kept = staging.keep();
    let swap_target = target.clone();
    let swap =
        blocking(move || swap::swap_in(&kept, &swap_target, &|a, b| std::fs::rename(a, b))).await?;
    // After the files are in place, so a failed import leaves no credit; a
    // failed credit undoes the import (the earlier one comes back).
    let credits = if r.license.requires_attribution() {
        match provenance::credit(root, r, dest).await {
            Ok(line) => line,
            Err(e) => {
                if let Err(undo) = blocking(move || swap.rollback()).await {
                    tracing::error!("asset_import: rollback after a failed credit: {undo}");
                }
                return Err(e);
            }
        }
    } else {
        None
    };
    blocking(move || {
        swap.commit();
        Ok(())
    })
    .await?;

    let rel = |p: &Path| slash_path(&dest.join(p));
    let mut models: Vec<String> = landed.models.iter().map(|p| rel(p)).collect();
    models.truncate(MAX_LISTED_MODELS);
    Ok(ImportReport {
        source: r.source.name(),
        title: r.title.clone(),
        dest: slash_path(dest),
        models,
        textures: landed.textures,
        audio: landed.audio,
        files: landed.records.len(),
        bytes: landed.records.iter().map(|f| f.bytes).sum(),
        license: r.license.spdx(),
        license_name: r.license.commercial().map(|c| c.name.clone()),
        redistributable: r.license.redistributable(),
        authors: r.authors.clone(),
        fbx_converted: (converted.count > 0).then_some(converted.count),
        fbx: converted.files,
        credits,
        skipped: landed.skipped,
        other_models: landed.other_models,
        notes: r.notes.clone(),
    })
}

/// Runs blocking filesystem work off the async runtime.
async fn blocking<T: Send + 'static>(
    f: impl FnOnce() -> Result<T, ImportError> + Send + 'static,
) -> Result<T, ImportError> {
    tokio::task::spawn_blocking(f)
        .await
        .map_err(|e| ImportError::Io {
            path: "import".to_owned(),
            source: std::io::Error::other(e.to_string()),
        })?
}

/// One item's bytes: downloaded within `budget` (and its announced size),
/// or read from a local file under an allowed root.
async fn fetch_item<H: Http>(
    http: &H,
    item: &Item,
    budget: u64,
    opts: &ImportOptions,
) -> Result<Vec<u8>, ImportError> {
    let limit = item.size.map_or(budget, |s| s.min(budget));
    let too_large = |bytes| ImportError::TooLarge {
        bytes,
        limit: opts.max_bytes,
    };
    if item.size.is_some_and(|s| s > budget) {
        return Err(too_large(item.size.unwrap_or_default()));
    }
    match &item.origin {
        Origin::Url(url) => match http.get(url, limit).await {
            Err(HttpError::TooLarge { .. }) => Err(too_large(limit + 1)),
            other => Ok(other?),
        },
        Origin::File(path) => {
            let canonical = tokio::fs::canonicalize(path).await.map_err(io_err(path))?;
            if !opts.local_roots.iter().any(|r| canonical.starts_with(r)) {
                return Err(ImportError::LocalNotAllowed(path.display().to_string()));
            }
            let len = tokio::fs::metadata(&canonical)
                .await
                .map_err(io_err(path))?
                .len();
            if len > budget {
                return Err(too_large(len));
            }
            tokio::fs::read(&canonical).await.map_err(io_err(path))
        }
    }
}

/// One landed file: path relative to the destination, size, SHA-256.
#[derive(Debug, Clone, Serialize)]
pub struct FileRecord {
    pub path: String,
    pub bytes: u64,
    pub sha256: String,
}

struct Landed {
    records: Vec<FileRecord>,
    models: Vec<PathBuf>,
    textures: usize,
    audio: usize,
    skipped: Vec<String>,
    other_models: Vec<String>,
}

fn is_zip(item: &Item, bytes: &[u8]) -> bool {
    let named_zip = |name: &str| {
        Path::new(name)
            .extension()
            .is_some_and(|e| e.eq_ignore_ascii_case("zip"))
    };
    item.archive
        || bytes.starts_with(b"PK\x03\x04")
        || match &item.origin {
            Origin::Url(u) => url_file_name(u).is_some_and(named_zip),
            Origin::File(p) => p.to_str().is_some_and(named_zip),
        }
}

/// Writes every item into `staging` (unpacking archives); returns the
/// entries skipped and the models in formats the engine cannot load.
/// Blocking.
fn land(
    staging: &Path,
    fetched: Vec<(Item, Vec<u8>)>,
    limits: Limits,
) -> Result<(Vec<String>, Vec<String>), ImportError> {
    let mut skipped = Vec::new();
    let mut other_models = Vec::new();
    for (item, bytes) in fetched {
        if is_zip(&item, &bytes) {
            let u = archive::unpack_zip(&bytes, staging, limits)?;
            skipped.extend(u.skipped);
            other_models.extend(u.other_models);
            continue;
        }
        let name = match (&item.path, &item.origin) {
            (Some(p), _) => p.clone(),
            (None, Origin::Url(u)) => {
                let name = url_file_name(u).unwrap_or("download");
                let decoded = percent_encoding::percent_decode_str(name).decode_utf8_lossy();
                PathBuf::from(decoded.as_ref())
            }
            (None, Origin::File(p)) => PathBuf::from(p.file_name().unwrap_or_default()),
        };
        let rel =
            name.to_str()
                .and_then(safe_pack_relative)
                .ok_or_else(|| ImportError::Invalid {
                    file: name.display().to_string(),
                    reason: "not a safe file name".to_owned(),
                })?;
        if !archive::allowed(&rel) {
            let ext = validate::ext_of(&rel);
            if archive::OTHER_MODEL_EXTENSIONS.contains(&ext.as_str()) {
                return Err(ImportError::NoUsableFiles {
                    other_models: vec![slash_path(&rel)],
                });
            }
            return Err(ImportError::Invalid {
                file: slash_path(&rel),
                reason: format!(
                    "`.{ext}` files are not imported (models: glTF/GLB, FBX; textures: PNG, \
                     JPEG, KTX2, HDR, EXR, and TGA/BMP/PSD for FBX; audio: Ogg, WAV; or a zip \
                     of them)"
                ),
            });
        }
        let path = staging.join(&rel);
        if path.exists() {
            return Err(ImportError::Invalid {
                file: slash_path(&rel),
                reason: "two downloads land on the same file".to_owned(),
            });
        }
        if let Some(parent) = path.parent() {
            std::fs::create_dir_all(parent).map_err(io_err(parent))?;
        }
        std::fs::write(&path, &bytes).map_err(io_err(&path))?;
    }
    Ok((skipped, other_models))
}

#[cfg(test)]
pub(crate) mod tests;
