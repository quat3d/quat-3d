//! Sketchfab: downloadable models under their creators' licences, through
//! the Data API v3 (<https://docs.sketchfab.com/data-api/v3/>). Model info
//! and search are public; downloads need the user's API token
//! (`QUAT_MCP_SKETCHFAB_TOKEN`, sent as `Authorization: Token <token>`).
//!
//! - Pages: `https://sketchfab.com/3d-models/<slug>-<uid>`,
//!   `https://sketchfab.com/models/<uid>` (uid: 32 hex digits).
//! - `GET /v3/models/<uid>` → `{uid, name, isDownloadable, license: {slug,
//!   label, url}, user: {username, displayName}, faceCount}`.
//! - `GET /v3/models/<uid>/download` → `{glb: {url, size, expires}, gltf:
//!   {url, size, expires}}`: short-lived signed URLs on Sketchfab's storage
//!   (the host is not part of the documented contract, so any public https
//!   host is accepted for them; they are fetched without the token).
//! - `GET /v3/search?type=models&downloadable=true&q=<q>&count=<n>`.
//!
//! Only redistributable licences are imported (CC0, CC-BY, CC-BY-SA);
//! NC, ND, Standard and Editorial models are refused. The GLB is preferred
//! (`variant: "gltf"` takes the glTF zip instead).

use reqwest::Url;
use serde::{Deserialize, Serialize};

use super::{Ctx, Request, Source, check_url, get_json, host_is, not_found, segments};
use crate::assets::http::{Http, UrlPolicy};
use crate::assets::import::{
    ImportError, Item, LicenseOrigin, Origin, Refresh, Resolved, SourceKind, slug,
};
use crate::assets::license::License;

pub const API: &str = "https://api.sketchfab.com/v3";

#[derive(Debug, Default, Deserialize)]
#[serde(default)]
struct LicenseInfo {
    slug: String,
    label: String,
}

#[derive(Debug, Default, Deserialize)]
#[serde(default, rename_all = "camelCase")]
struct User {
    username: String,
    display_name: String,
}

#[derive(Debug, Default, Deserialize)]
#[serde(default, rename_all = "camelCase")]
struct Model {
    uid: String,
    name: String,
    is_downloadable: bool,
    license: Option<LicenseInfo>,
    user: User,
    face_count: Option<u64>,
}

#[derive(Debug, Default, Deserialize)]
#[serde(default)]
struct Archive {
    url: String,
    size: Option<u64>,
}

#[derive(Debug, Default, Deserialize)]
#[serde(default)]
struct Download {
    glb: Option<Archive>,
    gltf: Option<Archive>,
}

#[derive(Debug, Default, Deserialize)]
#[serde(default)]
struct Search {
    results: Vec<Model>,
}

/// One search hit.
#[derive(Debug, Clone, Serialize)]
pub struct Hit {
    pub id: String,
    pub title: String,
    pub author: String,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub license: Option<String>,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub faces: Option<u64>,
    pub url: String,
}

fn valid_uid(uid: &str) -> bool {
    uid.len() == 32 && uid.bytes().all(|b| b.is_ascii_hexdigit())
}

fn author(user: &User) -> String {
    if user.display_name.is_empty() {
        user.username.clone()
    } else {
        user.display_name.clone()
    }
}

pub struct Sketchfab;

impl Source for Sketchfab {
    fn detect(&self, url: &Url) -> Option<String> {
        if !host_is(url, "sketchfab.com") {
            return None;
        }
        match segments(url).as_slice() {
            [m, uid, ..] if m == "models" && valid_uid(uid) => Some(uid.clone()),
            [m, slug_uid, ..] if m == "3d-models" => slug_uid
                .rsplit('-')
                .next()
                .filter(|u| valid_uid(u))
                .map(str::to_owned),
            _ => None,
        }
    }

    async fn resolve<H: Http>(
        &self,
        ctx: &Ctx<'_, H>,
        id: &str,
        req: &Request,
    ) -> Result<Resolved, ImportError> {
        if !valid_uid(id) {
            return Err(ImportError::Source(format!(
                "`{id}` is not a Sketchfab model uid (32 hex digits, the end of the model's URL)"
            )));
        }
        let missing = || format!("Sketchfab has no model `{id}`");
        let model: Model = get_json(ctx.http, &format!("{API}/models/{id}"), None)
            .await
            .map_err(|e| not_found(e, missing))?;
        if !model.is_downloadable {
            return Err(ImportError::License(format!(
                "\"{}\" is not downloadable on Sketchfab (its creator has not allowed it)",
                model.name
            )));
        }
        let stated = model
            .license
            .as_ref()
            .map(|l| {
                if l.slug.is_empty() {
                    l.label.clone()
                } else {
                    l.slug.clone()
                }
            })
            .unwrap_or_default();
        let license = License::parse(&stated).map_err(|r| ImportError::License(r.to_string()))?;
        let want_gltf = req
            .variant
            .as_deref()
            .is_some_and(|v| v.eq_ignore_ascii_case("gltf"));
        let (url, size, is_zip) = download(ctx, id, want_gltf).await?;
        let title = if model.name.is_empty() {
            id.to_owned()
        } else {
            model.name.clone()
        };
        let mut item = Item::url(url);
        item.size = size;
        item.refresh = Some(Refresh::Sketchfab {
            uid: id.to_owned(),
            gltf: is_zip,
        });
        item = if is_zip {
            item.zip()
        } else {
            item.at(format!("{}.glb", slug(&title)))
        };
        Ok(Resolved {
            source: SourceKind::Sketchfab,
            id: slug(&format!("{title}-{}", &id[..8])),
            page_url: Some(format!("https://sketchfab.com/3d-models/{id}")),
            authors: vec![author(&model.user)]
                .into_iter()
                .filter(|a| !a.is_empty())
                .collect(),
            license,
            license_origin: LicenseOrigin::Source,
            items: vec![item],
            notes: [
                Some(if is_zip { "glTF archive" } else { "GLB" }.to_owned()),
                model.face_count.map(|f| format!("{f} faces")),
            ]
            .into_iter()
            .flatten()
            .collect(),
            title,
        })
    }
}

/// A signed download URL of model `uid`: the GLB, or the glTF zip when
/// `want_gltf` (or when no GLB is offered). Returns the checked URL, its
/// announced size and whether it is the zip. Signed URLs expire after
/// minutes, so [`refresh`] asks again at import time.
async fn download<H: Http>(
    ctx: &Ctx<'_, H>,
    uid: &str,
    want_gltf: bool,
) -> Result<(String, Option<u64>, bool), ImportError> {
    let token = ctx
        .keys
        .sketchfab
        .as_deref()
        .filter(|t| !t.is_empty())
        .ok_or_else(|| {
            ImportError::Source(
                "Sketchfab downloads need your API token: copy it from \
                 https://sketchfab.com/settings/password and set QUAT_MCP_SKETCHFAB_TOKEN (or \
                 --sketchfab-token) where quat-mcp starts"
                    .to_owned(),
            )
        })?;
    let auth = format!("Token {token}");
    let download: Download = get_json(
        ctx.http,
        &format!("{API}/models/{uid}/download"),
        Some(("Authorization", &auth)),
    )
    .await?;
    let (archive, is_zip) = match (want_gltf, download.glb, download.gltf) {
        (false, Some(glb), _) | (true, Some(glb), None) => (glb, false),
        (_, _, Some(gltf)) => (gltf, true),
        (_, None, None) => {
            return Err(ImportError::Source(format!(
                "Sketchfab offers no glTF or GLB download of `{uid}`"
            )));
        }
    };
    let url = check_url(&UrlPolicy::public_https(), &archive.url)?;
    Ok((url, archive.size, is_zip))
}

/// Renews `item`'s signed URL (see [`Refresh::Sketchfab`]) right before the
/// import downloads it.
///
/// # Errors
/// The API's errors; a model that no longer offers the previewed format.
pub async fn refresh<H: Http>(
    ctx: &Ctx<'_, H>,
    item: &mut Item,
    uid: &str,
    gltf: bool,
) -> Result<(), ImportError> {
    let (url, size, is_zip) = download(ctx, uid, gltf).await?;
    if is_zip != gltf {
        return Err(ImportError::Source(format!(
            "Sketchfab no longer offers the previewed format of `{uid}`; preview it again"
        )));
    }
    item.origin = Origin::Url(url);
    item.size = size;
    Ok(())
}

/// Downloadable models matching `query`, at most `limit`.
///
/// # Errors
/// Network or API errors.
pub async fn search<H: Http>(
    ctx: &Ctx<'_, H>,
    query: &str,
    limit: usize,
) -> Result<Vec<Hit>, ImportError> {
    let count = limit.to_string();
    let url = Url::parse_with_params(
        &format!("{API}/search"),
        &[
            ("type", "models"),
            ("downloadable", "true"),
            ("q", query),
            ("count", &count),
        ],
    )
    .map_err(|e| ImportError::Source(e.to_string()))?;
    let found: Search = get_json(ctx.http, url.as_str(), None).await?;
    Ok(found
        .results
        .into_iter()
        .take(limit)
        .map(|m| Hit {
            url: format!("https://sketchfab.com/3d-models/{}", m.uid),
            author: author(&m.user),
            license: m
                .license
                .map(|l| if l.label.is_empty() { l.slug } else { l.label }),
            faces: m.face_count,
            id: m.uid,
            title: m.name,
        })
        .collect())
}
