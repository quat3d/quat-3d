//! Inputs of the terrain shape tools (`terrain_get`, `terrain_set`;
//! docs/remote-control.md "Terrain shape"). Ranges are summaries; the engine
//! range-checks every value through the `terrain` component codec.

use schemars::JsonSchema;
use serde::{Deserialize, Serialize};

/// How the terrain is synthesised.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, JsonSchema)]
#[serde(rename_all = "lowercase")]
pub enum Synthesis {
    /// FBM + domain warp + per-tile erosion: hills and small mountains.
    Classic,
    /// Whole-world stream-power pass + ridged refinement + shared erosion
    /// blocks: kilometre-scale eroded ranges.
    Vista,
}

#[derive(Debug, Clone, Default, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct TerrainGetParams {}

/// Terrain fields to change; omitted fields keep their values.
#[derive(Debug, Clone, Default, PartialEq, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct TerrainShapeFields {
    /// "classic" or "vista".
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub synthesis: Option<Synthesis>,
    /// Vista: highest peak above the valley floors in metres, 1..6000 (default 2600).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub relief: Option<f64>,
    /// Vista: 0 rounded crests .. 1 knife-edge aretes (default 0.6).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub ridge_sharpness: Option<f64>,
    /// Vista: ridged detail amplitude as a fraction of the relief, 0..0.5 (default 0.1).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub detail: Option<f64>,
    /// Vista: gully filter strength, 0..2 (default 0.5; 0 = off).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub gullies: Option<f64>,
    /// Vista: seed of the whole-world pass (ranges, valleys, drainage).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub world_seed: Option<u32>,
    /// Vista: side of the world square in metres, 4000..131072 (default 49152).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub world_size: Option<f64>,
    /// Vista: world map texels per side, odd, 65..1025 (default 513).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub world_resolution: Option<u32>,
    /// Vista: uplift belt strength, 0..4 (default 1; 0 flattens the ranges).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub uplift: Option<f64>,
    /// Vista: stream-power erosion steps of the world pass, 0..4000 (default 1000).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub stream_power_steps: Option<u32>,
    /// Vista: fluvial erodibility, 0.05..8 (default 1; higher = denser, deeper valleys).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub stream_power_k: Option<f64>,
    /// Seed of the tile detail noise.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub seed: Option<u32>,
    /// Hydraulic erosion steps per tile (vista: per erosion block), 0..5000.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub erosion_steps: Option<u32>,
    /// Hydraulic dissolution rate, 1/s, 0..10 (default 0.3): erosion strength.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub erosion_rate: Option<f64>,
    /// Sediment capacity, 0..20 (default 0.5).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub erosion_capacity: Option<f64>,
    /// Talus relaxation cycles, 0..8 (default 3).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub erosion_relax: Option<u32>,
    /// Tan of the steepest slope thermal erosion keeps, 0.05..4 (1 = 45 degrees).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub erosion_talus: Option<f64>,
    /// Detail noise periods across a tile, 0.05..64.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub frequency: Option<f64>,
    /// Tile texels per side, 17..8193 (2^n + 1 preferred).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub resolution: Option<u32>,
    /// Tile side in metres.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub tile_size: Option<f64>,
    /// World height where snow takes over, metres (shading only: no regeneration).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub snowline: Option<f64>,
    /// The ground material (shading only): a preset name, or `{preset?, layers:[{texture,
    /// ...}], ...}`. A layer's `texture` is a built-in set or a project texture-set folder
    /// such as "assets/imported/ambientcg/rock023" (cooked first when needed).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub material: Option<serde_json::Value>,
}

#[derive(Debug, Clone, Default, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct TerrainTextureSetsParams {}

#[derive(Debug, Clone, Default, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct TerrainSetParams {
    /// The fields to change.
    pub fields: TerrainShapeFields,
}

impl TerrainShapeFields {
    /// True when no field is given.
    #[must_use]
    pub fn is_empty(&self) -> bool {
        *self == Self::default()
    }
}
