//! Inputs of the scatter tools (`scatter_*`, ROADMAP R9.5); docs/remote-control.md
//! has the engine methods behind them and docs/scatter.md the concepts.

use schemars::JsonSchema;
use serde::{Deserialize, Serialize};

use super::EntityRef;

/// What a brush stroke does inside its circle.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, JsonSchema)]
#[serde(rename_all = "snake_case")]
pub enum StrokeOp {
    /// Place new instances (never closer than the brush's `min_spacing`).
    Add,
    /// Remove a `strength` fraction of the instances inside.
    Erase,
}

#[derive(Debug, Clone, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct ScatterStrokeParams {
    /// Entity to paint on (it gets a `scatter_brush` if it has none).
    pub entity: EntityRef,
    /// Circle centre [x, z] in world space (metres).
    pub centre: [f64; 2],
    /// add (default) or erase.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub op: Option<StrokeOp>,
    /// Circle radius in metres (0.001..1000, default 2).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub radius: Option<f64>,
    /// add: placements per square metre (0..100, default 0.5).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub density: Option<f64>,
    /// erase: fraction removed (0..1, default 1).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub strength: Option<f64>,
    /// Seed (>= 1); omit to derive one from the strokes so far.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    #[schemars(range(min = 1))]
    pub seed: Option<u32>,
}

#[derive(Debug, Clone, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct ScatterUndoParams {
    /// Entity whose brush loses its last strokes.
    pub entity: EntityRef,
    /// How many strokes to remove (default 1).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    #[schemars(range(min = 1))]
    pub count: Option<u32>,
}

#[derive(Debug, Clone, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct ScatterInfoParams {
    /// Entity with a `scatter` and / or `scatter_brush`.
    pub entity: EntityRef,
}
