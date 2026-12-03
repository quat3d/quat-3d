//! Inputs of the ocean tools (`ocean_get`, `ocean_set`, `ocean_height`,
//! `ocean_velocity` (the same points as `ocean_height`), `ocean_buoyancy`;
//! docs/remote-control.md "Ocean"). The engine range-checks every value and
//! names the field in its errors.

use schemars::JsonSchema;
use serde::{Deserialize, Serialize};

#[derive(Debug, Clone, Default, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct OceanGetParams {}

#[derive(Debug, Clone, Default, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct OceanSetParams {
    /// Draw and simulate the ocean.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub enabled: Option<bool>,
    /// World height of the calm sea surface, metres (moves the ocean entity).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub sea_level: Option<f64>,
    /// Take wind speed and heading from the scene's weather.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub wind_from_weather: Option<bool>,
    /// Mean wind 10 m above the sea, m/s, 0..40 (used without weather wind).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub wind_speed: Option<f64>,
    /// Heading the wind blows toward, degrees from +X toward +Z, -360..360.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub wind_dir_deg: Option<f64>,
    /// Open water the wind has blown over, km, 0.1..2000 (longer = bigger waves).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub fetch_km: Option<f64>,
    /// Water depth in metres, 0.5..10000 (shallow water damps long waves).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub depth_m: Option<f64>,
    /// JONSWAP peak enhancement gamma, 1..7 (3.3 typical).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub peak_enhancement: Option<f64>,
    /// 0 a wind sea .. 1 long-crested swell.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub swell: Option<f64>,
    /// Multiplier on the wave height, 0..4.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub amplitude: Option<f64>,
    /// Horizontal displacement, 0..2: sharper crests and more whitecaps.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub choppiness: Option<f64>,
    /// Random seed of the wave phases.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub seed: Option<u32>,
    /// FFT size per cascade: 64, 128 or 256.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub resolution: Option<u32>,
    /// Patch sizes of the three cascades in metres, decreasing, e.g. [500, 85, 15].
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub cascade_m: Option<[f64; 3]>,
    /// Light absorbed per metre of water, [r, g, b], 0..10 (red first: blue-green water).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub absorption: Option<[f64; 3]>,
    /// Light scattered per metre inside the water, [r, g, b], 0..10 (silt, plankton).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub scattering: Option<[f64; 3]>,
    /// Light through thin wave crests, 0..4.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub subsurface: Option<f64>,
    /// Whitecap coverage multiplier, 0..4 (0 = none).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub foam: Option<f64>,
    /// Seconds a whitecap takes to fade to 1/e, 0.05..30.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub foam_decay_s: Option<f64>,
    /// Foam floating hulls churn up (wakes, slams), 0..4 (0 = none).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub wake_foam: Option<f64>,
    /// Slope roughness below the finest cascade, 0..0.5.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub roughness: Option<f64>,
    /// Water density for buoyancy, kg/m3, 1..5000 (1025 sea, 1000 fresh).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub density_kg_m3: Option<f64>,
    /// Wave cascades buoyancy samples, 1..3 (the shortest waves are left out by default).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub physics_cascades: Option<u32>,
}

#[derive(Debug, Clone, Default, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct OceanHeightParams {
    /// World x of one sample (with z), within +-1e6 m.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub x: Option<f64>,
    /// World z of one sample (with x), within +-1e6 m.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub z: Option<f64>,
    /// Several samples as [x, z] pairs within +-1e6 m, at most 1024 (instead of x and z).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub points: Option<Vec<[f64; 2]>>,
}
