//! `OpenGameArt` (opengameart.org): art under per-submission licences. No
//! API: the submission page (`https://opengameart.org/content/<slug>`, a
//! Drupal node) lists the licences in `.field-name-field-art-licenses`, the
//! files in `.field-name-field-art-files` (links to
//! `https://opengameart.org/sites/default/files/<name>`) and the submitter
//! as the author (`.field-name-author-submitter`).
//!
//! When a submission offers several licences, the most permissive accepted
//! one is used (CC0, then OGA-BY, CC-BY, CC-BY-SA); NC, ND and GPL-only
//! submissions are refused. Every listed file of an importable type (or a
//! zip) is downloaded; other files are reported.

use reqwest::Url;
use scraper::Html;

use super::{Ctx, Request, Source, check_url, get_page, host_is, html, not_found, segments};
use crate::assets::archive;
use crate::assets::http::{Http, UrlPolicy};
use crate::assets::import::{ImportError, Item, LicenseOrigin, Resolved, SourceKind, slug};
use crate::assets::license::{License, Refusal};

const HOST: &str = "opengameart.org";
/// Most files taken from one submission.
const MAX_FILES: usize = 32;

pub struct OpenGameArt;

fn valid_slug(s: &str) -> bool {
    (1..=128).contains(&s.len())
        && s.bytes()
            .all(|b| b.is_ascii_alphanumeric() || b == b'-' || b == b'_')
}

/// Preference among accepted licences: most permissive first.
fn rank(l: &License) -> u8 {
    match l {
        License::Cc0 => 0,
        License::OgaBy3 => 1,
        License::CcBy4 => 2,
        License::CcBy3 => 3,
        License::CcBySa4 => 4,
        License::CcBySa3 => 5,
        // Never parsed from a page; only ever declared.
        License::Commercial(_) => u8::MAX,
    }
}

/// The best accepted licence among the page's, or why none is.
fn best_license(names: &[String]) -> Result<License, String> {
    let parsed: Vec<Result<License, Refusal>> = names.iter().map(|n| License::parse(n)).collect();
    if let Some(best) = parsed
        .iter()
        .filter_map(|p| p.as_ref().ok())
        .min_by_key(|l| rank(l))
    {
        return Ok(best.clone());
    }
    match parsed.into_iter().find_map(Result::err) {
        Some(refusal) => Err(refusal.to_string()),
        None => Err(Refusal::Unknown(String::new()).to_string()),
    }
}

struct Page {
    title: Option<String>,
    licenses: Vec<String>,
    files: Vec<Url>,
    author: Option<String>,
}

fn parse(page: &str, base: &Url) -> Page {
    let doc = Html::parse_document(page);
    let licenses = html::select(&doc, ".field-name-field-art-licenses .field-item")
        .into_iter()
        .map(html::text)
        .filter(|t| !t.is_empty())
        .collect();
    let files = html::links(&doc, ".field-name-field-art-files a[href]", base);
    let author = html::select(&doc, ".field-name-author-submitter a")
        .first()
        .map(|a| html::text(*a))
        .filter(|a| !a.is_empty());
    let title = html::select(&doc, "h2")
        .first()
        .map(|h| html::text(*h))
        .filter(|t| !t.is_empty())
        .or_else(|| {
            html::title(&doc).map(|t| t.split('|').next().unwrap_or_default().trim().to_owned())
        });
    Page {
        title,
        licenses,
        files,
        author,
    }
}

impl Source for OpenGameArt {
    fn detect(&self, url: &Url) -> Option<String> {
        if !host_is(url, HOST) {
            return None;
        }
        match segments(url).as_slice() {
            [c, s] if c == "content" => Some(s.clone()),
            _ => None,
        }
    }

    async fn resolve<H: Http>(
        &self,
        ctx: &Ctx<'_, H>,
        id: &str,
        _req: &Request,
    ) -> Result<Resolved, ImportError> {
        if !valid_slug(id) {
            return Err(ImportError::Source(format!(
                "`{id}` is not an OpenGameArt submission (as in opengameart.org/content/<name>)"
            )));
        }
        let page_url = format!("https://{HOST}/content/{id}");
        let text = get_page(ctx.http, &page_url)
            .await
            .map_err(|e| not_found(e, || format!("OpenGameArt has no submission `{id}`")))?;
        let base = Url::parse(&page_url).map_err(|e| ImportError::Source(e.to_string()))?;
        let page = parse(&text, &base);
        let license = best_license(&page.licenses).map_err(|reason| {
            ImportError::License(format!(
                "{reason} (the submission lists: {})",
                if page.licenses.is_empty() {
                    "nothing".to_owned()
                } else {
                    page.licenses.join(", ")
                }
            ))
        })?;
        let policy = UrlPolicy::hosts(&[HOST]);
        let mut items = Vec::new();
        let mut other = Vec::new();
        for file in page.files.iter().filter(|u| host_is(u, HOST)) {
            let name = file
                .path()
                .rsplit('/')
                .next()
                .unwrap_or_default()
                .to_ascii_lowercase();
            let decoded = percent_encoding::percent_decode_str(&name)
                .decode_utf8_lossy()
                .into_owned();
            let path = std::path::Path::new(&decoded);
            if std::path::Path::new(&name)
                .extension()
                .is_some_and(|e| e.eq_ignore_ascii_case("zip"))
            {
                items.push(Item::url(check_url(&policy, file.as_str())?).zip());
            } else if archive::allowed(path) {
                items.push(Item::url(check_url(&policy, file.as_str())?));
            } else {
                other.push(decoded);
            }
        }
        if items.is_empty() {
            return Err(ImportError::Source(format!(
                "{page_url} has no importable files (glTF/GLB, PNG, JPEG, Ogg, WAV or zip){}",
                if other.is_empty() {
                    String::new()
                } else {
                    format!("; it has: {}", other.join(", "))
                }
            )));
        }
        items.truncate(MAX_FILES);
        let mut notes = Vec::new();
        if page.licenses.len() > 1 {
            notes.push(format!(
                "offered under {}; imported under {}",
                page.licenses.join(", "),
                license.spdx()
            ));
        }
        if !other.is_empty() {
            notes.push(format!("not imported: {}", other.join(", ")));
        }
        Ok(Resolved {
            source: SourceKind::OpenGameArt,
            id: slug(id),
            title: page.title.unwrap_or_else(|| id.to_owned()),
            page_url: Some(page_url),
            authors: page.author.into_iter().collect(),
            license,
            license_origin: LicenseOrigin::Source,
            items,
            notes,
        })
    }
}
