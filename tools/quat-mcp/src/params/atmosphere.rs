//! The `atmosphere` render-settings group (ROADMAP R27.4): the air's medium
//! behind the sky's colour and the aerial perspective, shared by
//! `render_settings_set` and `environment_set`. Ranges here are summaries;
//! the engine range-checks every value.

use schemars::JsonSchema;
use serde::{Deserialize, Serialize};

#[derive(Debug, Clone, Default, PartialEq, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct AtmosphereParams {
    /// Distant surfaces recede into the atmosphere's haze (default true).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub aerial_perspective: Option<bool>,
    /// Molecular (Rayleigh) scattering relative to Earth, 0..10 (default 1): the blue of the sky and of far hills.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub rayleigh_density: Option<f64>,
    /// Height over which the air thins by e, km, 1..20 (default 8).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub rayleigh_scale_height_km: Option<f64>,
    /// Aerosol (Mie) scattering and absorption relative to Earth, 0..40 (default 1): turbidity, whiter haze.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub mie_density: Option<f64>,
    /// Height over which the aerosols thin by e, km, 0.2..10 (default 1.2).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub mie_scale_height_km: Option<f64>,
    /// Forward scattering of the aerosols, 0..0.95 (default 0.8): the glow around the sun.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub mie_anisotropy: Option<f64>,
    /// Ozone absorption relative to Earth, 0..5 (default 1).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub ozone_density: Option<f64>,
    /// Planet surface albedo, red, 0..1 (default 0.24): the land past the terrain and the sky's ground bounce.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub ground_albedo_r: Option<f64>,
    /// Planet surface albedo, green, 0..1 (default 0.25).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub ground_albedo_g: Option<f64>,
    /// Planet surface albedo, blue, 0..1 (default 0.21).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub ground_albedo_b: Option<f64>,
    /// Altitude of world height 0 above the planet's surface, metres, 0..20000 (default 200).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub world_origin_altitude_m: Option<f64>,
}

#[cfg(test)]
mod tests {
    use super::*;
    use serde_json::json;

    #[test]
    fn atmosphere_round_trips_and_rejects_unknown_fields() {
        let request = json!({"mie_density": 3.0, "rayleigh_scale_height_km": 9.5, "aerial_perspective": true});
        let p: AtmosphereParams = serde_json::from_value(request.clone()).unwrap();
        assert_eq!(p.mie_density, Some(3.0));
        assert_eq!(serde_json::to_value(&p).unwrap(), request);
        let err = serde_json::from_value::<AtmosphereParams>(json!({"turbidity": 2})).unwrap_err();
        assert!(err.to_string().contains("turbidity"));
    }
}
