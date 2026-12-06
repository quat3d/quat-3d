//! The `gi` group of `render_settings_set` (diffuse global illumination:
//! the probe-volume radiance cache, ROADMAP R15.1; docs/remote-control.md
//! "Look tuning"). Ranges are summaries; the engine's
//! `render_settings_schema` is authoritative.

use schemars::JsonSchema;
use serde::{Deserialize, Serialize, Serializer};

/// The word that asks the engine to pick the probe spacing.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Deserialize, JsonSchema)]
#[serde(rename_all = "lowercase")]
pub enum AutoWord {
    Auto,
}

/// `probe_spacing`: "auto" or a distance in metres.
#[derive(Debug, Clone, Copy, PartialEq, Deserialize, JsonSchema)]
#[serde(untagged)]
pub enum ProbeSpacing {
    /// The engine picks it from the room's free height around the camera
    /// (the default): one of 0.5, 0.75, 1.0 and 1.5 m, chosen once and kept
    /// in a reproducible run.
    Auto(AutoWord),
    /// A distance in metres, 0.25..8, used as is.
    Metres(f64),
}

/// The engine takes the spacing as `probe_spacing_m`, where 0 means auto.
impl Serialize for ProbeSpacing {
    fn serialize<S: Serializer>(&self, serializer: S) -> Result<S::Ok, S::Error> {
        match self {
            Self::Auto(_) => serializer.serialize_f64(0.0),
            Self::Metres(m) => serializer.serialize_f64(*m),
        }
    }
}

/// `quality`: a preset for the probe counts, rays, cascades and update period.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, JsonSchema)]
#[serde(rename_all = "lowercase")]
pub enum GiQuality {
    /// Use the individual fields as set (the default).
    Custom,
    /// About 2% of high's rays per frame.
    Low,
    /// About a third of high's.
    Medium,
    /// The engine's defaults.
    High,
    /// About a tenth of high's; aimed at Apple silicon laptops.
    Apple,
}

#[derive(Debug, Clone, Default, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct GiParams {
    /// Bounced diffuse light from a probe volume that follows the camera (default false).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub enabled: Option<bool>,
    /// Quality preset: custom (default: the fields below as set), low, medium,
    /// high (the engine's defaults) or apple. Any preset but custom overrides
    /// `probes_xz`, `probes_y`, `rays_per_probe`, `cascades` and
    /// `update_period`; `render_gi_presets` lists what each fixes and costs.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub quality: Option<GiQuality>,
    /// Distance between probes: "auto" (the default: the engine picks it from
    /// the room's free height, 0.75 m in a 4 m room, 1.5 m in the open;
    /// `render_gi_status` shows the pick) or metres, 0.25..8 (smaller =
    /// finer light, smaller volume; keep at least four probe rows between
    /// floor and ceiling). `probe_spacing_m` is accepted as a name for it.
    #[serde(
        default,
        skip_serializing_if = "Option::is_none",
        rename(serialize = "probe_spacing_m", deserialize = "probe_spacing"),
        alias = "probe_spacing_m"
    )]
    pub probe_spacing: Option<ProbeSpacing>,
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

    #[test]
    fn quality_is_a_preset_name_and_refuses_anything_else() {
        let p: GiParams = serde_json::from_str(r#"{"quality": "apple"}"#).expect("apple");
        assert_eq!(p.quality, Some(GiQuality::Apple));
        assert_eq!(
            serde_json::to_value(&p).expect("serialises"),
            serde_json::json!({"quality": "apple"})
        );
        assert!(serde_json::from_str::<GiParams>(r#"{"quality": "ultra"}"#).is_err());
        assert!(serde_json::from_str::<GiParams>(r#"{"quality": 2}"#).is_err());
    }

    #[test]
    fn probe_spacing_is_auto_or_metres_and_reaches_the_engine_as_probe_spacing_m() {
        let auto: GiParams = serde_json::from_str(r#"{"probe_spacing": "auto"}"#).expect("auto");
        assert_eq!(auto.probe_spacing, Some(ProbeSpacing::Auto(AutoWord::Auto)));
        assert_eq!(
            serde_json::to_value(&auto).expect("serialises"),
            serde_json::json!({"probe_spacing_m": 0.0})
        );
        let metres: GiParams = serde_json::from_str(r#"{"probe_spacing": 0.75}"#).expect("metres");
        assert_eq!(metres.probe_spacing, Some(ProbeSpacing::Metres(0.75)));
        assert_eq!(
            serde_json::to_value(&metres).expect("serialises"),
            serde_json::json!({"probe_spacing_m": 0.75})
        );
        // The engine's own name still works, and a wrong word does not.
        let alias: GiParams = serde_json::from_str(r#"{"probe_spacing_m": 1.0}"#).expect("alias");
        assert_eq!(alias.probe_spacing, Some(ProbeSpacing::Metres(1.0)));
        assert!(serde_json::from_str::<GiParams>(r#"{"probe_spacing": "fine"}"#).is_err());
    }
}
