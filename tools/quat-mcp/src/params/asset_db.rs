//! Inputs of the asset-identity tools (`asset_info`, `asset_mint`,
//! `asset_resolve`, `asset_set_import`, `asset_cook_job`; ROADMAP E2.1/E2.4, docs/design/asset-db.md §7).

use schemars::JsonSchema;
use serde::{Deserialize, Serialize};

#[derive(Debug, Clone, Default, PartialEq, Eq, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct AssetInfoParams {
    /// Project-relative path of the asset, e.g. "assets/meshes/crate.glb".
    /// Give exactly one of `path` and `guid`.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub path: Option<String>,
    /// The asset's GUID: 32 hex digits, as `asset_list` and `asset_info` report it.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub guid: Option<String>,
}

#[derive(Debug, Clone, Default, PartialEq, Eq, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct AssetMintParams {
    /// Project-relative path of an asset file under `assets`, `sample-assets`
    /// or `scenes` (or a folder there, which becomes an asset folder).
    pub path: String,
}

/// One reference to resolve: a bare path, `guid:<32 hex>`, or an object with
/// the GUID and the path last seen.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize, JsonSchema)]
#[serde(untagged)]
pub enum AssetRefSpec {
    /// "assets/a.png" or "guid:5f0c3e9a4b7d4c2e8a1d6b93f27e40c1".
    Text(String),
    /// A reference as scenes store it: the GUID and the path hint.
    Object(AssetRefObject),
}

#[derive(Debug, Clone, Default, PartialEq, Eq, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct AssetRefObject {
    /// The asset's GUID (32 hex digits).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub guid: Option<String>,
    /// The project-relative path last known for it.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub path: Option<String>,
}

#[derive(Debug, Clone, Default, PartialEq, Eq, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct AssetResolveParams {
    /// The references to resolve (at most 10000).
    pub refs: Vec<AssetRefSpec>,
}

#[derive(Debug, Clone, Default, PartialEq, Eq, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct AssetReferencesParams {
    /// Project-relative path of the asset. Give exactly one of `path` and `guid`.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub path: Option<String>,
    /// The asset's GUID (32 hex digits).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub guid: Option<String>,
}

#[derive(Debug, Clone, Default, PartialEq, Eq, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct AssetMigrateParams {
    /// true (default): only report what would change. false: write it.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub dry_run: Option<bool>,
}

#[derive(Debug, Clone, Default, PartialEq, Eq, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct AssetMoveParams {
    /// Project-relative path of the asset file or folder to move or rename.
    pub from: String,
    /// Where it goes (must not exist). Keep a file's extension.
    pub to: String,
}

#[derive(Debug, Clone, Default, PartialEq, Eq, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct AssetDuplicateParams {
    /// Project-relative path of the asset file or folder to copy.
    pub from: String,
    /// Where the copy goes (must not exist). Keep a file's extension.
    pub to: String,
}

#[derive(Debug, Clone, Default, PartialEq, Eq, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct AssetDeleteParams {
    /// Project-relative path of the asset (a file, or a folder with everything in it).
    /// Give exactly one of `path` and `guid`.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub path: Option<String>,
    /// The asset's GUID (32 hex digits).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub guid: Option<String>,
    /// Delete even while scenes or scripts reference it (they then show a
    /// missing asset). Default false: a referenced asset is reported, not deleted.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub force: Option<bool>,
}

#[derive(Debug, Clone, Default, PartialEq, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct AssetSetImportParams {
    /// Project-relative path of the asset. Give exactly one of `path` and `guid`.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub path: Option<String>,
    /// The asset's GUID (32 hex digits).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub guid: Option<String>,
    /// The import settings that differ from the defaults, replacing the stored
    /// ones: `{}` restores the defaults. Keys depend on the asset's kind (see
    /// the tool description): texture, model, hdri and audio have settings.
    pub import: serde_json::Map<String, serde_json::Value>,
    /// Models only: re-cook with the new settings as a background job (then
    /// follow it with `asset_cook_job`).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub recook: Option<bool>,
}

#[derive(Debug, Clone, Default, PartialEq, Eq, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct AssetCookJobParams {
    /// The job id `asset_set_import` returned (`cook-1`); omit to list the jobs.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub id: Option<String>,
    /// Stop the job (needs `id`).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub cancel: Option<bool>,
}
