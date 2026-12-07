//! Inputs of the prefab tools (`prefab_read`, `prefab_create_variant`; ROADMAP E3.1,
//! docs/design/prefabs.md §8).

use schemars::JsonSchema;
use serde::{Deserialize, Serialize};
use serde_json::{Map, Value};

use super::AssetRefSpec;

#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct PrefabReadParams {
    /// The prefab: a project-relative path ("assets/units/rifleman.prefab.json"),
    /// "guid:<32 hex>", or {guid, path}.
    pub prefab: AssetRefSpec,
    /// true: also return the resolved, flattened node list (nested prefabs and variant
    /// bases expanded). Default false: the document as written, plus its chain.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub resolved: Option<bool>,
}

#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct PrefabCreateVariantParams {
    /// The prefab to derive from: a path, "guid:<32 hex>", or {guid, path}.
    pub base: AssetRefSpec,
    /// Where the variant goes: a project-relative `<name>.prefab.json` under `assets`
    /// (must not exist).
    pub path: String,
    /// The variant's patch: {overrides?, added?, removed?}. `overrides` is keyed by node
    /// path ("" is the root; a child is its 8-hex id; a node inside a nested prefab is
    /// "<instance id>/<inner id>"), each {name?, set: {component: {field: value}},
    /// add: {component: {...}}, remove: [component], parent?}. `added` is
    /// [{id (8 hex), parent (node path), name, components}], `removed` a list of node paths.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub overrides: Option<Map<String, Value>>,
}
