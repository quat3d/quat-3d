//! FBX in `asset_import` (#338). The engine loads only glTF, so every FBX
//! file of an import is converted by `quat-cook --fbx` (the engine's own
//! converter, built on ufbx) into a `.glb` beside it, which then passes the
//! same validation as any imported glTF. FBX files that are copies of glTF
//! models already in the pack (Kenney ships both, in sibling format folders)
//! are not converted.
//!
//! The converter sits behind [`FbxConverter`], so tests run without the
//! engine; [`QuatCook`] is the real one.

use std::collections::HashSet;
use std::ffi::OsString;
use std::io::Read;
use std::path::{Path, PathBuf};
use std::sync::Arc;
use std::time::Duration;

use futures::future::BoxFuture;
use futures::{StreamExt, stream};
use serde::{Deserialize, Serialize};

use super::archive;
use super::import::ImportError;
use super::paths::{safe_pack_relative, slash_path};

/// How long one conversion may run.
pub const CONVERT_TIMEOUT: Duration = Duration::from_secs(600);
/// FBX files inspected at preview (the rest are only listed).
pub const MAX_PREVIEW_INSPECTED: usize = 8;
/// FBX files named in a preview or report.
pub const MAX_LISTED: usize = 200;
/// Notes kept per converted file.
const MAX_NOTES: usize = 24;
/// Largest FBX file inspected at preview (larger ones are only listed: a
/// preview is a quick look, before the user has agreed to anything).
const MAX_PREVIEW_ENTRY_BYTES: u64 = 128 << 20;
/// Bytes extracted from a zip for preview inspection, in all.
const MAX_PREVIEW_EXTRACTED_BYTES: u64 = 256 << 20;
/// `quat-cook --max-memory` for a preview inspection (MiB).
const PREVIEW_MAX_MEMORY_MIB: u32 = 512;
/// Conversions run at once. Each may use `quat-cook`'s default 2 GiB parser
/// budget plus the file itself, so a few at a time keeps a pack of large or
/// hostile files from exhausting a developer machine's memory.
const MAX_CONVERT_JOBS: usize = 3;

/// `quat-cook`'s report on one file (`fbx_report_json` in the engine).
#[derive(Debug, Clone, Default, PartialEq, Deserialize, Serialize)]
#[serde(default)]
pub struct FbxReport {
    pub fbx_version: u32,
    pub ascii: bool,
    pub creator: String,
    pub source_up_axis: String,
    pub source_front_axis: String,
    pub source_unit_meters: f64,
    pub axes_converted: bool,
    pub units_converted: bool,
    pub nodes: u32,
    pub meshes: Vec<FbxMesh>,
    pub skins: Vec<FbxSkin>,
    pub clips: Vec<FbxClip>,
    pub materials: Vec<FbxMaterial>,
    pub textures: FbxTextures,
    pub notes: Vec<String>,
}

#[derive(Debug, Clone, Default, PartialEq, Eq, Deserialize, Serialize)]
#[serde(default)]
pub struct FbxMesh {
    pub name: String,
    pub vertices: u64,
    pub triangles: u64,
    pub uv_sets: u32,
    pub materials: u32,
    pub skinned: bool,
    pub tangents: bool,
}

#[derive(Debug, Clone, Default, PartialEq, Eq, Deserialize, Serialize)]
#[serde(default)]
pub struct FbxSkin {
    pub mesh: String,
    pub joints: u32,
    pub max_influences: u32,
    pub reduced_vertices: u32,
}

#[derive(Debug, Clone, Default, PartialEq, Deserialize, Serialize)]
#[serde(default)]
pub struct FbxClip {
    pub name: String,
    pub seconds: f64,
    pub nodes: u32,
}

#[derive(Debug, Clone, Default, PartialEq, Eq, Deserialize, Serialize)]
#[serde(default)]
pub struct FbxMaterial {
    pub name: String,
    pub model: String,
    pub approximated: bool,
}

#[derive(Debug, Clone, Copy, Default, PartialEq, Eq, Deserialize, Serialize)]
#[serde(default)]
pub struct FbxTextures {
    pub embedded: u32,
    pub external: u32,
    pub missing: u32,
}

/// One FBX file as a preview or report lists it.
#[derive(Debug, Clone, Serialize)]
pub struct FbxFile {
    /// Path relative to the import (or the archive entry name at preview).
    pub file: String,
    /// The converted model, relative to the project (imports only).
    #[serde(skip_serializing_if = "Option::is_none")]
    pub glb: Option<String>,
    pub meshes: Vec<String>,
    pub triangles: u64,
    /// "<mesh>: <n> joints".
    pub skins: Vec<String>,
    /// "<name> (<seconds> s)".
    pub clips: Vec<String>,
    /// "<name> (<model>)", approximated ones marked.
    pub materials: Vec<String>,
    /// Axes / units changed, approximations, dropped features.
    pub notes: Vec<String>,
}

impl FbxFile {
    fn new(file: String, glb: Option<String>, r: &FbxReport) -> Self {
        let mut notes = r.notes.clone();
        if r.textures.missing > 0 {
            notes.push(format!("{} texture(s) not found", r.textures.missing));
        }
        if notes.len() > MAX_NOTES {
            let more = notes.len() - MAX_NOTES;
            notes.truncate(MAX_NOTES);
            notes.push(format!("... and {more} more notes"));
        }
        Self {
            file,
            glb,
            meshes: r.meshes.iter().map(|m| m.name.clone()).collect(),
            triangles: r.meshes.iter().map(|m| m.triangles).sum(),
            skins: r
                .skins
                .iter()
                .map(|s| format!("{}: {} joints", s.mesh, s.joints))
                .collect(),
            clips: r
                .clips
                .iter()
                .map(|c| format!("{} ({:.2} s)", c.name, c.seconds))
                .collect(),
            materials: r
                .materials
                .iter()
                .map(|m| {
                    let approx = if m.approximated { ", approximated" } else { "" };
                    format!("{} ({}{approx})", m.name, m.model)
                })
                .collect(),
            notes,
        }
    }
}

/// Converts FBX files (the engine's `quat-cook`, or a test stand-in).
pub trait FbxConverter: Send + Sync + std::fmt::Debug {
    /// Converts `fbx` into the GLB `glb`, reading external textures only
    /// from under `texture_root`.
    fn convert<'a>(
        &'a self,
        fbx: &'a Path,
        glb: &'a Path,
        texture_root: &'a Path,
    ) -> BoxFuture<'a, Result<FbxReport, String>>;

    /// Describes `fbx` without converting it.
    fn inspect<'a>(&'a self, fbx: &'a Path) -> BoxFuture<'a, Result<FbxReport, String>>;
}

/// The engine's converter: `quat-cook --fbx` / `--fbx-inspect`.
#[derive(Debug, Clone)]
pub struct QuatCook {
    exe: PathBuf,
    timeout: Duration,
}

impl QuatCook {
    /// `configured`, else `quat-cook` on PATH, else the one next to this
    /// executable (the engine SDK's `bin/` holds both).
    #[must_use]
    pub fn find(configured: Option<&Path>) -> Option<Self> {
        let exe = configured.map(Path::to_owned).or_else(|| {
            which::which("quat-cook").ok().or_else(|| {
                let name = format!("quat-cook{}", std::env::consts::EXE_SUFFIX);
                let sibling = std::env::current_exe().ok()?.with_file_name(name);
                sibling.is_file().then_some(sibling)
            })
        })?;
        Some(Self {
            exe,
            timeout: CONVERT_TIMEOUT,
        })
    }

    async fn run(&self, args: Vec<OsString>) -> Result<Vec<u8>, String> {
        let run = tokio::process::Command::new(&self.exe)
            .args(args)
            .kill_on_drop(true)
            .output();
        match tokio::time::timeout(self.timeout, run).await {
            Ok(Ok(out)) if out.status.success() => Ok(out.stdout),
            Ok(Ok(out)) => {
                let stderr = String::from_utf8_lossy(&out.stderr);
                Err(stderr.trim().chars().take(600).collect())
            }
            Ok(Err(e)) => Err(format!(
                "quat-cook ({}) did not start: {e}",
                self.exe.display()
            )),
            Err(_) => Err(format!(
                "quat-cook took longer than {} s",
                self.timeout.as_secs()
            )),
        }
    }
}

fn parse_report(bytes: &[u8]) -> Result<FbxReport, String> {
    serde_json::from_slice(bytes).map_err(|e| format!("unexpected quat-cook report: {e}"))
}

impl FbxConverter for QuatCook {
    fn convert<'a>(
        &'a self,
        fbx: &'a Path,
        glb: &'a Path,
        texture_root: &'a Path,
    ) -> BoxFuture<'a, Result<FbxReport, String>> {
        Box::pin(async move {
            let report = tempfile::Builder::new()
                .suffix(".json")
                .tempfile()
                .map_err(|e| format!("cannot create a temporary file: {e}"))?;
            self.run(vec![
                "--fbx".into(),
                fbx.into(),
                glb.into(),
                "--report".into(),
                report.path().into(),
                "--texture-root".into(),
                texture_root.into(),
            ])
            .await?;
            let bytes = tokio::fs::read(report.path())
                .await
                .map_err(|e| format!("cannot read quat-cook's report: {e}"))?;
            parse_report(&bytes)
        })
    }

    fn inspect<'a>(&'a self, fbx: &'a Path) -> BoxFuture<'a, Result<FbxReport, String>> {
        Box::pin(async move {
            parse_report(
                &self
                    .run(vec![
                        "--fbx-inspect".into(),
                        fbx.into(),
                        "--max-memory".into(),
                        PREVIEW_MAX_MEMORY_MIB.to_string().into(),
                    ])
                    .await?,
            )
        })
    }
}

fn is_fbx(path: &Path) -> bool {
    archive::extension(path).as_deref() == Some("fbx")
}

fn is_gltf(path: &Path) -> bool {
    matches!(archive::extension(path).as_deref(), Some("gltf" | "glb"))
}

/// Whether a folder name only says which format the models below it are in
/// (`FBX`, `glTF`, `GLB format`, `fbx_files`, ...).
fn is_format_folder(name: &str) -> bool {
    let lower = name.to_lowercase();
    let base = ["format", "files", "models"]
        .iter()
        .find_map(|suffix| {
            lower
                .strip_suffix(suffix)
                .map(|b| b.trim_end_matches([' ', '_', '-']))
        })
        .unwrap_or(&lower);
    matches!(base, "fbx" | "gltf" | "glb" | "gltf binary" | "gltf 2.0")
}

/// The model's identity across formats: its lower-case path without the
/// extension, with format folders blanked. `Models/FBX format/tree.fbx` and
/// `Models/GLTF format/tree.glb` share one; `Props/Knight.fbx` and
/// `Characters/Knight.glb` do not.
fn model_key(path: &Path) -> String {
    let mut parts: Vec<String> = Vec::new();
    if let Some(parent) = path.parent() {
        for c in parent.components() {
            let name = c.as_os_str().to_string_lossy();
            parts.push(if is_format_folder(&name) {
                "*".to_owned()
            } else {
                name.to_lowercase()
            });
        }
    }
    parts.push(
        path.file_stem()
            .map(|s| s.to_string_lossy().to_lowercase())
            .unwrap_or_default(),
    );
    parts.join("/")
}

/// What converting an import's FBX files did.
#[derive(Debug, Default)]
pub struct Converted {
    pub files: Vec<FbxFile>,
    pub count: usize,
    /// FBX copies of glTF models in the pack, removed (not converted).
    pub duplicates: Vec<String>,
}

/// Converts every FBX file under `staging` into a `.glb` beside it (several
/// at once), removing FBX copies of models the pack also ships as glTF.
/// `dest` is the import's project-relative folder (for the report).
///
/// # Errors
/// FBX files but no converter, or a file that does not convert.
pub async fn convert_all(
    staging: &Path,
    dest: &Path,
    converter: Option<&Arc<dyn FbxConverter>>,
) -> Result<Converted, ImportError> {
    let files = list(staging)?;
    let gltf_models: HashSet<String> = files
        .iter()
        .filter(|f| is_gltf(f))
        .map(|f| model_key(f))
        .collect();
    let mut out = Converted::default();
    let mut todo = Vec::new();
    for rel in files.into_iter().filter(|f| is_fbx(f)) {
        if gltf_models.contains(&model_key(&rel)) {
            let abs = staging.join(&rel);
            std::fs::remove_file(&abs).map_err(|source| ImportError::Io {
                path: abs.display().to_string(),
                source,
            })?;
            out.duplicates.push(slash_path(&rel));
        } else {
            todo.push(rel);
        }
    }
    if todo.is_empty() {
        return Ok(out);
    }
    let Some(converter) = converter else {
        return Err(ImportError::NoFbxConverter {
            files: todo.iter().take(5).map(|f| slash_path(f)).collect(),
        });
    };
    let jobs =
        std::thread::available_parallelism().map_or(2, |n| n.get().clamp(1, MAX_CONVERT_JOBS));
    let results: Vec<(PathBuf, Result<FbxReport, String>)> = stream::iter(todo)
        .map(|rel| async move {
            let fbx = staging.join(&rel);
            let glb = fbx.with_extension("glb");
            let r = converter.convert(&fbx, &glb, staging).await;
            (rel, r)
        })
        .buffer_unordered(jobs)
        .collect()
        .await;
    let mut results = results;
    results.sort_by(|a, b| a.0.cmp(&b.0));
    for (rel, r) in results {
        let report = r.map_err(|reason| ImportError::Invalid {
            file: slash_path(&rel),
            reason: format!("FBX conversion failed: {reason}"),
        })?;
        out.count += 1;
        if out.files.len() < MAX_LISTED {
            let glb = slash_path(&dest.join(rel.with_extension("glb")));
            out.files
                .push(FbxFile::new(slash_path(&rel), Some(glb), &report));
        }
    }
    Ok(out)
}

/// Every file under `dir`, relative to it, sorted.
fn list(dir: &Path) -> Result<Vec<PathBuf>, ImportError> {
    let mut out = Vec::new();
    let mut stack = vec![PathBuf::new()];
    while let Some(rel) = stack.pop() {
        let abs = dir.join(&rel);
        let entries = std::fs::read_dir(&abs).map_err(|source| ImportError::Io {
            path: abs.display().to_string(),
            source,
        })?;
        for entry in entries.flatten() {
            let Ok(kind) = entry.file_type() else {
                continue;
            };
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

/// What a preview says about the FBX files of a local import.
#[derive(Debug, Clone, Default, Serialize)]
pub struct FbxPreview {
    /// FBX files that will be converted.
    pub files: usize,
    /// Their names (the first [`MAX_LISTED`]).
    pub listed: Vec<String>,
    /// FBX copies of the pack's glTF models, which are not converted.
    pub duplicates: usize,
    /// The first [`MAX_PREVIEW_INSPECTED`] files up to 128 MiB, inspected.
    pub inspected: Vec<FbxFile>,
    /// A converter (`quat-cook`) is available.
    pub converter: bool,
    #[serde(skip_serializing_if = "Vec::is_empty")]
    pub notes: Vec<String>,
}

/// The FBX files of the local file `path` (a zip or a single `.fbx`), with
/// the first few inspected; `None` when it has none.
///
/// # Errors
/// An unreadable archive.
pub async fn preview(
    path: &Path,
    converter: Option<&Arc<dyn FbxConverter>>,
) -> Result<Option<FbxPreview>, ImportError> {
    let scratch = tempfile::tempdir().map_err(|source| ImportError::Io {
        path: "temporary directory".to_owned(),
        source,
    })?;
    let (names, duplicates, extracted) = if is_fbx(path) {
        let name = slash_path(Path::new(path.file_name().unwrap_or_default()));
        let small = std::fs::metadata(path).is_ok_and(|m| m.len() <= MAX_PREVIEW_ENTRY_BYTES);
        let inspect = if small {
            vec![(name.clone(), path.to_owned())]
        } else {
            Vec::new()
        };
        (vec![name], 0, inspect)
    } else if archive::extension(path).as_deref() == Some("zip") {
        let (path, dir) = (path.to_owned(), scratch.path().to_owned());
        tokio::task::spawn_blocking(move || zip_fbx_entries(&path, &dir))
            .await
            .map_err(|e| ImportError::Io {
                path: "preview".to_owned(),
                source: std::io::Error::other(e.to_string()),
            })??
    } else {
        return Ok(None);
    };
    if names.is_empty() {
        return Ok(None);
    }
    let mut p = FbxPreview {
        files: names.len(),
        duplicates,
        converter: converter.is_some(),
        ..FbxPreview::default()
    };
    p.listed = names.iter().take(MAX_LISTED).cloned().collect();
    let Some(converter) = converter else {
        p.notes.push(NO_CONVERTER.to_owned());
        return Ok(Some(p));
    };
    for (name, file) in &extracted {
        match converter.inspect(file).await {
            Ok(r) => p.inspected.push(FbxFile::new(name.clone(), None, &r)),
            Err(e) => p.notes.push(format!("{name}: {e}")),
        }
    }
    if p.files > p.inspected.len() {
        p.notes.push(format!(
            "{} more FBX file(s) are not inspected at preview (only the first {MAX_PREVIEW_INSPECTED} \
             of up to {} MiB are) but are converted at import; the import report lists them",
            p.files - p.inspected.len(),
            MAX_PREVIEW_ENTRY_BYTES >> 20
        ));
    }
    Ok(Some(p))
}

/// What to do without a converter.
pub const NO_CONVERTER: &str = "converting FBX needs the engine's quat-cook: put it on PATH, \
     keep it next to quat-mcp (the engine SDK's bin/), or pass --quat-cook";

/// The FBX entries of a zip that will be converted (copies of glTF models
/// excluded), the number excluded, and the first few small ones extracted
/// into `dir` (name, file).
type ZipFbx = (Vec<String>, usize, Vec<(String, PathBuf)>);

fn zip_fbx_entries(path: &Path, dir: &Path) -> Result<ZipFbx, ImportError> {
    let file = std::fs::File::open(path).map_err(|source| ImportError::Io {
        path: path.display().to_string(),
        source,
    })?;
    let corrupt = |e: zip::result::ZipError| {
        ImportError::Archive(archive::ArchiveError::Corrupt(e.to_string()))
    };
    let mut zip = zip::ZipArchive::new(file).map_err(corrupt)?;
    let mut fbx = Vec::new();
    let mut gltf_models = HashSet::new();
    for i in 0..zip.len() {
        let entry = zip.by_index_raw(i).map_err(corrupt)?;
        let Ok(name) = entry.name() else { continue };
        if name.starts_with("__MACOSX/") || entry.is_dir() {
            continue;
        }
        let Some(rel) = safe_pack_relative(&name) else {
            continue;
        };
        if is_gltf(&rel) {
            gltf_models.insert(model_key(&rel));
        } else if is_fbx(&rel) {
            fbx.push((i, slash_path(&rel), rel));
        }
    }
    let total = fbx.len();
    fbx.retain(|(_, _, rel)| !gltf_models.contains(&model_key(rel)));
    let duplicates = total - fbx.len();
    fbx.sort_by(|a, b| a.1.cmp(&b.1));
    let mut extracted = Vec::new();
    let mut budget = MAX_PREVIEW_EXTRACTED_BYTES;
    for (index, name, _) in &fbx {
        if extracted.len() == MAX_PREVIEW_INSPECTED {
            break;
        }
        let mut entry = zip.by_index(*index).map_err(corrupt)?;
        if entry.size() > MAX_PREVIEW_ENTRY_BYTES.min(budget) {
            continue; // listed, not inspected
        }
        budget -= entry.size();
        let out = dir.join(format!("{}.fbx", extracted.len()));
        let mut f = std::fs::File::create(&out).map_err(|source| ImportError::Io {
            path: out.display().to_string(),
            source,
        })?;
        // The declared size is untrusted: never write more than it said.
        let limit = entry.size();
        std::io::copy(&mut (&mut entry).take(limit), &mut f).map_err(|source| ImportError::Io {
            path: out.display().to_string(),
            source,
        })?;
        extracted.push((name.clone(), out));
    }
    Ok((
        fbx.into_iter().map(|(_, name, _)| name).collect(),
        duplicates,
        extracted,
    ))
}

#[cfg(test)]
pub(crate) mod tests;
