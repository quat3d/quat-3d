//! Imports that name a file rather than a source's asset page: a direct
//! https URL on any public host, or a local file (a zip the user downloaded,
//! for example from itch.io). The licence must be declared (`license`),
//! except for local files of the all-CC0 sources (`source: "kaykit"`,
//! `"kenney"`, `"quaternius"`), whose licence is known.

use std::path::Path;

use reqwest::Url;

use super::Request;
use crate::assets::import::{ImportError, Item, LicenseOrigin, Resolved, SourceKind, slug};
use crate::assets::license::License;
use crate::assets::paths::url_file_name;

/// The declared licence, parsed; refused when missing, unknown or
/// non-redistributable.
fn declared(req: &Request, what: &str) -> Result<License, ImportError> {
    let text = req.license.as_deref().ok_or_else(|| {
        ImportError::License(format!(
            "{what} does not state a licence; pass `license` (for example \"CC0-1.0\" or \
             \"CC-BY-4.0\") if you know it, or import from the asset's page on a supported site"
        ))
    })?;
    License::parse(text).map_err(|r| ImportError::License(r.to_string()))
}

/// The file's stem as a folder id.
fn stem_slug(name: &str) -> String {
    let stem = Path::new(name)
        .file_stem()
        .and_then(|s| s.to_str())
        .unwrap_or(name);
    slug(stem)
}

/// A direct download URL.
///
/// # Errors
/// No or a refused declared licence.
pub fn url(url: &Url, req: &Request) -> Result<Resolved, ImportError> {
    if url.scheme() != "https" {
        return Err(ImportError::Source(format!(
            "only https URLs can be imported, not `{url}`"
        )));
    }
    let license = declared(req, "a direct URL")?;
    let text = url.as_str();
    let name = url_file_name(text).unwrap_or("download").to_owned();
    let name = percent_encoding::percent_decode_str(&name)
        .decode_utf8_lossy()
        .into_owned();
    Ok(Resolved {
        source: SourceKind::Url,
        id: stem_slug(&name),
        title: name,
        page_url: Some(text.to_owned()),
        authors: Vec::new(),
        license,
        license_origin: LicenseOrigin::Declared,
        items: vec![Item::url(text)],
        notes: Vec::new(),
    })
}

/// The licence and page of a local pack from a known all-CC0 source.
fn known_local(kind: SourceKind) -> Option<(&'static str, &'static str)> {
    match kind {
        SourceKind::KayKit => Some(("Kay Lousberg (KayKit)", "https://kaylousberg.itch.io/")),
        SourceKind::Kenney => Some(("Kenney", "https://kenney.nl/assets")),
        SourceKind::Quaternius => Some(("Quaternius", "https://quaternius.com/")),
        _ => None,
    }
}

/// A local file.
///
/// # Errors
/// No or a refused declared licence (unless `source` is a known CC0 one).
pub fn local(path: &Path, req: &Request) -> Result<Resolved, ImportError> {
    let name = path
        .file_name()
        .and_then(|n| n.to_str())
        .ok_or_else(|| ImportError::Source(format!("`{}` has no file name", path.display())))?
        .to_owned();
    let known = req.source.and_then(|k| known_local(k).map(|v| (k, v)));
    let (source, license, origin, authors, page) = match (known, &req.license) {
        // A declared licence wins: the user knows better than the default.
        (Some((kind, (author, page))), None) => (
            kind,
            License::Cc0,
            LicenseOrigin::Source,
            vec![author.to_owned()],
            Some(page.to_owned()),
        ),
        (known, _) => (
            known.map_or(SourceKind::Local, |(k, _)| k),
            declared(req, "a local file")?,
            LicenseOrigin::Declared,
            known
                .map(|(_, (a, _))| vec![a.to_owned()])
                .unwrap_or_default(),
            known.map(|(_, (_, p))| p.to_owned()),
        ),
    };
    let mut notes = Vec::new();
    if origin == LicenseOrigin::Source {
        notes.push(format!(
            "{} packs are CC0; the licence was not read from the file",
            source.name()
        ));
    }
    Ok(Resolved {
        source,
        id: stem_slug(&name),
        title: name,
        page_url: page,
        authors,
        license,
        license_origin: origin,
        items: vec![Item::file(path)],
        notes,
    })
}
