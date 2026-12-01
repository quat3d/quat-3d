//! Poly Haven (CC0): models, textures and HDRIs through its public API
//! (<https://api.polyhaven.com>), the same API `asset_fetch` uses.
//!
//! - Page: `https://polyhaven.com/a/<id>`.
//! - `GET /info/<id>`: name, `type` (0 HDRI, 1 texture, 2 model), authors.
//! - `GET /files/<id>`: per format and resolution, `{url, size, md5,
//!   include?}`. Models: `gltf.<res>.gltf` with its includes. Textures: one
//!   key per map (`Diffuse`, `nor_gl`, `Rough`, ...), `<res>.{jpg,png,exr}`.
//!   HDRIs: `hdri.<res>.{hdr,exr}`.
//!
//! Downloads come only from `dl.polyhaven.org`.

use std::collections::BTreeMap;
use std::path::PathBuf;

use reqwest::Url;
use serde::Deserialize;

use super::{Ctx, Request, Source, check_url, get_json, host_is, not_found, segments};
use crate::assets::http::{Http, UrlPolicy};
use crate::assets::import::{ImportError, Item, LicenseOrigin, Resolved, SourceKind};
use crate::assets::license::License;
use crate::assets::paths::{safe_relative, url_file_name, valid_asset_id};
use crate::assets::polyhaven::AssetInfo;

pub const API: &str = "https://api.polyhaven.com";
const DOWNLOAD_HOST: &str = "dl.polyhaven.org";
const DEFAULT_RESOLUTION: &str = "1k";
/// Texture map keys that are not image maps.
const NOT_MAPS: &[&str] = &["gltf", "blend", "mtlx", "usd", "fbx"];

/// `{url, size, md5, include}`.
#[derive(Debug, Clone, Default, Deserialize)]
#[serde(default)]
struct File {
    url: String,
    size: u64,
    md5: Option<String>,
    include: BTreeMap<String, File>,
}

/// format or map → resolution → extension → file.
type Files = BTreeMap<String, BTreeMap<String, BTreeMap<String, File>>>;

pub struct PolyHaven;

impl Source for PolyHaven {
    fn detect(&self, url: &Url) -> Option<String> {
        if !host_is(url, "polyhaven.com") {
            return None;
        }
        match segments(url).as_slice() {
            [a, id] if a == "a" => Some(id.clone()),
            _ => None,
        }
    }

    async fn resolve<H: Http>(
        &self,
        ctx: &Ctx<'_, H>,
        id: &str,
        req: &Request,
    ) -> Result<Resolved, ImportError> {
        if !valid_asset_id(id) {
            return Err(ImportError::Source(format!(
                "`{id}` is not a Poly Haven id (lowercase letters, digits, `_`, `-`)"
            )));
        }
        let missing = || format!("Poly Haven has no asset `{id}`");
        let info: AssetInfo = get_json(ctx.http, &format!("{API}/info/{id}"), None)
            .await
            .map_err(|e| not_found(e, missing))?;
        if info.name.is_empty() {
            return Err(ImportError::Source(missing()));
        }
        let files: Files = get_json(ctx.http, &format!("{API}/files/{id}"), None)
            .await
            .map_err(|e| not_found(e, missing))?;
        let res = req.variant.as_deref().unwrap_or(DEFAULT_RESOLUTION);
        let policy = UrlPolicy::hosts(&[DOWNLOAD_HOST]);
        let (items, kind) = match info.kind {
            Some(0) => (hdri(&files, res, &policy)?, "HDRI"),
            Some(1) => (texture(&files, res, &policy)?, "texture"),
            _ => (model(&files, res, &policy)?, "model"),
        };
        Ok(Resolved {
            source: SourceKind::PolyHaven,
            id: id.to_owned(),
            title: info.name,
            page_url: Some(format!("https://polyhaven.com/a/{id}")),
            authors: info.authors.into_keys().collect(),
            license: License::Cc0,
            license_origin: LicenseOrigin::Source,
            items,
            notes: vec![format!("{kind} at {res}")],
        })
    }
}

fn resolutions(files: &Files, key: &str) -> String {
    files
        .get(key)
        .map(|r| r.keys().cloned().collect::<Vec<_>>().join(", "))
        .unwrap_or_default()
}

fn no_res(what: &str, res: &str, available: &str) -> ImportError {
    ImportError::Source(format!(
        "no {what} at resolution `{res}`; available: {available}"
    ))
}

fn item(file: &File, path: PathBuf, policy: &UrlPolicy) -> Result<Item, ImportError> {
    let mut item = Item::url(check_url(policy, &file.url)?)
        .at(path)
        .sized(file.size);
    item.md5.clone_from(&file.md5);
    Ok(item)
}

fn file_name(url: &str) -> Result<PathBuf, ImportError> {
    url_file_name(url)
        .and_then(safe_relative)
        .filter(|p| p.components().count() == 1)
        .ok_or_else(|| ImportError::BadResponse {
            url: url.to_owned(),
            reason: "the file URL has no safe file name".to_owned(),
        })
}

fn model(files: &Files, res: &str, policy: &UrlPolicy) -> Result<Vec<Item>, ImportError> {
    let gltf = files
        .get("gltf")
        .and_then(|r| r.get(res))
        .and_then(|e| e.get("gltf"))
        .ok_or_else(|| no_res("glTF", res, &resolutions(files, "gltf")))?;
    let mut items = vec![item(gltf, file_name(&gltf.url)?, policy)?];
    for (rel, file) in &gltf.include {
        let path = safe_relative(rel).ok_or_else(|| ImportError::BadResponse {
            url: gltf.url.clone(),
            reason: format!("include `{rel}` is not a safe relative path"),
        })?;
        items.push(item(file, path, policy)?);
    }
    Ok(items)
}

fn texture(files: &Files, res: &str, policy: &UrlPolicy) -> Result<Vec<Item>, ImportError> {
    let mut items = Vec::new();
    for by_res in files
        .iter()
        .filter(|(k, _)| !NOT_MAPS.contains(&k.as_str()))
        .map(|(_, v)| v)
    {
        let Some(formats) = by_res.get(res) else {
            continue;
        };
        let Some(file) = ["jpg", "png"].iter().find_map(|f| formats.get(*f)) else {
            continue;
        };
        items.push(item(file, file_name(&file.url)?, policy)?);
    }
    if items.is_empty() {
        let any = files.keys().find(|k| !NOT_MAPS.contains(&k.as_str()));
        return Err(no_res(
            "texture maps",
            res,
            &any.map(|k| resolutions(files, k)).unwrap_or_default(),
        ));
    }
    Ok(items)
}

fn hdri(files: &Files, res: &str, policy: &UrlPolicy) -> Result<Vec<Item>, ImportError> {
    let formats = files
        .get("hdri")
        .and_then(|r| r.get(res))
        .ok_or_else(|| no_res("HDRI", res, &resolutions(files, "hdri")))?;
    let file = formats
        .get("hdr")
        .or_else(|| formats.get("exr"))
        .ok_or_else(|| no_res("HDRI", res, &resolutions(files, "hdri")))?;
    Ok(vec![item(file, file_name(&file.url)?, policy)?])
}
