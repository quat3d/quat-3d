//! Imports that name a file rather than a source's asset page: a direct
//! https URL on any public host, or a local file (a zip the user downloaded,
//! for example from itch.io). The licence must be declared (`license`).
//! A local file marked as a pack of an all-CC0 creator (`source: "kaykit"`,
//! `"kenney"`, `"quaternius"`) defaults to that creator's usual licence, but
//! it stays *declared*: nothing proves the file is that creator's pack, so
//! provenance and the confirmation question never present it as stated by
//! the source.

use std::path::Path;

use reqwest::Url;

use super::Request;
use crate::assets::import::{ImportError, Item, LicenseOrigin, Resolved, SourceKind, slug};
use crate::assets::license::License;
use crate::assets::paths::url_file_name;
use crate::assets::sources::COMMERCIAL_LOCAL;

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
    if req.commercial.is_some() {
        return Err(ImportError::License(COMMERCIAL_LOCAL.to_owned()));
    }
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

/// The author and page of a local pack from a known all-CC0 creator.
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
/// No or a refused declared licence (unless `source` is a known CC0
/// creator, whose usual licence is then declared).
pub fn local(path: &Path, req: &Request) -> Result<Resolved, ImportError> {
    let name = path
        .file_name()
        .and_then(|n| n.to_str())
        .ok_or_else(|| ImportError::Source(format!("`{}` has no file name", path.display())))?
        .to_owned();
    let known = req.source.and_then(|k| known_local(k).map(|v| (k, v)));
    // A declared licence wins over the creator's usual one.
    let license = match (&req.commercial, known, &req.license) {
        (Some(_), _, Some(_)) => {
            return Err(ImportError::License(
                "declare either a licence id or a commercial licence, not both".to_owned(),
            ));
        }
        (Some(c), _, None) => License::Commercial(c.clone()),
        (None, Some(_), None) => License::Cc0,
        _ => declared(req, "a local file")?,
    };
    let source = known.map_or(SourceKind::Local, |(k, _)| k);
    let mut notes = Vec::new();
    if let License::Commercial(c) = &license {
        notes.push(format!(
            "declared commercial licence \"{}\": not redistributable. The files stay out of \
             version control (a .gitignore is written into the folder) and games ship only \
             their cooked form",
            c.name
        ));
    } else if known.is_some() && req.license.is_none() {
        notes.push(format!(
            "{} packs are usually CC0, so CC0 is declared for this file; the licence was not \
             read from the file",
            source.name()
        ));
    }
    Ok(Resolved {
        source,
        id: stem_slug(&name),
        title: name,
        page_url: known.map(|(_, (_, page))| page.to_owned()),
        authors: known
            .map(|(_, (author, _))| vec![author.to_owned()])
            .unwrap_or_default(),
        license,
        license_origin: LicenseOrigin::Declared,
        items: vec![Item::file(path)],
        notes,
    })
}
