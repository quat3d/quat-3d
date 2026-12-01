//! Quaternius (quaternius.com, CC0): low-poly packs and rigged characters.
//! No API: a pack page (`https://quaternius.com/packs/<pack>.html`) links
//! its downloads. Direct `.zip` links on quaternius.com are imported; packs
//! hosted elsewhere (Google Drive folders, Patreon, itch.io) need the
//! browser, and the error says to import the downloaded zip with `path` and
//! `source: "quaternius"`. The page must state CC0.

use reqwest::Url;
use scraper::Html;

use super::kenney::page_license;
use super::{Ctx, Request, Source, check_url, get_page, host_is, html, not_found, segments};
use crate::assets::http::{Http, UrlPolicy};
use crate::assets::import::{ImportError, Item, Resolved, SourceKind, slug};

const HOST: &str = "quaternius.com";

pub struct Quaternius;

/// A pack page name: `[A-Za-z0-9_-]`, without `.html`.
fn valid_pack(s: &str) -> bool {
    (1..=96).contains(&s.len())
        && s.bytes()
            .all(|b| b.is_ascii_alphanumeric() || b == b'_' || b == b'-')
}

impl Source for Quaternius {
    fn detect(&self, url: &Url) -> Option<String> {
        if !host_is(url, HOST) {
            return None;
        }
        match segments(url).as_slice() {
            [p, page] if p == "packs" => {
                Some(page.strip_suffix(".html").unwrap_or(page).to_owned())
            }
            _ => None,
        }
    }

    async fn resolve<H: Http>(
        &self,
        ctx: &Ctx<'_, H>,
        id: &str,
        req: &Request,
    ) -> Result<Resolved, ImportError> {
        if !valid_pack(id) {
            return Err(ImportError::Source(format!(
                "`{id}` is not a Quaternius pack page (as in quaternius.com/packs/<pack>.html)"
            )));
        }
        let page_url = format!("https://{HOST}/packs/{id}.html");
        let page = get_page(ctx.http, &page_url)
            .await
            .map_err(|e| not_found(e, || format!("Quaternius has no pack page `{id}`")))?;
        let base = Url::parse(&page_url).map_err(|e| ImportError::Source(e.to_string()))?;
        let (zip, elsewhere, title, text) = {
            let doc = Html::parse_document(&page);
            let links = html::links(&doc, "a[href]", &base);
            let zip = links
                .iter()
                .find(|u| host_is(u, HOST) && u.path().to_ascii_lowercase().ends_with(".zip"))
                .cloned();
            let elsewhere: Vec<String> = links
                .iter()
                .filter_map(|u| u.host_str().map(str::to_ascii_lowercase))
                .filter(|h| {
                    ["drive.google.com", "patreon.com", "itch.io"]
                        .iter()
                        .any(|d| h == d || h.ends_with(&format!(".{d}")))
                })
                .collect();
            let title = html::title(&doc);
            let text = html::select(&doc, "body")
                .first()
                .map(|b| html::text(*b))
                .unwrap_or_default();
            (zip, elsewhere, title, text)
        };
        let Some(zip) = zip else {
            let hosted = if elsewhere.is_empty() {
                String::new()
            } else {
                let mut hosts = elsewhere;
                hosts.dedup();
                format!(" (the page links to {})", hosts.join(", "))
            };
            return Err(ImportError::Source(format!(
                "{page_url} has no direct download on quaternius.com{hosted}. Download the pack \
                 in your browser and import the zip with `path` and `source: \"quaternius\"`"
            )));
        };
        let (license, origin) = page_license(&text, req, "Quaternius")?;
        let policy = UrlPolicy::hosts(&[HOST]);
        Ok(Resolved {
            source: SourceKind::Quaternius,
            id: slug(id),
            title: title.unwrap_or_else(|| id.to_owned()),
            page_url: Some(page_url),
            authors: vec!["Quaternius".to_owned()],
            license,
            license_origin: origin,
            items: vec![Item::url(check_url(&policy, zip.as_str())?).zip()],
            notes: Vec::new(),
        })
    }
}
