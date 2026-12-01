//! Inputs of the game-camera and follow-rig tools (`camera_active_*`,
//! `camera_follow_*`, ROADMAP G15.2); docs/remote-control.md has the engine
//! methods behind them.

use schemars::JsonSchema;
use serde::{Deserialize, Serialize};

use super::{Components, EntityRef};

#[derive(Debug, Clone, Default, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct CameraActiveGetParams {}

#[derive(Debug, Clone, Default, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct CameraActiveSetParams {
    /// Camera entity (id or unique name) to make the game's active camera.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub entity: Option<EntityRef>,
    /// true: during Play the editor view (and `screenshot`) looks through the
    /// active camera; false: back to the editor's free camera.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub view: Option<bool>,
}

#[derive(Debug, Clone, Default, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct CameraFollowGetParams {
    /// Entity carrying the `follow_rig` (id or unique name). Omit for the rig
    /// on the active camera (or the only rig).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub entity: Option<EntityRef>,
}

#[derive(Debug, Clone, Default, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct CameraFollowSetParams {
    /// Camera entity to drive; a `follow_rig` is added if it has none. Omit
    /// for the active camera's rig.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub entity: Option<EntityRef>,
    /// Entity to follow: a unique name (kept, so scene files refer by name)
    /// or an id.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub target: Option<EntityRef>,
    /// Heading in degrees: 0 looks along +X, -90 along -Z.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub yaw_deg: Option<f64>,
    /// Pitch in degrees (negative looks down).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub pitch_deg: Option<f64>,
    /// Metres from the pivot (clamped to `min_distance`..`max_distance`).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub distance: Option<f64>,
    /// Camera-right offset in metres (negative: left shoulder).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub shoulder_offset: Option<f64>,
    /// true: cut there now (no smoothing) — for deterministic screenshots.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub immediate: Option<bool>,
    /// `follow_rig_input` fields: the input actions that orbit and zoom.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub input: Option<Components>,
    /// Any other `follow_rig` fields (pivot offset, limits, half-lives,
    /// look-ahead, collision, ...).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub more: Option<Components>,
}
