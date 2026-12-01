//! Poly Pizza (poly.pizza): low-poly models, CC0 or CC-BY 3.0 per model,
//! through its API v1.1 (<https://poly.pizza/docs/api>), which needs an API
//! key (`QUAT_MCP_POLYPIZZA_KEY`, sent as `x-auth-token`).
//!
//! - Page: `https://poly.pizza/m/<id>`.
//! - `GET https://api.poly.pizza/v1.1/model/<id>` → `{ID, Title, Creator:
//!   {Username}, Licence: "CC0 1.0" | "CC-BY 3.0", Download: <glb url>,
//!   Attribution, ...}`.
//! - `GET https://api.poly.pizza/v1.1/search/<keyword>?Limit=<n>` →
//!   `{total, results: [model]}`.
//!
//! The model is one GLB from `static.poly.pizza`.

use reqwest::Url;
use serde::{Deserialize, Serialize};

use super::{Ctx, Request, Source, check_url, get_json, host_is, not_found, segments};
use crate::assets::http::{Http, UrlPolicy};
use crate::assets::import::{ImportError, Item, LicenseOrigin, Resolved, SourceKind, slug};
use crate::assets::license::License;

pub const API: &str = "https://api.poly.pizza/v1.1";
const DOWNLOAD_HOST: &str = "static.poly.pizza";
pub const KEY_HEADER: &str = "x-auth-token";

#[derive(Debug, Default, Deserialize)]
#[serde(default)]
struct Creator {
    #[serde(rename = "Username")]
    username: String,
}

#[derive(Debug, Default, Deserialize)]
#[serde(default)]
struct Model {
    #[serde(rename = "ID")]
    id: String,
    #[serde(rename = "Title")]
    title: String,
    #[serde(rename = "Creator")]
    creator: Creator,
    #[serde(rename = "Licence")]
    licence: String,
    #[serde(rename = "Download")]
    download: String,
    #[serde(rename = "Tri Count")]
    tri_count: Option<u64>,
}

#[derive(Debug, Default, Deserialize)]
#[serde(default)]
struct Search {
    total: u64,
    results: Vec<Model>,
}

/// One search hit.
#[derive(Debug, Clone, Serialize)]
pub struct Hit {
    pub id: String,
    pub title: String,
    pub author: String,
    pub license: String,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub triangles: Option<u64>,
    pub url: String,
}

/// A Poly Pizza model id: letters, digits, `-` and `_`.
fn valid_id(id: &str) -> bool {
    (1..=64).contains(&id.len())
        && id
            .bytes()
            .all(|b| b.is_ascii_alphanumeric() || b == b'-' || b == b'_')
}

fn key<'a, H>(ctx: &Ctx<'a, H>) -> Result<&'a str, ImportError> {
    ctx.keys
        .poly_pizza
        .as_deref()
        .filter(|k| !k.is_empty())
        .ok_or_else(|| {
            ImportError::Source(
                "Poly Pizza needs an API key: get one at https://poly.pizza/settings/api and set \
             QUAT_MCP_POLYPIZZA_KEY (or --polypizza-key) where quat-mcp starts"
                    .to_owned(),
            )
        })
}

pub struct PolyPizza;

impl Source for PolyPizza {
    fn detect(&self, url: &Url) -> Option<String> {
        if !host_is(url, "poly.pizza") {
            return None;
        }
        match segments(url).as_slice() {
            [m, id] if m == "m" => Some(id.clone()),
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
                "`{id}` is not a Poly Pizza model id"
            )));
        }
        let key = key(ctx)?;
        let model: Model = get_json(
            ctx.http,
            &format!("{API}/model/{id}"),
            Some((KEY_HEADER, key)),
        )
        .await
        .map_err(|e| not_found(e, || format!("Poly Pizza has no model `{id}`")))?;
        let license = License::parse(&model.licence)
            .map(|l| (l, LicenseOrigin::Source))
            .or_else(|refusal| match &req.license {
                // Only when the API states nothing; a stated licence is final.
                Some(text) if model.licence.trim().is_empty() => License::parse(text)
                    .map(|l| (l, LicenseOrigin::Declared))
                    .map_err(|r| r.to_string()),
                _ => Err(refusal.to_string()),
            })
            .map_err(ImportError::License)?;
        let policy = UrlPolicy::hosts(&[DOWNLOAD_HOST]);
        let download = check_url(&policy, &model.download)?;
        let title = if model.title.is_empty() {
            id.to_owned()
        } else {
            model.title
        };
        let file = format!("{}.glb", slug(&title));
        Ok(Resolved {
            source: SourceKind::PolyPizza,
            id: slug(&format!(
                "{title}-{}",
                if model.id.is_empty() { id } else { &model.id }
            )),
            page_url: Some(format!("https://poly.pizza/m/{id}")),
            authors: if model.creator.username.is_empty() {
                Vec::new()
            } else {
                vec![model.creator.username]
            },
            license: license.0,
            license_origin: license.1,
            items: vec![Item::url(download).at(file)],
            notes: model
                .tri_count
                .map(|t| vec![format!("{t} triangles")])
                .unwrap_or_default(),
            title,
        })
    }
}

/// Models matching `query`, at most `limit`.
///
/// # Errors
/// No API key, network or API errors.
pub async fn search<H: Http>(
    ctx: &Ctx<'_, H>,
    query: &str,
    limit: usize,
) -> Result<(u64, Vec<Hit>), ImportError> {
    let key = key(ctx)?;
    let mut url = Url::parse(API).map_err(|e| ImportError::Source(e.to_string()))?;
    url.path_segments_mut()
        .map_err(|()| ImportError::Source("bad API URL".to_owned()))?
        .extend(["search", query.trim()]);
    url.query_pairs_mut()
        .append_pair("Limit", &limit.to_string());
    let found: Search = get_json(ctx.http, url.as_str(), Some((KEY_HEADER, key))).await?;
    let hits = found
        .results
        .into_iter()
        .take(limit)
        .map(|m| Hit {
            url: format!("https://poly.pizza/m/{}", m.id),
            id: m.id,
            title: m.title,
            author: m.creator.username,
            license: m.licence,
            triangles: m.tri_count,
        })
        .collect();
    Ok((found.total, hits))
}
