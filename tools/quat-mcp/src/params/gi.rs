//! The `gi` group of `render_settings_set` (diffuse global illumination:
//! the probe-volume radiance cache, ROADMAP R15.1; docs/remote-control.md
//! "Look tuning"). Ranges are summaries; the engine's
//! `render_settings_schema` is authoritative.

use schemars::JsonSchema;
use serde::{Deserialize, Serialize};

#[derive(Debug, Clone, Default, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct GiParams {
    /// Bounced diffuse light from a probe volume that follows the camera (default false).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub enabled: Option<bool>,
    /// Distance between probes, metres, 0.25..8 (default 1.5; smaller = finer light, smaller volume).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub probe_spacing_m: Option<f64>,
    /// Probes along x and z around the camera, integer 4..32 (default 16).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub probes_xz: Option<u32>,
    /// Probes along y around the camera, integer 2..16 (default 8).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub probes_y: Option<u32>,
    /// Rays traced from each probe every frame, integer 32..256 (default 128).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub rays_per_probe: Option<u32>,
    /// Probe volumes around the camera, each twice the spacing and size of the last, integer 1..3 (default 3).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub cascades: Option<u32>,
    /// Share of the previous light kept each frame, 0.5..0.995 (default 0.97; higher = smoother, slower).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub hysteresis: Option<f64>,
    /// Probes update every N frames, 1/N of them per frame, integer 1..8 (default 4; higher = cheaper, noisier).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub update_period: Option<u32>,
    /// Multiplier on the indirect diffuse light, 0..4 (default 1).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub intensity: Option<f64>,
    /// Lookup offset along the surface normal, in probe spacings, 0..1 (default 0.25).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub normal_bias: Option<f64>,
    /// Lookup offset toward the viewer, in probe spacings, 0..1 (default 0.3).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub view_bias: Option<f64>,
    /// Move probes out of walls and away from nearby surfaces (default true).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub relocation: Option<bool>,
    /// Switch off probes inside geometry or with nothing to light (default true).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub classification: Option<bool>,
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn gi_params_round_trip_and_refuse_unknown_fields() {
        let p: GiParams =
            serde_json::from_str(r#"{"enabled": true, "probe_spacing_m": 1.0, "probes_xz": 24, "update_period": 2}"#,
            )
                .expect("valid gi params");
        assert_eq!(p.enabled, Some(true));
        assert_eq!(p.probes_xz, Some(24));
        assert_eq!(p.update_period, Some(2));
        assert!(serde_json::from_str::<GiParams>(r#"{"bounces": 2}"#).is_err());
    }
}
