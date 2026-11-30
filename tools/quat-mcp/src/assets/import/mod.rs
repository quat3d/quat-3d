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

use std::path::{Path, PathBuf};

use serde::Serialize;
use thiserror::Error;

use super::archive::{self, ArchiveError, Limits};
use super::http::{Http, HttpError};
use super::license::License;
use super::paths::{safe_pack_relative, safe_relative, slash_path, url_file_name};
use super::validate;

/// Where imports land by default, relative to the project root:
/// `assets/imported/<source>/<id>/`.
pub const IMPORT_DIR: &str = "assets/imported";

/// The sources `asset_import` knows.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize)]
#[serde(rename_all = "snake_case")]
pub enum SourceKind {
    PolyHaven,
    AmbientCg,
    Kenney,
    Quaternius,
    KayKit,
    PolyPizza,
    Sketchfab,
    OpenGameArt,
    /// A direct https URL on any public host.
    Url,
    /// A file on this machine.
    Local,
}

impl SourceKind {
    /// The source's name as people write it.
    #[must_use]
    pub const fn name(self) -> &'static str {
        match self {
            Self::PolyHaven => "Poly Haven",
            Self::AmbientCg => "ambientCG",
            Self::Kenney => "Kenney",
            Self::Quaternius => "Quaternius",
            Self::KayKit => "KayKit",
            Self::PolyPizza => "Poly Pizza",
            Self::Sketchfab => "Sketchfab",
            Self::OpenGameArt => "OpenGameArt",
            Self::Url => "URL",
            Self::Local => "local file",
        }
    }

    /// The directory name under [`IMPORT_DIR`].
    #[must_use]
    pub const fn slug(self) -> &'static str {
        match self {
            Self::PolyHaven => "polyhaven",
            Self::AmbientCg => "ambientcg",
            Self::Kenney => "kenney",
            Self::Quaternius => "quaternius",
            Self::KayKit => "kaykit",
            Self::PolyPizza => "polypizza",
            Self::Sketchfab => "sketchfab",
            Self::OpenGameArt => "opengameart",
            Self::Url => "url",
            Self::Local => "local",
        }
    }
}

/// Where a file of the import comes from.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Origin {
    Url(String),
    File(PathBuf),
}

impl Origin {
    fn label(&self) -> String {
        match self {
            Self::Url(u) => u.clone(),
            Self::File(p) => p.display().to_string(),
        }
    }
}

/// One download (or local file) of an import.
#[derive(Debug, Clone)]
pub struct Item {
    pub origin: Origin,
    /// Where a single file lands, relative to the destination. Archives
    /// unpack at the destination root and ignore it. Default: the URL's or
    /// file's own name.
    pub path: Option<PathBuf>,
    /// Size the source announced, if any (the download is held to it).
    pub size: Option<u64>,
    /// The item is a zip archive to unpack (else detected from its name and
    /// first bytes).
    pub archive: bool,
}

/// Where the licence came from.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize)]
#[serde(rename_all = "snake_case")]
pub enum LicenseOrigin {
    /// The source states it (its API or page).
    Source,
    /// The user declared it (`license`), for a URL or local file.
    Declared,
}

/// What a source adapter resolved: everything the import needs, before
/// anything large is downloaded.
#[derive(Debug, Clone)]
pub struct Resolved {
    pub source: SourceKind,
    /// A short id for the destination folder (`[a-z0-9_-]`).
    pub id: String,
    pub title: String,
    /// The asset's page, for provenance and credits.
    pub page_url: Option<String>,
    pub authors: Vec<String>,
    pub license: License,
    pub license_origin: LicenseOrigin,
    pub items: Vec<Item>,
    /// Facts worth telling the user (chosen format, resolution, ...).
    pub notes: Vec<String>,
}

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
    #[error("`{file}` failed validation: {reason}")]
    Invalid { file: String, reason: String },
    #[error(
        "nothing importable: the download has no glTF/GLB, texture or audio files{}",
        other_models_hint(.other_models)
    )]
    NoUsableFiles { other_models: Vec<String> },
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

fn other_models_hint(other: &[String]) -> String {
    if other.is_empty() {
        String::new()
    } else {
        format!(
            "; it only has models the engine cannot load ({}). Convert them to glTF (for example \
             with Blender's glTF exporter) and import the result as a local file",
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
    pub license_url: &'static str,
    pub license_origin: LicenseOrigin,
    /// Credits are required (attribution licence).
    pub attribution: bool,
    pub dest: String,
    /// The downloads (URLs or local files).
    pub downloads: Vec<String>,
    /// Announced total size, when every download states one.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub bytes: Option<u64>,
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
        license_origin: r.license_origin,
        attribution: r.license.requires_attribution(),
        dest: slash_path(dest),
        downloads: r.items.iter().map(|i| i.origin.label()).collect(),
        bytes,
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
    pub authors: Vec<String>,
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
    if target.exists() && !opts.overwrite {
        return Err(ImportError::Exists {
            dest: slash_path(dest),
        });
    }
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
        budget = budget.saturating_sub(bytes.len() as u64);
        fetched.push((item.clone(), bytes));
    }

    let staged = staging.path().to_owned();
    let limits = opts.limits;
    let landed = tokio::task::spawn_blocking(move || land(&staged, fetched, limits))
        .await
        .map_err(|e| ImportError::Io {
            path: "import".to_owned(),
            source: std::io::Error::other(e.to_string()),
        })??;

    provenance::write(staging.path(), r, dest, &landed.records).await?;

    let kept = staging.keep();
    if target.exists() {
        tokio::fs::remove_dir_all(&target)
            .await
            .map_err(io_err(&target))?;
    }
    if let Err(e) = tokio::fs::rename(&kept, &target).await {
        let _ = tokio::fs::remove_dir_all(&kept).await;
        return Err(io_err(&target)(e));
    }
    // After the files are in place: a failed import leaves no credit.
    let credits = if r.license.requires_attribution() {
        provenance::credit(root, r, dest).await?
    } else {
        None
    };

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
        authors: r.authors.clone(),
        credits,
        skipped: landed.skipped,
        other_models: landed.other_models,
        notes: r.notes.clone(),
    })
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

/// Writes every item into `staging` (unpacking archives), then validates
/// and hashes what landed. Blocking.
fn land(
    staging: &Path,
    fetched: Vec<(Item, Vec<u8>)>,
    limits: Limits,
) -> Result<Landed, ImportError> {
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
                    "`.{ext}` files are not imported (models: glTF/GLB; textures: PNG, JPEG, \
                     KTX2, HDR, EXR; audio: Ogg, WAV; or a zip of them)"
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
    let landed = provenance::check_and_hash(staging, skipped, other_models)?;
    if landed.records.is_empty()
        || (landed.models.is_empty() && landed.textures == 0 && landed.audio == 0)
    {
        return Err(ImportError::NoUsableFiles {
            other_models: landed.other_models,
        });
    }
    Ok(landed)
}

#[cfg(test)]
mod tests;
