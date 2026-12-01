//! Kenney (kenney.nl, CC0): stylised asset packs. No API: the asset page
//! (`https://kenney.nl/assets/<slug>`) links the pack's zip
//! (`https://kenney.nl/media/pages/assets/<slug>/<hash>/kenney_<name>.zip`)
//! from its download button and states the licence ("Creative Commons
//! CC0"). The zip holds the formats side by side (`Models/GLTF format/`,
//! `Models/FBX format/`, ...); the import keeps glTF and textures.

use reqwest::Url;
use scraper::Html;

use super::{Ctx, Request, Source, check_url, get_page, host_is, html, not_found, segments};
use crate::assets::http::{Http, UrlPolicy};
use crate::assets::import::{ImportError, Item, LicenseOrigin, Resolved, SourceKind, slug};
use crate::assets::license::License;

const HOST: &str = "kenney.nl";

pub struct Kenney;

/// A Kenney asset slug: `[a-z0-9-]`.
fn valid_slug(s: &str) -> bool {
    (1..=96).contains(&s.len())
        && s.bytes()
            .all(|b| b.is_ascii_lowercase() || b.is_ascii_digit() || b == b'-')
}

/// The licence a CC0 site's page states, else the declared one.
pub(super) fn page_license(
    page_text: &str,
    req: &Request,
    site: &str,
) -> Result<(License, LicenseOrigin), ImportError> {
    if page_text.to_ascii_lowercase().contains("cc0") {
        return Ok((License::Cc0, LicenseOrigin::Source));
    }
    match &req.license {
        Some(text) => License::parse(text)
            .map(|l| (l, LicenseOrigin::Declared))
            .map_err(|r| ImportError::License(r.to_string())),
        None => Err(ImportError::License(format!(
            "the {site} page does not state CC0 as expected; check the page and pass `license` \
             if you know it"
        ))),
    }
}

impl Source for Kenney {
    fn detect(&self, url: &Url) -> Option<String> {
        if !host_is(url, HOST) {
            return None;
        }
        match segments(url).as_slice() {
            [a, s] if a == "assets" => Some(s.clone()),
            _ => None,
        }
    }

    async fn resolve<H: Http>(
        &self,
        ctx: &Ctx<'_, H>,
        id: &str,
        req: &Request,
    ) -> Result<Resolved, ImportError> {
        if !valid_slug(id) {
            return Err(ImportError::Source(format!(
                "`{id}` is not a Kenney asset name (as in kenney.nl/assets/<name>)"
            )));
        }
        let page_url = format!("https://{HOST}/assets/{id}");
        let page = get_page(ctx.http, &page_url)
            .await
            .map_err(|e| not_found(e, || format!("Kenney has no asset page `{id}`")))?;
        let base = Url::parse(&page_url).map_err(|e| ImportError::Source(e.to_string()))?;
        let (zip, title, text) = {
            let doc = Html::parse_document(&page);
            let zip = html::links(&doc, "a[href]", &base)
                .into_iter()
                .find(|u| host_is(u, HOST) && u.path().to_ascii_lowercase().ends_with(".zip"));
            let title = html::title(&doc).map(|t| {
                t.split(['·', '|'])
                    .next()
                    .unwrap_or_default()
                    .trim()
                    .to_owned()
            });
            let text = html::select(&doc, "body")
                .first()
                .map(|b| html::text(*b))
                .unwrap_or_default();
            (zip, title, text)
        };
        let zip = zip.ok_or_else(|| {
            ImportError::Source(format!(
                "no pack download (a .zip link on kenney.nl) on {page_url}; the page layout may \
                 have changed. Download it in your browser and import the zip with `path` and \
                 `source: \"kenney\"`"
            ))
        })?;
        let (license, origin) = page_license(&text, req, "Kenney")?;
        let policy = UrlPolicy::hosts(&[HOST]);
        Ok(Resolved {
            source: SourceKind::Kenney,
            id: slug(id),
            title: title
                .filter(|t| !t.is_empty())
                .unwrap_or_else(|| id.to_owned()),
            page_url: Some(page_url),
            authors: vec!["Kenney".to_owned()],
            license,
            license_origin: origin,
            items: vec![Item::url(check_url(&policy, zip.as_str())?).zip()],
            notes: Vec::new(),
        })
    }
}
