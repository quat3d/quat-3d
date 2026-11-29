// atmosphere.slang — physically-based sky model (Phase 11, Slice 11.1).
//
// Hillaire 2020, "A Scalable and Production Ready Sky and Atmosphere Rendering
// Technique": Earth's atmosphere as Rayleigh + Mie + ozone media, factored into
// three LUTs — transmittance (static), multiple scattering (static), and a
// per-frame sky-view LUT the background samples. Units are kilometres.

// Planet geometry.
public static const float ATMOS_GROUND_RADIUS = 6360.0; // km
public static const float ATMOS_TOP_RADIUS    = 6460.0; // km
// The camera sits this far above the ground for sky evaluation (the engine's
// world units are metres and scenes are small, so a fixed viewpoint suffices
// until planetary-scale traversal exists).
public static const float ATMOS_VIEW_HEIGHT = 6360.2; // km (200 m up)

// Rayleigh: scattering only, exponential falloff (8 km scale height).
static const float3 RAYLEIGH_SCATTER = float3(0.005802, 0.013558, 0.033100); // /km
// Mie: scattering + absorption, 1.2 km scale height, Cornette-Shanks g.
static const float  MIE_SCATTER    = 0.003996;
static const float  MIE_ABSORB     = 0.004440;
public static const float MIE_PHASE_G = 0.8;
// Ozone: absorption only, tent profile centred at 25 km (15 km half-width).
static const float3 OZONE_ABSORB = float3(0.000650, 0.001881, 0.000085);

public static const float ATMOS_PI = 3.14159265358979;

// Medium properties at altitude h (km above ground).
public struct MediumSample {
    public float3 rayleigh_scatter;
    public float  mie_scatter;
    public float3 extinction;
}

public MediumSample sample_medium(float h) {
    float rayleigh_density = exp(-h / 8.0);
    float mie_density = exp(-h / 1.2);
    float ozone_density = max(0.0, 1.0 - abs(h - 25.0) / 15.0);

    MediumSample m;
    m.rayleigh_scatter = RAYLEIGH_SCATTER * rayleigh_density;
    m.mie_scatter = MIE_SCATTER * mie_density;
    m.extinction = m.rayleigh_scatter + (MIE_SCATTER + MIE_ABSORB) * mie_density +
                   OZONE_ABSORB * ozone_density;
    return m;
}

public float rayleigh_phase(float cos_theta) {
    return 3.0 / (16.0 * ATMOS_PI) * (1.0 + cos_theta * cos_theta);
}

// Cornette-Shanks approximation for the Mie phase function.
public float mie_phase(float cos_theta) {
    float g = MIE_PHASE_G;
    float g2 = g * g;
    float num = 3.0 * (1.0 - g2) * (1.0 + cos_theta * cos_theta);
    float den = 8.0 * ATMOS_PI * (2.0 + g2) * pow(1.0 + g2 - 2.0 * g * cos_theta, 1.5);
    return num / den;
}

// Distance from a point at radius r (zenith cosine mu) to the atmosphere top.
// Assumes the ray hits the top shell (mu paths that hit the ground are the
// caller's concern).
public float distance_to_top(float r, float mu) {
    float disc = r * r * (mu * mu - 1.0) + ATMOS_TOP_RADIUS * ATMOS_TOP_RADIUS;
    return max(0.0, -r * mu + sqrt(max(disc, 0.0)));
}

public float distance_to_ground(float r, float mu) {
    float disc = r * r * (mu * mu - 1.0) + ATMOS_GROUND_RADIUS * ATMOS_GROUND_RADIUS;
    if (disc < 0.0) return -1.0;
    float d = -r * mu - sqrt(disc);
    return d >= 0.0 ? d : -1.0;
}

public bool intersects_ground(float r, float mu) {
    return mu < 0.0 && r * r * (mu * mu - 1.0) +
                           ATMOS_GROUND_RADIUS * ATMOS_GROUND_RADIUS >= 0.0;
}

// ---------------------------------------------------------------------------
// Transmittance LUT mapping (Bruneton's distance parameterisation): texel uv
// <-> (r, mu) so precision concentrates near the horizon.
// ---------------------------------------------------------------------------
public float2 transmittance_uv_from(float r, float mu) {
    float H = sqrt(ATMOS_TOP_RADIUS * ATMOS_TOP_RADIUS -
                   ATMOS_GROUND_RADIUS * ATMOS_GROUND_RADIUS);
    float rho = sqrt(max(r * r - ATMOS_GROUND_RADIUS * ATMOS_GROUND_RADIUS, 0.0));
    float d = distance_to_top(r, mu);
    float d_min = ATMOS_TOP_RADIUS - r;
    float d_max = rho + H;
    float x_mu = (d - d_min) / max(d_max - d_min, 1e-6);
    float x_r = rho / H;
    return float2(x_mu, x_r);
}

public void transmittance_params_from_uv(float2 uv, out float r, out float mu) {
    float H = sqrt(ATMOS_TOP_RADIUS * ATMOS_TOP_RADIUS -
                   ATMOS_GROUND_RADIUS * ATMOS_GROUND_RADIUS);
    float rho = H * uv.y;
    r = sqrt(rho * rho + ATMOS_GROUND_RADIUS * ATMOS_GROUND_RADIUS);
    float d_min = ATMOS_TOP_RADIUS - r;
    float d_max = rho + H;
    float d = d_min + uv.x * (d_max - d_min);
    mu = d == 0.0 ? 1.0 : (H * H - rho * rho - d * d) / (2.0 * r * d);
    mu = clamp(mu, -1.0, 1.0);
}

public float3 sample_transmittance(Texture2D lut, SamplerState samp, float r, float mu) {
    return lut.SampleLevel(samp, transmittance_uv_from(r, mu), 0.0).rgb;
}

// Transmittance toward a light from radius r, 0 when the planet blocks it
// (the LUT is only defined for rays that reach the top of the atmosphere).
public float3 sun_transmittance_above_ground(Texture2D lut, SamplerState samp, float r,
                                             float mu) {
    return intersects_ground(r, mu) ? float3(0.0, 0.0, 0.0) : sample_transmittance(lut, samp, r, mu);
}

// ---------------------------------------------------------------------------
// Multiple-scattering LUT mapping: x = sun zenith cosine, y = altitude.
// ---------------------------------------------------------------------------
public float3 sample_multiscatter(Texture2D lut, SamplerState samp, float r, float mu_sun) {
    float2 uv = float2(mu_sun * 0.5 + 0.5,
                       (r - ATMOS_GROUND_RADIUS) /
                           (ATMOS_TOP_RADIUS - ATMOS_GROUND_RADIUS));
    return lut.SampleLevel(samp, uv, 0.0).rgb;
}

// ---------------------------------------------------------------------------
// Sky-view LUT mapping (Hillaire): lat-long around the camera with a
// square-root latitude warp that concentrates texels at the horizon. The
// x axis is the azimuth relative to the sun.
// ---------------------------------------------------------------------------
// Zenith angle of the horizon seen from the view height: 90 deg plus the dip
// acos(R_ground / R_view) (0.45 deg at 200 m), Hillaire's
// ZenithHorizonAngle = pi - Beta. The upper half of the LUT (v < 0.5) spans
// the sky down to it, the lower half the ground from it to the nadir (R22.2.1:
// the LUT used pi / 2 + Beta, ~179.5 deg, so only ~16 of its rows held sky and
// every ground ray read the nadir row: a flat ground without aerial
// perspective, issue #13).
public float skyview_zenith_horizon() {
    return ATMOS_PI * 0.5 + acos(clamp(ATMOS_GROUND_RADIUS / ATMOS_VIEW_HEIGHT, -1.0, 1.0));
}

public float2 skyview_uv_from(float view_zenith_cos, float light_azimuth_cos,
                              bool below_horizon) {
    float view_zenith = acos(clamp(view_zenith_cos, -1.0, 1.0));
    float zenith_horizon = skyview_zenith_horizon();
    float v;
    if (!below_horizon) {
        float coord = 1.0 - sqrt(saturate(1.0 - view_zenith / zenith_horizon));
        v = coord * 0.5;
    } else {
        float coord = (view_zenith - zenith_horizon) / (ATMOS_PI - zenith_horizon);
        v = 0.5 + 0.5 * sqrt(saturate(coord));
    }
    float u = acos(clamp(light_azimuth_cos, -1.0, 1.0)) / ATMOS_PI;
    return float2(u, v);
}

public void skyview_params_from_uv(float2 uv, out float view_zenith, out float light_azimuth) {
    float zenith_horizon = skyview_zenith_horizon();
    if (uv.y < 0.5) {
        float coord = 1.0 - uv.y * 2.0;
        view_zenith = (1.0 - coord * coord) * zenith_horizon;
    } else {
        float coord = uv.y * 2.0 - 1.0;
        view_zenith = zenith_horizon + coord * coord * (ATMOS_PI - zenith_horizon);
    }
    light_azimuth = uv.x * ATMOS_PI;
}

// The sky-view LUT stores luminance x a per-update scale (so twilight and
// night skies keep RGBA16F precision; R22.2.1) and log2(1 / scale) in alpha,
// constant over the image, so bilinear filtering decodes exactly.
public float3 decode_skyview(float4 texel) {
    return texel.rgb * exp2(texel.a);
}

// Samples the sky-view LUT for a world-space view direction (y up) and sun
// direction (pointing FROM the scene TOWARD the sun). Returns the sky
// luminance per unit extra-atmospheric sun irradiance (decoded).
public float3 sample_skyview(Texture2D lut, SamplerState samp, float3 view_dir,
                             float3 sun_dir) {
    float view_zenith_cos = view_dir.y;
    float horizon_cos = -sqrt(max(1.0 - (ATMOS_GROUND_RADIUS * ATMOS_GROUND_RADIUS) /
                                            (ATMOS_VIEW_HEIGHT * ATMOS_VIEW_HEIGHT),
                                  0.0));
    bool below = view_zenith_cos < horizon_cos;

    // Azimuth of the view relative to the sun, in the horizontal plane.
    float3 view_h = normalize(float3(view_dir.x, 0.0, view_dir.z) +
                              float3(1e-5, 0.0, 0.0));
    float3 sun_h = normalize(float3(sun_dir.x, 0.0, sun_dir.z) + float3(1e-5, 0.0, 0.0));
    float azimuth_cos = dot(view_h, sun_h);

    float2 uv = skyview_uv_from(view_zenith_cos, azimuth_cos, below);
    return decode_skyview(lut.SampleLevel(samp, uv, 0.0));
}

// ---------------------------------------------------------------------------
// In-scattering along a ray (Hillaire 2020, sec. 5): single scattering with
// the real phase functions through the transmittance LUT plus the
// multiple-scattering LUT's isotropic term, integrated analytically per step.
// From radius r along zenith cosine mu for `length` km; the sun's zenith
// cosine is taken as constant along the ray (rays from the ground are short
// next to the planet radius; Hillaire's ground-level sky-view does the same).
// Returns luminance per unit sun irradiance; `throughput` is the ray's
// transmittance.
// ---------------------------------------------------------------------------
public float3 integrate_inscattering(Texture2D transmittance_lut, Texture2D multiscatter_lut,
                                     SamplerState samp, float r, float mu, float mu_sun,
                                     float cos_theta, float length, int steps,
                                     out float3 throughput) {
    float dt = length / float(steps);
    float phase_r = rayleigh_phase(cos_theta);
    float phase_m = mie_phase(cos_theta);
    float3 luminance = float3(0.0, 0.0, 0.0);
    throughput = float3(1.0, 1.0, 1.0);
    for (int i = 0; i < steps; ++i) {
        float t = (float(i) + 0.5) * dt;
        float rt = sqrt(r * r + t * t + 2.0 * r * t * mu);
        rt = clamp(rt, ATMOS_GROUND_RADIUS + 1e-4, ATMOS_TOP_RADIUS);
        MediumSample m = sample_medium(rt - ATMOS_GROUND_RADIUS);
        float3 step_trans = exp(-m.extinction * dt);
        float3 sun_trans = intersects_ground(rt, mu_sun)
                               ? float3(0.0, 0.0, 0.0)
                               : sample_transmittance(transmittance_lut, samp, rt, mu_sun);
        float3 multi = sample_multiscatter(multiscatter_lut, samp, rt, mu_sun);
        float3 scatter_phased = m.rayleigh_scatter * phase_r + m.mie_scatter.xxx * phase_m;
        float3 scatter_total = m.rayleigh_scatter + m.mie_scatter.xxx;
        float3 s = scatter_phased * sun_trans + scatter_total * multi;
        luminance += throughput * (s - s * step_trans) / max(m.extinction, 1e-6);
        throughput *= step_trans;
    }
    return luminance;
}

// ---------------------------------------------------------------------------
// Ground (R22.2.1, issues #13 / #98). The planet surface below the horizon
// is Lambertian with ATMOS_GROUND_ALBEDO (also the multiple-scattering LUT's
// ground bounce), lit by
//   - each light's transmitted direct beam, E · T(mu) · max(mu, 0),
//   - the skylight that light scatters down, E · E_sky(mu) (the sky
//     irradiance LUT: the cosine-weighted hemisphere of in-scattered
//     luminance per unit irradiance, Bruneton & Neyret 2008's irradiance
//     texture),
//   - the natural night-sky floor (stars, airglow, zodiacal light: ~10⁻³ lux
//     on a clear moonless night, Jensen et al. 2001),
// and seen through the camera-to-ground transmittance and in-scattering of
// the sky-view LUT (aerial perspective), so it fades into the horizon.
// Irradiances are relative to the extra-atmospheric sun (the LUT's unit).
// ---------------------------------------------------------------------------
// Grey-green terrestrial albedo (vegetation and soil average ~0.2-0.3).
public static const float3 ATMOS_GROUND_ALBEDO = float3(0.24, 0.25, 0.21);

// Sky irradiance LUT: SKY_IRRADIANCE_TEXELS texels over the light's zenith
// cosine in [SKY_IRRADIANCE_MU_MIN, 1] (RGBA32F, read with Load and
// interpolated geometrically: the irradiance spans decades across twilight).
public static const uint  SKY_IRRADIANCE_TEXELS = 128;
public static const float SKY_IRRADIANCE_MU_MIN = -0.5;

public float sky_irradiance_mu_from_texel(uint x) {
    return SKY_IRRADIANCE_MU_MIN +
           (1.0 - SKY_IRRADIANCE_MU_MIN) * float(x) / float(SKY_IRRADIANCE_TEXELS - 1);
}

public float3 sample_sky_irradiance(Texture2D lut, float mu_light) {
    float x = saturate((mu_light - SKY_IRRADIANCE_MU_MIN) / (1.0 - SKY_IRRADIANCE_MU_MIN)) *
              float(SKY_IRRADIANCE_TEXELS - 1);
    uint i0 = min(uint(x), SKY_IRRADIANCE_TEXELS - 2);
    float f = x - float(i0);
    float3 a = max(lut.Load(int3(int(i0), 0, 0)).rgb, 1e-30);
    float3 b = max(lut.Load(int3(int(i0) + 1, 0, 0)).rgb, 1e-30);
    return exp2(lerp(log2(a), log2(b), f));
}

// Irradiance on horizontal ground from one light of extra-atmospheric
// irradiance `e` (relative) at zenith cosine `mu_light`.
public float3 ground_irradiance_from(Texture2D transmittance_lut, Texture2D sky_irradiance_lut,
                                     SamplerState samp, float mu_light, float e) {
    if (e <= 0.0) return float3(0.0, 0.0, 0.0);
    float r = ATMOS_GROUND_RADIUS + 1e-3;
    float3 direct = mu_light > 0.0
                        ? sample_transmittance(transmittance_lut, samp, r, mu_light) * mu_light
                        : float3(0.0, 0.0, 0.0);
    return e * (direct + sample_sky_irradiance(sky_irradiance_lut, mu_light));
}

// ---------------------------------------------------------------------------
// Per-pixel jitter shared by the sky's marches (R13.4 clouds: lib/clouds.slang).
// ---------------------------------------------------------------------------
// Jimenez interleaved gradient noise.
public float interleaved_gradient_noise(float2 px) {
    return frac(52.9829189 * frac(0.06711056 * px.x + 0.00583715 * px.y));
}
