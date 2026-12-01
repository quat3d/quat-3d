//! What a source adapter resolves (#293): the source, the asset's
//! identity and licence, and the items to download or read.

use std::path::PathBuf;

use serde::Serialize;

use crate::assets::license::License;

/// The sources `asset_import` knows.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize)]
#[serde(rename_all = "snake_case")]
pub enum SourceKind {
    PolyHaven,
    AmbientCg,
    Kenney,
    Quaternius,
    KayKit,
    PolyPizza,
    Sketchfab,
    OpenGameArt,
    /// A direct https URL on any public host.
    Url,
    /// A file on this machine.
    Local,
}

impl SourceKind {
    /// The source's name as people write it.
    #[must_use]
    pub const fn name(self) -> &'static str {
        match self {
            Self::PolyHaven => "Poly Haven",
            Self::AmbientCg => "ambientCG",
            Self::Kenney => "Kenney",
            Self::Quaternius => "Quaternius",
            Self::KayKit => "KayKit",
            Self::PolyPizza => "Poly Pizza",
            Self::Sketchfab => "Sketchfab",
            Self::OpenGameArt => "OpenGameArt",
            Self::Url => "URL",
            Self::Local => "local file",
        }
    }

    /// The directory name under [`IMPORT_DIR`].
    #[must_use]
    pub const fn slug(self) -> &'static str {
        match self {
            Self::PolyHaven => "polyhaven",
            Self::AmbientCg => "ambientcg",
            Self::Kenney => "kenney",
            Self::Quaternius => "quaternius",
            Self::KayKit => "kaykit",
            Self::PolyPizza => "polypizza",
            Self::Sketchfab => "sketchfab",
            Self::OpenGameArt => "opengameart",
            Self::Url => "url",
            Self::Local => "local",
        }
    }
}

/// Where a file of the import comes from.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Origin {
    Url(String),
    File(PathBuf),
}

impl Origin {
    pub(super) fn label(&self) -> String {
        match self {
            Self::Url(u) => u.clone(),
            Self::File(p) => p.display().to_string(),
        }
    }
}

/// A download whose URL is short-lived: the import asks the source for a
/// fresh one right before fetching (the preview's may have expired).
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Refresh {
    /// Sketchfab's signed `/download` URL (about 5 minutes) of model `uid`,
    /// the glTF zip when `gltf`, else the GLB.
    Sketchfab { uid: String, gltf: bool },
}

/// One download (or local file) of an import.
#[derive(Debug, Clone)]
pub struct Item {
    pub origin: Origin,
    /// Where a single file lands, relative to the destination. Archives
    /// unpack at the destination root and ignore it. Default: the URL's or
    /// file's own name.
    pub path: Option<PathBuf>,
    /// Size the source announced, if any (the download is held to it).
    pub size: Option<u64>,
    /// The item is a zip archive to unpack (else detected from its name and
    /// first bytes).
    pub archive: bool,
    /// MD5 the source publishes (Poly Haven), checked after the download.
    pub md5: Option<String>,
    /// How to renew a short-lived URL before the download.
    pub refresh: Option<Refresh>,
}

impl Item {
    /// A download from `url`, everything else unknown.
    #[must_use]
    pub fn url(url: impl Into<String>) -> Self {
        Self {
            origin: Origin::Url(url.into()),
            path: None,
            size: None,
            archive: false,
            md5: None,
            refresh: None,
        }
    }

    /// The local file `path`.
    #[must_use]
    pub fn file(path: impl Into<PathBuf>) -> Self {
        Self {
            origin: Origin::File(path.into()),
            path: None,
            size: None,
            archive: false,
            md5: None,
            refresh: None,
        }
    }

    #[must_use]
    pub fn at(mut self, path: impl Into<PathBuf>) -> Self {
        self.path = Some(path.into());
        self
    }

    #[must_use]
    pub fn sized(mut self, size: u64) -> Self {
        self.size = Some(size);
        self
    }

    #[must_use]
    pub fn zip(mut self) -> Self {
        self.archive = true;
        self
    }
}

/// Where the licence came from.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize)]
#[serde(rename_all = "snake_case")]
pub enum LicenseOrigin {
    /// The source states it (its API or page).
    Source,
    /// The user declared it (`license`), for a URL or local file.
    Declared,
}

/// What a source adapter resolved: everything the import needs, before
/// anything large is downloaded.
#[derive(Debug, Clone)]
pub struct Resolved {
    pub source: SourceKind,
    /// A short id for the destination folder (`[a-z0-9_-]`).
    pub id: String,
    pub title: String,
    /// The asset's page, for provenance and credits.
    pub page_url: Option<String>,
    pub authors: Vec<String>,
    pub license: License,
    pub license_origin: LicenseOrigin,
    pub items: Vec<Item>,
    /// Facts worth telling the user (chosen format, resolution, ...).
    pub notes: Vec<String>,
}
