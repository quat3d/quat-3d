//! Source adapters for `asset_import` (#293): one module per site, each
//! turning a URL or id into a [`Resolved`] import (downloads, licence,
//! authors) through the [`Source`] trait. API and page responses are
//! untrusted: every URL they name is checked against the adapter's hosts
//! before it is requested, and licences are parsed, never assumed, except
//! for the all-CC0 sites (Poly Haven, ambientCG, Kenney, Quaternius,
//! `KayKit`), whose pages are still checked where they state it.
//!
//! The sites' download mechanics were designed from their public APIs and
//! pages; the cloud development container cannot reach them, so the tests
//! run on fixtures built from that documentation (see each module).

pub mod ambientcg;
pub mod direct;
pub mod kenney;
pub mod opengameart;
pub mod polyhaven;
pub mod polypizza;
pub mod quaternius;
pub mod sketchfab;

use std::future::Future;
use std::path::PathBuf;

use reqwest::Url;
use serde::de::DeserializeOwned;

use super::http::{Http, HttpError, UrlPolicy};
use super::import::{ImportError, Refresh, Resolved, SourceKind};
use super::license::Commercial;

/// Largest API (JSON) response accepted.
pub const MAX_JSON_BYTES: u64 = 16 * 1024 * 1024;
/// Largest HTML page accepted.
pub const MAX_PAGE_BYTES: u64 = 8 * 1024 * 1024;

/// Secrets some sources need. They come from the environment or the
/// command line, never from a tool call (whose arguments clients log).
#[derive(Clone, Default)]
pub struct Keys {
    /// Poly Pizza API key (`QUAT_MCP_POLYPIZZA_KEY`).
    pub poly_pizza: Option<String>,
    /// Sketchfab API token (`QUAT_MCP_SKETCHFAB_TOKEN`).
    pub sketchfab: Option<String>,
}

/// Says which keys are set, never their values.
impl std::fmt::Debug for Keys {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        let set = |k: &Option<String>| if k.is_some() { "set" } else { "unset" };
        f.debug_struct("Keys")
            .field("poly_pizza", &set(&self.poly_pizza))
            .field("sketchfab", &set(&self.sketchfab))
            .finish()
    }
}

/// What the user asked to import.
#[derive(Debug, Clone, Default)]
pub struct Request {
    pub url: Option<String>,
    /// A local file (a zip or a single asset file).
    pub path: Option<PathBuf>,
    /// The source, for an `id` or a local file.
    pub source: Option<SourceKind>,
    /// A source's own id (with `source`).
    pub id: Option<String>,
    /// A licence the user declares (URLs and local files).
    pub license: Option<String>,
    /// A store licence the user declares for a local file they bought
    /// (#338); exclusive with `license`.
    pub commercial: Option<Commercial>,
    /// Source-specific choice: a resolution ("1k", "2k") for Poly Haven
    /// and ambientCG, "glb" / "gltf" for Sketchfab.
    pub variant: Option<String>,
}

/// What an adapter needs: the HTTP client and the secrets.
pub struct Ctx<'a, H> {
    pub http: &'a H,
    pub keys: &'a Keys,
}

/// One source.
pub trait Source {
    /// The source's id in `url`, when it is one of the source's pages.
    fn detect(&self, url: &Url) -> Option<String>;

    /// Resolves the asset `id` (as [`Source::detect`] returns it or the user
    /// gave it).
    fn resolve<H: Http>(
        &self,
        ctx: &Ctx<'_, H>,
        id: &str,
        req: &Request,
    ) -> impl Future<Output = Result<Resolved, ImportError>> + Send;
}

/// The source a URL belongs to and the id in it; `None` for any other URL
/// (imported as a direct download).
#[must_use]
pub fn detect(url: &Url) -> Option<(SourceKind, String)> {
    let hit = |kind: SourceKind, id: Option<String>| id.map(|id| (kind, id));
    hit(SourceKind::PolyHaven, polyhaven::PolyHaven.detect(url))
        .or_else(|| hit(SourceKind::AmbientCg, ambientcg::AmbientCg.detect(url)))
        .or_else(|| hit(SourceKind::Kenney, kenney::Kenney.detect(url)))
        .or_else(|| hit(SourceKind::Quaternius, quaternius::Quaternius.detect(url)))
        .or_else(|| hit(SourceKind::PolyPizza, polypizza::PolyPizza.detect(url)))
        .or_else(|| hit(SourceKind::Sketchfab, sketchfab::Sketchfab.detect(url)))
        .or_else(|| {
            hit(
                SourceKind::OpenGameArt,
                opengameart::OpenGameArt.detect(url),
            )
        })
}

/// Renews every short-lived download URL of `r` (see [`Refresh`]).
///
/// # Errors
/// The source's errors.
pub async fn refresh<H: Http>(ctx: &Ctx<'_, H>, r: &mut Resolved) -> Result<(), ImportError> {
    for item in &mut r.items {
        match item.refresh.clone() {
            Some(Refresh::Sketchfab { uid, gltf }) => {
                sketchfab::refresh(ctx, item, &uid, gltf).await?;
            }
            None => {}
        }
    }
    Ok(())
}

/// Resolves `req` through its source.
///
/// # Errors
/// The adapter's errors; a request naming neither a URL, a path nor a
/// source and id.
pub async fn resolve<H: Http>(ctx: &Ctx<'_, H>, req: &Request) -> Result<Resolved, ImportError> {
    let mut resolved = resolve_raw(ctx, req).await?;
    resolved.sanitize();
    Ok(resolved)
}

async fn resolve_raw<H: Http>(ctx: &Ctx<'_, H>, req: &Request) -> Result<Resolved, ImportError> {
    if let Some(path) = &req.path {
        return direct::local(path, req);
    }
    if req.commercial.is_some() {
        return Err(ImportError::License(COMMERCIAL_LOCAL.to_owned()));
    }
    if let Some(text) = &req.url {
        let url = Url::parse(text.trim())
            .map_err(|_| ImportError::Source(format!("`{text}` is not a valid URL")))?;
        if let Some(kind) = itch(&url) {
            return Err(kind);
        }
        return match detect(&url) {
            Some((kind, id)) => resolve_id(ctx, kind, &id, req).await,
            None => direct::url(&url, req),
        };
    }
    match (req.source, req.id.as_deref()) {
        (Some(kind), Some(id)) => resolve_id(ctx, kind, id, req).await,
        _ => Err(ImportError::Source(
            "give `url`, `path`, or `source` with `id`".to_owned(),
        )),
    }
}

async fn resolve_id<H: Http>(
    ctx: &Ctx<'_, H>,
    kind: SourceKind,
    id: &str,
    req: &Request,
) -> Result<Resolved, ImportError> {
    match kind {
        SourceKind::PolyHaven => polyhaven::PolyHaven.resolve(ctx, id, req).await,
        SourceKind::AmbientCg => ambientcg::AmbientCg.resolve(ctx, id, req).await,
        SourceKind::Kenney => kenney::Kenney.resolve(ctx, id, req).await,
        SourceKind::Quaternius => quaternius::Quaternius.resolve(ctx, id, req).await,
        SourceKind::PolyPizza => polypizza::PolyPizza.resolve(ctx, id, req).await,
        SourceKind::Sketchfab => sketchfab::Sketchfab.resolve(ctx, id, req).await,
        SourceKind::OpenGameArt => opengameart::OpenGameArt.resolve(ctx, id, req).await,
        SourceKind::KayKit => Err(ImportError::Source(KAYKIT_LOCAL.to_owned())),
        SourceKind::Url | SourceKind::Local => Err(ImportError::Source(format!(
            "source `{}` takes `url` or `path`, not `id`",
            kind.slug()
        ))),
    }
}

/// Where a commercial licence may be declared.
pub const COMMERCIAL_LOCAL: &str = "a commercial licence can only be declared for a local file: \
     download the pack you bought from the store in your browser, then import it with `path` \
     (store downloads need the user's login, which quat-mcp never has)";

/// What to do for itch.io (`KayKit` and others).
pub const KAYKIT_LOCAL: &str = "itch.io downloads (KayKit and others) go through itch's \
     browser download page, which quat-mcp does not drive. Download the pack in your browser, \
     then import the zip with `path` and `source: \"kaykit\"` (KayKit packs are CC0; for other \
     itch.io creators pass `license` instead)";

/// itch.io URLs: refused with the local-file route.
fn itch(url: &Url) -> Option<ImportError> {
    let host = url.host_str()?.to_ascii_lowercase();
    (host == "itch.io" || host.ends_with(".itch.io"))
        .then(|| ImportError::Source(KAYKIT_LOCAL.to_owned()))
}

/// Host equality ignoring case and a leading `www.`.
#[must_use]
pub fn host_is(url: &Url, host: &str) -> bool {
    url.host_str().is_some_and(|h| {
        let h = h.to_ascii_lowercase();
        h == host || h.strip_prefix("www.") == Some(host)
    })
}

/// The path segments of `url` (empty ones dropped).
#[must_use]
pub fn segments(url: &Url) -> Vec<String> {
    url.path_segments()
        .map(|s| s.filter(|p| !p.is_empty()).map(str::to_owned).collect())
        .unwrap_or_default()
}

/// GET `url` as JSON of type `T`.
///
/// # Errors
/// HTTP errors, or [`ImportError::BadResponse`] for unexpected JSON.
pub async fn get_json<H: Http, T: DeserializeOwned>(
    http: &H,
    url: &str,
    header: Option<(&str, &str)>,
) -> Result<T, ImportError> {
    let body = match header {
        Some(h) => http.get_with_header(url, MAX_JSON_BYTES, h).await,
        None => http.get(url, MAX_JSON_BYTES).await,
    }?;
    serde_json::from_slice(&body).map_err(|e| ImportError::BadResponse {
        url: url.to_owned(),
        reason: e.to_string(),
    })
}

/// GET `url` as an HTML page (lossy UTF-8).
///
/// # Errors
/// HTTP errors.
pub async fn get_page<H: Http>(http: &H, url: &str) -> Result<String, ImportError> {
    let body = http.get(url, MAX_PAGE_BYTES).await?;
    Ok(String::from_utf8_lossy(&body).into_owned())
}

/// `ImportError::Source("<what> not found")` for a 404, the HTTP error
/// otherwise.
pub fn not_found(e: ImportError, what: impl FnOnce() -> String) -> ImportError {
    match e {
        ImportError::Http(HttpError::Status { status: 404, .. }) => ImportError::Source(what()),
        other => other,
    }
}

/// Checks a URL an API or page named against the adapter's `policy`.
///
/// # Errors
/// [`ImportError::Http`] (refused).
pub fn check_url(policy: &UrlPolicy, url: &str) -> Result<String, ImportError> {
    Ok(policy.check(url)?.to_string())
}

/// HTML helpers over `scraper`.
pub mod html {
    use scraper::{ElementRef, Html, Selector};

    /// Elements matching `css` (a constant selector; an invalid one matches
    /// nothing, which the adapters' tests would catch).
    #[must_use]
    pub fn select<'a>(doc: &'a Html, css: &str) -> Vec<ElementRef<'a>> {
        Selector::parse(css).map_or_else(|_| Vec::new(), |s| doc.select(&s).collect())
    }

    /// The element's text, whitespace collapsed.
    #[must_use]
    pub fn text(el: ElementRef<'_>) -> String {
        el.text()
            .collect::<Vec<_>>()
            .join(" ")
            .split_whitespace()
            .collect::<Vec<_>>()
            .join(" ")
    }

    /// `<meta property="og:title">` (or the `<title>`), trimmed.
    #[must_use]
    pub fn title(doc: &Html) -> Option<String> {
        select(doc, r#"meta[property="og:title"]"#)
            .first()
            .and_then(|m| m.value().attr("content"))
            .map(str::to_owned)
            .or_else(|| select(doc, "title").first().map(|t| text(*t)))
            .map(|t| t.trim().to_owned())
            .filter(|t| !t.is_empty())
    }

    /// Every `href` matching `css`, resolved against `base`.
    #[must_use]
    pub fn links(doc: &Html, css: &str, base: &reqwest::Url) -> Vec<reqwest::Url> {
        select(doc, css)
            .iter()
            .filter_map(|a| a.value().attr("href"))
            .filter_map(|h| base.join(h.trim()).ok())
            .collect()
    }
}

#[cfg(test)]
mod sketchfab_tests;
#[cfg(test)]
mod tests;
