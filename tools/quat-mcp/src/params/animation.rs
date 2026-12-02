//! Input of the animation tools (docs/remote-control.md, "Animation").

use schemars::JsonSchema;
use serde::{Deserialize, Serialize};

use super::EntityRef;

/// Frame the joint transforms are given in.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, JsonSchema)]
#[serde(rename_all = "lowercase")]
pub enum PoseSpace {
    /// World space (default).
    World,
    /// Relative to the parent joint (root joints: to the skinned entity).
    Local,
}

#[derive(Debug, Clone, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct AnimationPoseParams {
    /// A model root (the entity with the `animator`) or one skinned mesh:
    /// integer id (preferred) or exact unique name. Every skinned mesh in its
    /// subtree is reported.
    pub entity: EntityRef,
    /// Only these joints, by name (up to 256). Omit for all.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub joints: Option<Vec<String>>,
    /// "world" (default) or "local".
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub space: Option<PoseSpace>,
}

#[cfg(test)]
mod tests {
    use serde_json::json;

    use super::*;

    #[test]
    fn pose_params_round_trip() {
        let p: AnimationPoseParams = serde_json::from_value(
            json!({"entity": "hero", "joints": ["Hips"], "space": "local"}),
        )
        .unwrap();
        assert_eq!(p.space, Some(PoseSpace::Local));
        let v = serde_json::to_value(&p).unwrap();
        assert_eq!(v, json!({"entity": "hero", "joints": ["Hips"], "space": "local"}));
        assert!(
            serde_json::from_value::<AnimationPoseParams>(json!({"entity": 1, "space": "bone"}))
                .is_err()
        );
    }
}
