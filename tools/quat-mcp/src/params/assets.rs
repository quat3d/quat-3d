//! `asset_import` (#293) and the source choice of `asset_search`.

use schemars::JsonSchema;
use serde::{Deserialize, Serialize};

use crate::assets::import::SourceKind;

/// A source `asset_import` takes an `id` from, or a local file's origin.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, JsonSchema)]
#[serde(rename_all = "snake_case")]
pub enum ImportSource {
    /// Poly Haven (CC0): an id such as "`fir_sapling`".
    Polyhaven,
    /// ambientCG (CC0): an id such as "Rock023".
    Ambientcg,
    /// Kenney (CC0): a pack name as in kenney.nl/assets/<name>; for `path`,
    /// marks a Kenney zip (CC0).
    Kenney,
    /// Quaternius (CC0): a pack page name; for `path`, marks a Quaternius
    /// zip (CC0).
    Quaternius,
    /// `KayKit` (itch.io, CC0): only with `path`, a pack zip downloaded from
    /// itch.io.
    Kaykit,
    /// Poly Pizza: a model id (needs the server's Poly Pizza key).
    Polypizza,
    /// Sketchfab: a model uid (needs the server's Sketchfab token).
    Sketchfab,
    /// `OpenGameArt`: a submission name as in opengameart.org/content/<name>.
    Opengameart,
}

impl From<ImportSource> for SourceKind {
    fn from(s: ImportSource) -> Self {
        match s {
            ImportSource::Polyhaven => Self::PolyHaven,
            ImportSource::Ambientcg => Self::AmbientCg,
            ImportSource::Kenney => Self::Kenney,
            ImportSource::Quaternius => Self::Quaternius,
            ImportSource::Kaykit => Self::KayKit,
            ImportSource::Polypizza => Self::PolyPizza,
            ImportSource::Sketchfab => Self::Sketchfab,
            ImportSource::Opengameart => Self::OpenGameArt,
        }
    }
}

/// The kind of a declared licence object.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, JsonSchema)]
#[serde(rename_all = "snake_case")]
pub enum DeclaredLicenseKind {
    /// A store licence the user bought (Fab Standard License, "royalty
    /// free"): usable in their games, not redistributable as files.
    Commercial,
}

/// A licence the user declares as an object (#338).
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct DeclaredLicense {
    pub kind: DeclaredLicenseKind,
    /// The store licence's name, e.g. "Fab Standard License".
    pub name: String,
    /// Proof of purchase: an order id or receipt reference (recorded).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub proof: Option<String>,
}

/// `license`: an SPDX id, or a declared licence object.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize, JsonSchema)]
#[serde(untagged)]
pub enum LicenseParam {
    /// An SPDX id such as "CC0-1.0" or "CC-BY-4.0".
    Id(String),
    /// `{"kind": "commercial", "name": ..., "proof"?: ...}`.
    Declared(DeclaredLicense),
}

#[derive(Debug, Clone, Default, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct AssetImportParams {
    /// An asset page (Poly Haven, ambientCG, Kenney, Quaternius, Poly Pizza,
    /// Sketchfab, `OpenGameArt`) or a direct https link to a .glb/.gltf/.fbx/.zip/
    /// .png/.jpg/.ktx2/.hdr/.exr/.ogg/.wav file (then `license` is required).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub url: Option<String>,
    /// A local file (zip or single asset), absolute or relative to the
    /// project; it must be inside the project or the user's Downloads
    /// folder (or another configured import root).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub path: Option<String>,
    /// The source of `id`, or of the local file at `path`.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub source: Option<ImportSource>,
    /// The source's own id for the asset (with `source`).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub id: Option<String>,
    /// The licence, when the source does not state one (direct URLs, local
    /// files): an SPDX id such as "CC0-1.0", "CC-BY-4.0", "CC-BY-SA-4.0",
    /// "OGA-BY-3.0", or for a pack the user bought, `{"kind": "commercial",
    /// "name": "Fab Standard License", "proof"?: "order id"}` (local files
    /// only). Only what the user told you; never guess.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub license: Option<LicenseParam>,
    /// Which download: a resolution ("1k", "2k", "4k") for Poly Haven and
    /// ambientCG (or an exact ambientCG one such as "2K-PNG"); "glb" or
    /// "gltf" for Sketchfab.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub variant: Option<String>,
    /// Project-relative folder under assets/ (default:
    /// assets/imported/<source>/<id>).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub dest: Option<String>,
    /// Replace an earlier `asset_import` at the destination (never any
    /// other folder).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub overwrite: Option<bool>,
    /// Resolve and show the licence, size and destination without
    /// downloading anything; returns a `plan` id.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub preview: Option<bool>,
    /// A `plan` id from a preview: import it (the user is asked first).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub plan: Option<String>,
}

/// Where `asset_search` looks.
#[derive(Debug, Clone, Copy, Default, PartialEq, Eq, Serialize, Deserialize, JsonSchema)]
#[serde(rename_all = "snake_case")]
pub enum SearchSource {
    /// Poly Haven models (CC0), the default.
    #[default]
    Polyhaven,
    /// ambientCG materials, HDRIs and models (CC0).
    Ambientcg,
    /// Sketchfab downloadable models (licences vary; check each).
    Sketchfab,
    /// Poly Pizza low-poly models (CC0 / CC-BY; needs the server's key).
    Polypizza,
}
