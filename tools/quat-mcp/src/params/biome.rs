//! Inputs of the biome tools (`biome_*`, ROADMAP R14.4); docs/remote-control.md
//! has the engine methods behind them.

use schemars::JsonSchema;
use serde::{Deserialize, Serialize};

use super::EntityRef;

/// A recipe of the biome, by index or by name.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize, JsonSchema)]
#[serde(untagged)]
pub enum RecipeRef {
    /// Index into the biome's `recipes`.
    Index(u32),
    /// The recipe's `name`.
    Name(String),
}

/// A world-space XZ rectangle, `min` inclusive, `max` exclusive.
#[derive(Debug, Clone, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct XzRegion {
    /// Lower corner [x, z] (metres).
    pub min: [f64; 2],
    /// Upper corner [x, z] (metres), greater than `min` on both axes.
    pub max: [f64; 2],
}

#[derive(Debug, Clone, Default, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct BiomePreviewParams {
    /// Entity with a `biome` (default: the first one).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub entity: Option<EntityRef>,
    /// Only this recipe (default: every recipe).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub recipe: Option<RecipeRef>,
    /// Only placements inside this rectangle (default: every resident tile).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub region: Option<XzRegion>,
    /// How many placements to return, spread evenly over the result (0..512, default 32).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    #[schemars(range(max = 512))]
    pub samples: Option<u32>,
}
