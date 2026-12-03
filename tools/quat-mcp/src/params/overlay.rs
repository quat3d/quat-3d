//! Input of the debug overlay tools and the `screenshot` `overlays` list
//! (docs/remote-control.md, "Debug overlays").

use schemars::JsonSchema;
use serde::{Deserialize, Serialize};

use super::EntityRef;

/// A debug overlay the renderer can draw over the frame.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, JsonSchema)]
#[serde(rename_all = "lowercase")]
pub enum Overlay {
    /// Collider wireframes: static green, dynamic / kinematic blue, sensors yellow.
    Colliders,
    /// The baked navmesh's polygon edges (cyan).
    Navmesh,
    /// Skeleton bones of skinned meshes (amber, white joint markers).
    Joints,
    /// Patrol routes (magenta).
    Routes,
}

#[derive(Debug, Clone, Default, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct DebugOverlaysParams {
    /// Draw collider wireframes.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub colliders: Option<bool>,
    /// With `colliders`: include static bodies (and colliders without a rigid body).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub static_bodies: Option<bool>,
    /// With `colliders`: include dynamic and kinematic bodies.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub dynamic_bodies: Option<bool>,
    /// With `colliders`: include sensors (trigger volumes).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub sensors: Option<bool>,
    /// Draw the baked navmesh.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub navmesh: Option<bool>,
    /// Draw skeleton bones.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub joints: Option<bool>,
    /// Draw patrol routes.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub routes: Option<bool>,
}

#[derive(Debug, Clone, Default, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct DebugShapesParams {
    /// Only this entity's shapes (id or unique name). The navmesh belongs to
    /// no entity and is left out.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub entity: Option<EntityRef>,
    /// Which shapes (default: all four).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    #[schemars(length(max = 4))]
    pub kinds: Option<Vec<Overlay>>,
    /// Most segments returned (default 1000, at most 20000); `truncated` says
    /// when more existed.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    #[schemars(range(min = 1, max = 20000))]
    pub max: Option<u32>,
}
