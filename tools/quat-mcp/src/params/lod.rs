//! The `lod` group of `render_settings_set` (instance levels of detail,
//! ROADMAP R9.4.2; docs/remote-control.md "Look tuning"). Ranges are
//! summaries; the engine's `render_settings_schema` is authoritative.

use schemars::JsonSchema;
use serde::{Deserialize, Serialize};

#[derive(Debug, Clone, Default, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct LodParams {
    /// Draw coarser mesh levels as instances shrink on screen (default true; off for A/B profiling).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub enabled: Option<bool>,
    /// Screen size (bounding diameter / screen height) below which LOD 1 is drawn, 0..4 (default 0.25).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub screen_threshold_1: Option<f64>,
    /// Screen size below which LOD 2 is drawn, at most LOD 1's (default 0.1).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub screen_threshold_2: Option<f64>,
    /// Screen size below which LOD 3 is drawn, at most LOD 2's (default 0.04).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub screen_threshold_3: Option<f64>,
    /// Relative band a size must cross past a threshold to change level, 0..0.5 (default 0.1).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub hysteresis: Option<f64>,
    /// Frames a level change dithers over, integer 0..64 (default 8; 0 = switch at once).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub crossfade_frames: Option<u32>,
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn lod_params_round_trip_and_refuse_unknown_fields() {
        let p: LodParams =
            serde_json::from_str(r#"{"screen_threshold_1": 0.3, "crossfade_frames": 4}"#)
                .expect("valid lod params");
        assert_eq!(p.screen_threshold_1, Some(0.3));
        assert_eq!(p.crossfade_frames, Some(4));
        assert!(serde_json::from_str::<LodParams>(r#"{"screen_thresholds": [1]}"#).is_err());
    }
}
