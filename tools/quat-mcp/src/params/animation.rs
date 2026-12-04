//! Input of the animation tools (docs/remote-control.md, "Animation").

use std::collections::BTreeMap;

use schemars::JsonSchema;
use serde::{Deserialize, Serialize};

use super::EntityRef;

/// Frame the joint transforms are given in.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, JsonSchema)]
#[serde(rename_all = "lowercase")]
pub enum PoseSpace {
    /// World space (default).
    World,
    /// Relative to the parent joint (root joints: to the model's frame).
    Local,
}

#[derive(Debug, Clone, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct AnimationPoseParams {
    /// A model root (the entity with the `animator`) or one skinned mesh:
    /// integer id (preferred) or exact unique name. Every skinned mesh in its
    /// subtree is reported.
    pub entity: EntityRef,
    /// Only these joints, by name (up to 256; repeats count once). Omit for all.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    #[schemars(length(min = 1, max = 256))]
    pub joints: Option<Vec<String>>,
    /// "world" (default) or "local".
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub space: Option<PoseSpace>,
}

#[derive(Debug, Clone, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct AnimationParamsParams {
    /// The entity with the `anim_state_machine` (a model root): integer id
    /// (preferred) or exact unique name.
    pub entity: EntityRef,
}

/// A parameter value: a number, or a boolean (stored as 1 / 0).
#[derive(Debug, Clone, Copy, PartialEq, Serialize, Deserialize, JsonSchema)]
#[serde(untagged)]
pub enum ParamValue {
    /// A number.
    Number(f64),
    /// A boolean (1 / 0).
    Flag(bool),
}

#[derive(Debug, Clone, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct AnimationSetParamsParams {
    /// The entity with the `anim_state_machine`: integer id (preferred) or
    /// exact unique name.
    pub entity: EntityRef,
    /// Parameter values by name; each must be declared by the machine.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub parameters: Option<BTreeMap<String, ParamValue>>,
    /// Jump to this state (entered on the next simulated frame, play mode).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub state: Option<String>,
}

/// One bus's settings; omitted fields keep their value.
#[derive(Debug, Clone, Default, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct BusMix {
    /// Linear gain, 0..4 (1 = unity, 0.5 is about -6 dB).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    #[schemars(range(min = 0.0, max = 4.0))]
    pub volume: Option<f64>,
    /// Silence the bus (its volume is kept).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub muted: Option<bool>,
}

/// The buses to change; omitted buses keep their settings.
#[derive(Debug, Clone, Default, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct AudioBuses {
    /// Everything (the master gain).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub master: Option<BusMix>,
    /// Music.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub music: Option<BusMix>,
    /// Sound effects (audio sources default to it).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub sfx: Option<BusMix>,
    /// Interface sounds.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub ui: Option<BusMix>,
    /// Ambience.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub ambience: Option<BusMix>,
}

#[derive(Debug, Clone, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct AudioSetMixParams {
    /// The buses to change.
    pub buses: AudioBuses,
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

    #[test]
    fn schema_bounds_the_joint_list() {
        let schema = serde_json::to_value(schemars::schema_for!(AnimationPoseParams)).unwrap();
        let joints = &schema["properties"]["joints"];
        assert_eq!(joints["minItems"], 1, "{joints}");
        assert_eq!(joints["maxItems"], 256, "{joints}");
    }

    #[test]
    fn set_params_take_numbers_and_flags() {
        let p: AnimationSetParamsParams = serde_json::from_value(
            json!({"entity": 3, "parameters": {"speed": 2.5, "armed": true}, "state": "run"}),
        )
        .unwrap();
        assert_eq!(
            serde_json::to_value(&p).unwrap(),
            json!({"entity": 3, "parameters": {"armed": true, "speed": 2.5}, "state": "run"})
        );
        assert!(
            serde_json::from_value::<AnimationSetParamsParams>(
                json!({"entity": 3, "parameters": {"speed": "fast"}})
            )
            .is_err()
        );
    }

    #[test]
    fn the_mix_names_its_buses() {
        let p: AudioSetMixParams =
            serde_json::from_value(json!({"buses": {"music": {"volume": 0.5}, "ui": {"muted": true}}}))
                .unwrap();
        assert_eq!(
            serde_json::to_value(&p).unwrap(),
            json!({"buses": {"music": {"volume": 0.5}, "ui": {"muted": true}}})
        );
        assert!(
            serde_json::from_value::<AudioSetMixParams>(json!({"buses": {"voice": {"volume": 1}}}))
                .is_err()
        );
    }
}
