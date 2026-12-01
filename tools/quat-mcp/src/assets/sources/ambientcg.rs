//! ambientCG (CC0): PBR materials, HDRIs and models through its public API
//! v2 (<https://ambientcg.com/api/v2/full_json>).
//!
//! - Page: `https://ambientcg.com/view?id=<AssetId>` (also `/a/<AssetId>`).
//! - `GET /api/v2/full_json?id=<AssetId>&include=downloadData` →
//!   `{foundAssets: [{assetId, displayName, dataType, downloadFolders:
//!   {default: {downloadFiletypeCategories: {zip: {downloads: [{attribute:
//!   "1K-JPG", fileName, fullDownloadPath, size}]}}}}}]}`.
//!
//! Each download is a zip of the maps at one resolution and format;
//! `variant` picks it ("2k", or an exact attribute such as "2K-PNG"), 1K-JPG
//! by default. Downloads start on `ambientcg.com` (its `get?file=` URLs may
//! redirect to its CDN).

use reqwest::Url;
use serde::Deserialize;

use super::{Ctx, Request, Source, check_url, get_json, host_is, segments};
use crate::assets::http::{Http, UrlPolicy};
use crate::assets::import::{ImportError, Item, LicenseOrigin, Resolved, SourceKind, slug};
use crate::assets::license::License;

pub const API: &str = "https://ambientcg.com/api/v2/full_json";
const HOST: &str = "ambientcg.com";

#[derive(Debug, Default, Deserialize)]
#[serde(default, rename_all = "camelCase")]
struct Found {
    found_assets: Vec<Asset>,
}

#[derive(Debug, Default, Deserialize)]
#[serde(default, rename_all = "camelCase")]
#[allow(clippy::struct_field_names, reason = "the API's field names")]
struct Asset {
    asset_id: String,
    display_name: String,
    data_type: String,
    download_folders: Folders,
}

#[derive(Debug, Default, Deserialize)]
#[serde(default)]
struct Folders {
    default: Folder,
}

#[derive(Debug, Default, Deserialize)]
#[serde(default, rename_all = "camelCase")]
struct Folder {
    download_filetype_categories: Categories,
}

#[derive(Debug, Default, Deserialize)]
#[serde(default)]
struct Categories {
    zip: Downloads,
}

#[derive(Debug, Default, Deserialize)]
#[serde(default)]
struct Downloads {
    downloads: Vec<Download>,
}

#[derive(Debug, Default, Deserialize)]
#[serde(default, rename_all = "camelCase")]
struct Download {
    attribute: String,
    file_name: String,
    full_download_path: String,
    size: Option<u64>,
}

/// An ambientCG asset id: letters and digits, optionally `_` (`Rock023`,
/// `DayEnvironmentHDRI019`).
fn valid_id(id: &str) -> bool {
    (1..=64).contains(&id.len()) && id.bytes().all(|b| b.is_ascii_alphanumeric() || b == b'_')
}

pub struct AmbientCg;

impl Source for AmbientCg {
    fn detect(&self, url: &Url) -> Option<String> {
        if !host_is(url, HOST) {
            return None;
        }
        if let Some((_, id)) = url.query_pairs().find(|(k, _)| k == "id") {
            return Some(id.into_owned());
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
        if !valid_id(id) {
            return Err(ImportError::Source(format!(
                "`{id}` is not an ambientCG asset id (such as Rock023)"
            )));
        }
        let url = Url::parse_with_params(API, &[("id", id), ("include", "downloadData")])
            .map_err(|e| ImportError::Source(e.to_string()))?;
        let found: Found = get_json(ctx.http, url.as_str(), None).await?;
        let asset = found
            .found_assets
            .into_iter()
            .find(|a| a.asset_id.eq_ignore_ascii_case(id))
            .ok_or_else(|| ImportError::Source(format!("ambientCG has no asset `{id}`")))?;
        let downloads = asset
            .download_folders
            .default
            .download_filetype_categories
            .zip
            .downloads;
        let pick = choose(&downloads, req.variant.as_deref()).ok_or_else(|| {
            ImportError::Source(format!(
                "`{id}` has no download {}; available: {}",
                req.variant.as_deref().unwrap_or("1K-JPG"),
                downloads
                    .iter()
                    .map(|d| d.attribute.as_str())
                    .collect::<Vec<_>>()
                    .join(", ")
            ))
        })?;
        let policy = UrlPolicy::hosts(&[HOST]);
        let mut item = Item::url(check_url(&policy, &pick.full_download_path)?).zip();
        item.size = pick.size;
        let title = if asset.display_name.is_empty() {
            asset.asset_id.clone()
        } else {
            asset.display_name.clone()
        };
        Ok(Resolved {
            source: SourceKind::AmbientCg,
            id: slug(&asset.asset_id),
            title,
            page_url: Some(format!("https://ambientcg.com/view?id={}", asset.asset_id)),
            authors: vec!["ambientCG (Lennart Demes)".to_owned()],
            license: License::Cc0,
            license_origin: LicenseOrigin::Source,
            items: vec![item],
            notes: vec![format!(
                "{} {} ({})",
                asset.data_type.to_lowercase(),
                pick.attribute,
                pick.file_name
            )],
        })
    }
}

/// The download for `variant`: an exact attribute ("2K-PNG"), else a
/// resolution ("2k") in JPG, then PNG, HDR, EXR; by default 1K-JPG, then the
/// smallest 1K, then the first.
fn choose<'a>(downloads: &'a [Download], variant: Option<&str>) -> Option<&'a Download> {
    let attr = |want: &str| {
        downloads
            .iter()
            .find(|d| d.attribute.eq_ignore_ascii_case(want))
    };
    let res = variant.unwrap_or("1k");
    if let Some(d) = attr(res) {
        return Some(d);
    }
    let res = res.to_ascii_uppercase();
    ["JPG", "PNG", "HDR", "EXR"]
        .iter()
        .find_map(|f| attr(&format!("{res}-{f}")))
        .or_else(|| variant.is_none().then(|| downloads.first()).flatten())
}

/// One search hit.
#[derive(Debug, Clone, serde::Serialize)]
pub struct Hit {
    pub id: String,
    pub title: String,
    /// Material, HDRI, 3D model, ...
    pub kind: String,
    pub url: String,
}

/// Assets matching `query`, at most `limit`
/// (`full_json?q=<query>&limit=<n>&sort=Popular`).
///
/// # Errors
/// Network or API errors.
pub async fn search<H: Http>(
    ctx: &Ctx<'_, H>,
    query: &str,
    limit: usize,
) -> Result<Vec<Hit>, ImportError> {
    let count = limit.to_string();
    let url = Url::parse_with_params(API, &[("q", query), ("limit", &count), ("sort", "Popular")])
        .map_err(|e| ImportError::Source(e.to_string()))?;
    let found: Found = get_json(ctx.http, url.as_str(), None).await?;
    Ok(found
        .found_assets
        .into_iter()
        .take(limit)
        .map(|a| Hit {
            url: format!("https://ambientcg.com/view?id={}", a.asset_id),
            title: if a.display_name.is_empty() {
                a.asset_id.clone()
            } else {
                a.display_name
            },
            kind: a.data_type,
            id: a.asset_id,
        })
        .collect())
}
