// clouds.slang — the volumetric cloud model (ROADMAP R13.4).
//
// Shape: Schneider's Nubis — "The Real-time Volumetric Cloudscapes of
// Horizon: Zero Dawn" (SIGGRAPH 2015 Advances), GPU Pro 7 "Real-Time
// Volumetric Cloudscapes" (2016) and "Nubis: Authoring Real-Time Volumetric
// Cloudscapes with the Decima Engine" (SIGGRAPH 2017 Advances). A
// weather-driven coverage / type / precipitation field over the world,
// type-dependent height profiles (stratus, stratocumulus, cumulus), a
// Perlin-Worley base shape eroded by curl-distorted Worley detail (wispy
// at the base, billowy at the top). The coverage and type come from the
// frame's weather (R13.1): the baked weather noise only varies them around
// the weather's values, so no re-bake is ever needed.
//
// Light: Hillaire, "Physically Based Sky, Atmosphere and Cloud Rendering in
// Frostbite" (SIGGRAPH 2016 course): energy-conserving integration of the
// scattered light over each step (from Hillaire, "Physically Based and
// Unified Volumetric Rendering in Frostbite", SIGGRAPH 2015 Advances), a
// dual-lobe Henyey-Greenstein phase function for single scattering, and
// multiple scattering by the two-stream approximation (Stephens,
// "Radiative Transfer Revisited: Two-Stream Models", AT622 notes sec. 15;
// cloud_light_scattering, #341). Wrenninge, Kulla & Lundqvist's octaves
// ("Oz: The Great and Volumetric", SIGGRAPH 2013 talk) only soften the
// cloud shadow map (cloud_octave_transmittance). Every light — the sun, and
// the moon from R22.1's SkyState — reaches the cloud through the atmosphere's
// transmittance LUT (Hillaire 2020), with its own extra-atmospheric
// irradiance.
//
// Units: kilometres and 1/km. Positions are camera-relative (x, z) with the
// altitude above the ground; the camera stands at ATMOS_VIEW_HEIGHT on the
// planet (lib/atmosphere.slang). Luminance is per unit extra-atmospheric
// solar irradiance, the sky-view LUT's unit. The CPU mirror of the light
// integration is engine::renderer::cloud_reference (cloud_reference.hpp).

import atmosphere;
import cloud_noise;

// The cloud layer of one frame (std140, 176 bytes; engine::renderer::CloudLayerGpu).
public struct CloudLayer {
    public float4 shell;       // x base altitude km, y thickness km, z coverage 0..1, w type 0..1
    public float4 medium;      // x extinction /km at density 1, y albedo, z detail erosion, w precipitation
    public float4 scale;       // x 1/base tile km, y 1/detail tile km, z 1/weather tile km, w curl km
    public float4 offset;      // xy base field offset km (world anchor + drift), zw detail offset km
    public float4 cirrus;      // x coverage, y altitude km, z optical depth at full cover, w 1/tile km
    public float4 cirrus_offset; // xy cirrus offset km, z detail drift km, w unused
    public float4 octaves;     // multiple scattering: x a, y b, z c, w octave count
    public float4 phase;       // x forward g, y backward g, z backward weight, w ambient scale
    public float4 sun;         // xyz unit toward the sun, w extra-atmospheric irradiance (rel.)
    public float4 moon;        // xyz unit toward the moon, w extra-atmospheric irradiance (rel.)
    public float4 ground;      // rgb diffuse albedo of the ground below (bounce light), w unused
}

public static const int CLOUD_MAX_OCTAVES = 4;

// Henyey-Greenstein phase function (normalised over the sphere).
public float hg_phase(float cos_theta, float g) {
    float g2 = g * g;
    return (1.0 - g2) / (4.0 * ATMOS_PI * pow(max(1.0 + g2 - 2.0 * g * cos_theta, 1e-6), 1.5));
}

// The dual-lobe phase of octave `i` (anisotropy scaled by c^i).
public float cloud_phase(CloudLayer L, float cos_theta, float c_pow) {
    return lerp(hg_phase(cos_theta, L.phase.x * c_pow), hg_phase(cos_theta, L.phase.y * c_pow),
                L.phase.z);
}

// Type-dependent vertical profile (Schneider, "Real-Time Volumetric
// Cloudscapes", GPU Pro 7, 2016, and "Nubis: Authoring Real-Time Volumetric
// Cloudscapes with the Decima Engine", SIGGRAPH 2017 Advances): the fraction
// of the local coverage left at height fraction `h`. Each cloud type is a
// gradient that rises over the bottom of its layer and fades over its top
// (GPU Pro 7's stratus / stratocumulus / cumulus gradients), and the type
// field interpolates them: 0 stratus (a sheet in the bottom ~20 % of the
// shell), 0.5 stratocumulus (to ~55 %), 1 cumulus (to ~95 %).
// Precipitation (0..1) deepens every type toward the full shell: heavy rain
// falls from nimbostratus (type ~0) and cumulonimbus (type ~1), which reach
// the top (Nubis 2017's precipitation-driven anvil, without the anvil). Such
// a deck is optically ~200 thick; the two-stream multiple scattering
// (cloud_light_scattering) still lights its base dark grey (#246, #341).
// The profile scales the coverage threshold, not the shape: a cell exists
// where the base noise beats 1 - coverage x profile. The base ramp is short
// (flat bases, rounded only at their edges where the ramp leaves only the
// strongest cores) and the long linear top fade lets only the strongest
// noise cores tower: the billowing, cauliflower tops of Nubis's cumulus,
// instead of the flat-bottomed lens a profile widest at the base carved
// (#157). CPU twin: cloud_reference::height_profile.
// Smallest coverage the density is renormalised by (cloud_density).
public static const float CLOUD_MIN_RENORM = 0.2;
// How fast the renormalised density rises from the cloud's edge: it reaches
// the core's value two thirds of the way across the coverage band that
// survives the carve. Spread over the whole band (a gain of 1), the density
// ramped up across most of each cloud, and fair-weather cumulus had fringes
// hundreds of metres wide and no optically thick core: soft, flat clouds
// (the --min-cloud-form check). A gain of 2 made them thick enough that the
// night sky alone no longer lit them (GpuCloudNight). The carve's
// threshold is unchanged, so the covered sky is too. CPU twin:
// cloud_reference k_cloud_edge_gain.
public static const float CLOUD_EDGE_GAIN = 1.5;
// How deep (in the shape's 0..1 units) full detail erosion cuts, and how
// far (in units of that depth) the coverage carve is lifted to make up for
// it. The erosion noise's mean is ~0.5 (cloud_noise_test), but lifting by
// all of it covered 1.27x (cumulus) to 1.47x (fair weather) master's sky at
// the same coverage (#316's review): the new type gradients change how
// coverage maps to covered sky. With 0.35 the covered fraction is master's
// +10 % (coverage 0.45, cumulus) / -7 % (0.12, fair weather) in the
// volumetrics harness, so scenes authored for master's coverage keep their
// sky.
public static const float CLOUD_EROSION_DEPTH = 0.6;
public static const float CLOUD_EROSION_LIFT = 0.35;

// x base fully covered, y top fade start, z top fade end (height fractions).
public float3 cloud_type_gradient(float type) {
    const float3 stratus = float3(0.06, 0.08, 0.20);
    const float3 stratocumulus = float3(0.10, 0.25, 0.55);
    const float3 cumulus = float3(0.10, 0.40, 0.95);
    float t = saturate(type);
    return t < 0.5 ? lerp(stratus, stratocumulus, t * 2.0)
                   : lerp(stratocumulus, cumulus, t * 2.0 - 1.0);
}

public float cloud_height_profile(float h, float type, float precip) {
    float3 g = cloud_type_gradient(type);
    // Rain deepens the layer: the top fade moves toward the shell's top.
    float rain = saturate(precip);
    g.yz = lerp(g.yz, float2(0.85, 1.0), rain);
    float base = smoothstep(0.0, g.x, h);
    float top = 1.0 - saturate((h - g.y) / max(g.z - g.y, 1e-3));
    return base * top;
}

// Local weather at world-anchored xz (km): x coverage, y type, z
// precipitation. Two lookups of the weather noise at unrelated scales and
// orientations hide its tiling.
public float3 cloud_weather(CloudLayer L, Texture2D weather, SamplerState samp, float2 xz) {
    float2 p = xz + L.offset.xy;
    float4 w0 = weather.SampleLevel(samp, p * L.scale.z, 0.0);
    float2 q = float2(0.8 * p.x - 0.6 * p.y, 0.6 * p.x + 0.8 * p.y) * (L.scale.z * 2.71);
    float4 w1 = weather.SampleLevel(samp, q + 0.37, 0.0);
    // The field is ~0.5 on average; spread the coverage around the weather's
    // value, less so near clear and overcast skies.
    float field = w0.r * 0.7 + w1.r * 0.3 - 0.5;
    float global = L.shell.z;
    float spread = 2.2 * min(global, 1.0 - global) + 0.15;
    float coverage = saturate(global + field * spread);
    float type = saturate(L.shell.w + (w0.g - 0.5) * 0.5);
    float precip = saturate(L.medium.w * (0.4 + 1.2 * w1.b));
    return float3(coverage, type, precip);
}

// Cloud density (0..~1, scaled by the medium's extinction later) at
// camera-relative position `p` (xz km, y = altitude above ground km).
// `cheap` skips the detail erosion (empty-space stepping and light marches
// far from the sample). `detail_lod` is the detail volume's mip level for
// the sample's footprint (cloud_detail_lod).
// Also returns, in `cheap_density`, the un-eroded density at p (what
// `cheap` returns), so a caller needing both evaluates the field once.
public float cloud_density_and_cheap(CloudLayer L, Texture3D base, Texture3D detail,
                                     Texture2D curl, Texture2D weather, SamplerState samp,
                                     float3 p, bool cheap, float detail_lod,
                                     out float cheap_density) {
    cheap_density = 0.0;
    float h = (p.y - L.shell.x) / L.shell.y;
    if (h <= 0.0 || h >= 1.0) return 0.0;
    float3 w = cloud_weather(L, weather, samp, p.xz);
    if (w.x <= 0.001) return 0.0;
    float profile = cloud_height_profile(h, w.y, w.z);
    if (profile <= 0.0) return 0.0;

    float3 anchored = float3(p.x + L.offset.x, p.y, p.z + L.offset.y);
    float4 b = base.SampleLevel(samp, anchored * L.scale.x, 0.0);
    float low_fbm = b.g * 0.625 + b.b * 0.25 + b.a * 0.125;
    float shape = saturate(remap(saturate(remap(b.r, low_fbm - 1.0, 1.0, 0.0, 1.0)),
                                 CLOUD_SHAPE_LO, CLOUD_SHAPE_HI, 0.0, 1.0));
    // Coverage, narrowed with height by the profile, carves the shape
    // (Schneider 2015 / Nubis 2017). What survives is renormalised to 0..1,
    // so the cores of small and large clouds alike are optically thick:
    // dark flat bases, bright billowing tops. The renormalisation's gain is
    // capped (1 / CLOUD_MIN_RENORM): where the profile fades to nothing it
    // would otherwise amplify the noise's filtering error without bound, so
    // tops fade softly instead.
    // Detail erosion (below) cuts into the shape by `depth` x the detail
    // noise; the carve is lifted by CLOUD_EROSION_LIFT x `depth` so the
    // eroded field still covers master's fraction of the sky at the same
    // coverage, and the cheap (un-eroded) density stays an upper bound of
    // the full one, as the empty-space stepping needs.
    float cov = w.x * profile;
    float depth = L.medium.z * CLOUD_EROSION_DEPTH;
    float threshold = 1.0 - cov - depth * CLOUD_EROSION_LIFT;
    float renorm = CLOUD_EDGE_GAIN / max(cov, CLOUD_MIN_RENORM);
    float d = saturate((shape - threshold) * renorm);
    cheap_density = d * (1.0 + 2.0 * w.z);
    if (d <= 0.0 || cheap) return cheap_density;

    // Curl-distorted detail, stronger toward the base (wisps).
    float2 c = curl.SampleLevel(samp, anchored.xz * L.scale.x * 4.0, 0.0).rg * 2.0 - 1.0;
    float3 q = float3(anchored.x + L.offset.z, p.y, anchored.z + L.offset.w);
    q.xz += c * L.scale.w * (1.0 - h);
    float4 dn = detail.SampleLevel(samp, q * L.scale.y, detail_lod);
    float high_fbm = dn.r * 0.625 + dn.g * 0.25 + dn.b * 0.125;
    // Wispy (Worley) toward the base, billowy (inverted Worley) above it.
    float erode = lerp(high_fbm, 1.0 - high_fbm, saturate(h * 6.0));
    // Erosion in the shape's own units, before the renormalisation: it moves
    // the cloud's surface by a distance the detail noise sets, whatever the
    // renormalisation's gain. Applied to the renormalised density instead (as
    // before), it could only nibble the steep edge ramp, and the clouds stayed
    // smooth discs (#157).
    d = saturate((shape - depth * erode - threshold) * renorm);
    // Rain clouds are optically thicker (larger droplets, more water).
    return d * (1.0 + 2.0 * w.z);
}

// cloud_density without the un-eroded density.
public float cloud_density(CloudLayer L, Texture3D base, Texture3D detail, Texture2D curl,
                           Texture2D weather, SamplerState samp, float3 p, bool cheap,
                           float detail_lod) {
    float unused;
    return cloud_density_and_cheap(L, base, detail, curl, weather, samp, p, cheap, detail_lod,
                                   unused);
}

// The detail volume's mip level for a sample whose footprint (the width of
// the cone or step it stands for) is `footprint_km`: level 0 while a texel
// (detail tile / CLOUD_DETAIL_SIZE) covers it, one level per doubling
// beyond, up to the 1-texel mean. The filtered erosion replaces the aliased
// point sample a distant footprint would otherwise take, and the mean it
// tends to is the expected erosion of the features it covers. CPU twin:
// cloud_reference::detail_lod.
public float cloud_detail_lod(CloudLayer L, float footprint_km) {
    float texel_km = 1.0 / (L.scale.y * CLOUD_DETAIL_SIZE);
    return clamp(log2(max(footprint_km, 1e-6) / texel_km), 0.0, CLOUD_DETAIL_MIPS - 1.0);
}

// Extra-atmospheric irradiance of a light reaching altitude `alt_km` through
// the atmosphere (the transmittance LUT; 0 when the planet blocks it).
public float3 cloud_light_irradiance(Texture2D transmittance_lut, SamplerState lut_samp,
                                     float4 light, float alt_km) {
    if (light.w <= 0.0) return float3(0.0, 0.0, 0.0);
    float r = clamp(ATMOS_GROUND_RADIUS + alt_km, ATMOS_GROUND_RADIUS, ATMOS_TOP_RADIUS);
    return light.w * sun_transmittance_above_ground(transmittance_lut, lut_samp, r, light.y);
}

// Nubis's in-scatter probability (Schneider, "Nubis: Authoring Real-Time
// Volumetric Cloudscapes with the Decima Engine", SIGGRAPH 2017 Advances):
// the chance that light has scattered many times before it reaches a
// sample. Multiple scattering builds up with the cloud around a sample, so
// it is low where the low-frequency (un-eroded) density `d_lod` is thin, at
// edges and in the crevices between billows, which the 2017 talk raises to
// a power growing with height (soft, bright bases; defined, dark-creviced
// tops). The talk's second, vertical term (low near the base, where light
// has had little cloud to scatter through) is left out: the ambient's
// column transmittance (cloud_ambient) already darkens bases under their
// column physically, and both together made fair-weather bases near-black
// (#316's review). Schneider applies it to all the
// light; here it scales only the multiple-scattering term
// (cloud_light_scattering): single scattering stays the exact Beer-Lambert
// term of Hillaire 2016, and the diffuse light, which the two-stream model
// derives for light deep inside the medium, is what would overestimate the
// thin edges (the "powder" effect that Beer-Powder fakes). CPU twin:
// cloud_reference::in_scatter_probability.
public float cloud_in_scatter_probability(float h, float d_lod) {
    // The exponent is clamped to the talk's [0.5, 2] range: below h = 0.3 the
    // unclamped remap turns negative, and pow(0, negative) x 0 is NaN.
    float depth = 0.05 + pow(saturate(d_lod), lerp(0.5, 2.0, saturate((h - 0.3) / 0.55)));
    return saturate(depth);
}

// In-scattered radiance (per unit length, before the step integration) of
// one light at a sample whose optical depth toward it is `tau` and away
// from it (out of the cloud's far side) `tau_away`: single scattering of
// the direct beam, E exp(-tau) p(theta) (Hillaire 2016's exact Beer-Lambert
// term), plus the multiply scattered light of the two-stream solution
// inside a non-absorbing slab of depth tau + tau_away lit from the light's
// side (Stephens, AT622 notes sec. 15, Example 15.3, with the Eddington
// closure's gamma = CLOUD_TWO_STREAM_GAMMA):
//   F-(tau) = E (1 + gamma tau_away) / (1 + gamma (tau + tau_away))   (toward the far side)
//   F+(tau) = E gamma tau_away / (1 + gamma (tau + tau_away))          (reflected back)
// (F- less the direct beam). At the far side F- is the slab's
// transmittance T (eq. 15.20b's form); at the lit side of a thick cloud F+ is its
// reflectance R, which makes lit tops white; a thin cloud adds almost
// nothing to its single scattering. Each stream's radiance is F / pi over
// its hemisphere (the two-stream's hemispheric-isotropic field), so the
// diffuse light a sample sends toward the viewer is that of the stream
// travelling toward it: F- / pi looking toward the light, F+ / pi looking
// away, blended by (1 + cos theta) / 2 between. A thick slab's lit face then
// leaves at R / pi and its shaded face at T / pi, as the two-stream solution
// has it. Without F+, and with both streams scattered isotropically
// ((F- + F+) / 2 pi: half each face's radiance), the lit and the shaded sides
// were lit alike and fair-weather cumulus read flat (#316's review). The
// diffuse light is weighted by the in-scatter
// probability `in_scatter` (cloud_in_scatter_probability: low at thin
// edges and in crevices, where little light has scattered many times).
// This replaces Wrenninge et al.'s octaves (a = b = 1/2, 3 terms): their
// smallest depth scale (1/4) let nothing through past tau ~ 25, where a
// real cloud still transmits tens of percent (#341): black thick decks,
// dark cumulus bases, and clouds that the night sky alone left black (#343).
// `sigma_s` is the scattering coefficient. CPU twin:
// cloud_reference::light_scattering.
public float3 cloud_light_scattering(CloudLayer L, float3 irradiance, float sigma_s, float tau,
                                     float tau_away, float cos_theta, float in_scatter) {
    float direct = exp(-tau);
    float gamma = CLOUD_TWO_STREAM_GAMMA;
    float away = max(tau_away, 0.0);
    float t_slab = 1.0 / (1.0 + gamma * (max(tau, 0.0) + away)); // T(tau*), eq. 15.20b's form
    float down = max(t_slab * (1.0 + gamma * away) - direct, 0.0); // diffuse F-
    float up = t_slab * gamma * away;                                // F+
    // The stream travelling toward the viewer: down when it looks toward
    // the light (cos_theta = 1), up when it looks away from it (-1).
    float toward = 0.5 * (1.0 + cos_theta);
    return irradiance * (sigma_s * (cloud_phase(L, cos_theta, 1.0) * direct +
                                    in_scatter * (toward * down + (1.0 - toward) * up) /
                                        ATMOS_PI));
}

// Energy-conserving step integration (Hillaire 2015, eq. in sec. 5.6.3):
// in-scattered radiance S constant over a step of extinction sigma_t and
// length dt contributes S (1 - exp(-sigma_t dt)) / sigma_t, attenuated by the
// transmittance up to the step; returns that and updates `trans`.
public float3 integrate_step(float3 s, float sigma_t, float dt, inout float trans) {
    float step_trans = exp(-sigma_t * dt);
    float3 contribution = sigma_t > 1e-6 ? (s - s * step_trans) / sigma_t : s * dt;
    float3 out_l = trans * contribution;
    trans *= step_trans;
    return out_l;
}

// The light march: optical depth toward the light from `p` (km). Six samples
// at doubling distances inside the shell (Schneider 2015's cone, without the
// lateral offsets — the temporal accumulation supplies the jitter), the last
// two cheap, plus one long-range cheap sample for the shadow of distant
// towers. Each sample sits in the middle half of its step at its own
// offset: `jitter` (0..1) advanced along the golden-ratio sequence per
// sample (Roberts 2018, as the march's own jitter), so each sample moves
// through its step over the frames the temporal pass accumulates,
// independently of the others. Each sample's footprint is its step or the
// view sample's `footprint_km`, whichever is wider. A sample stands for up
// to 0.8 km of path. With one shared offset fixed per texel, one that
// landed in a dense lump did so in every frame (optical depth 10 against
// 0.1-0.4 next to it: #212's near-cloud checker, #310); with one shared
// offset over the whole step, the optical depth swung so far between frames
// that the temporal blend's steady-state noise printed dark grain on near,
// low-sun clouds (#316's review).
public static const int CLOUD_LIGHT_SAMPLES = 6;

public float cloud_light_depth(CloudLayer L, Texture3D base, Texture3D detail, Texture2D curl,
                               Texture2D weather, SamplerState samp, float3 p, float3 to_light,
                               float jitter, float footprint_km) {
    float tau = 0.0;
    float t = 0.0;
    float ds = 0.04 * L.shell.y; // first step: 4 % of the shell
    for (int i = 0; i < CLOUD_LIGHT_SAMPLES; ++i) {
        float3 q = p + to_light * (t + ds * (0.25 + 0.5 * frac(jitter + float(i) * 0.6180340)));
        float lod = cloud_detail_lod(L, max(ds, footprint_km));
        tau += cloud_density(L, base, detail, curl, weather, samp, q, i >= 4, lod) * ds;
        t += ds;
        ds *= 2.0;
    }
    float3 far_q = p + to_light * (t + 0.5 * L.shell.y);
    tau += cloud_density(L, base, detail, curl, weather, samp, far_q, true, 0.0) * 0.5 * L.shell.y;
    return tau * L.medium.x;
}

// The optical depth from `p` out of the cloud away from the light (along
// -`to_light`): four cheap samples at doubling distances from 4 % of the
// shell, each at its own golden-ratio offset in the middle half of its step
// (as cloud_light_depth). The cloud beyond a sample reflects the light back
// toward it (the two-stream's upward stream, cloud_light_scattering).
public static const int CLOUD_AWAY_SAMPLES = 4;

public float cloud_away_depth(CloudLayer L, Texture3D base, Texture3D detail, Texture2D curl,
                              Texture2D weather, SamplerState samp, float3 p, float3 to_light,
                              float jitter) {
    float tau = 0.0;
    float t = 0.0;
    float ds = 0.04 * L.shell.y;
    for (int i = 0; i < CLOUD_AWAY_SAMPLES; ++i) {
        float3 q = p - to_light * (t + ds * (0.25 + 0.5 * frac(jitter + float(i) * 0.6180340 + 0.5)));
        tau += cloud_density(L, base, detail, curl, weather, samp, q, true, 0.0) * ds;
        t += ds;
        ds *= 2.0;
    }
    return tau * L.medium.x;
}

// The sky's mean radiance over the upper hemisphere: four sky-view LUT
// samples (zenith, and 30 degrees up toward, away from and across the sun).
// `view_r`: the LUT's view radius (km; AtmospherePass::skyview_radius_km).
public float3 cloud_sky_ambient(Texture2D skyview, SamplerState samp, float3 sun, float view_r) {
    float3 h = normalize(float3(sun.x, 0.0, sun.z) + float3(1e-4, 0.0, 0.0));
    float3 side = float3(-h.z, 0.0, h.x);
    const float c30 = 0.8660254;
    float3 a = sample_skyview(skyview, samp, float3(0.0, 1.0, 0.0), sun, view_r).rgb;
    a += sample_skyview(skyview, samp, h * c30 + float3(0.0, 0.5, 0.0), sun, view_r).rgb;
    a += sample_skyview(skyview, samp, -h * c30 + float3(0.0, 0.5, 0.0), sun, view_r).rgb;
    a += sample_skyview(skyview, samp, side * c30 + float3(0.0, 0.5, 0.0), sun, view_r).rgb;
    return a * 0.25;
}

// ---------------------------------------------------------------------------
// Ambient light inside the layer: the isotropic radiance from the sky above
// (`sky`, cloud_sky_ambient) and from the sunlit ground below (`ground`,
// cloud_ground_radiance), each reaching the sample through the cloud
// between it and the layer's top or base.
//
// Diffuse light crossing a slab of vertical optical depth tau goes through
// with the slab's two-stream transmittance (cloud_two_stream_transmittance;
// 1 at a thin edge). This is the physical form of the vertical darkening
// that Schneider's Nubis in-scatter probability (2015 / 2017) models with a
// height-fraction curve: grey, flat bases under a column of cloud, bright
// tops, and a base that sees the ground beneath it instead of a dimmed copy
// of the sky.
// CPU twin: cloud_reference::ambient_transmittance / ambient_scattering.
// ---------------------------------------------------------------------------

// Two-stream diffuse transmittance of a non-absorbing slab of optical
// depth `tau`: T = 1 / (1 + gamma tau), the form of Stephens' eq. 15.20b
// ("Radiative Transfer Revisited: Two-Stream Models", AT622 notes, sec. 15,
// whose hemispheric closure has gamma = (1 - g) / 2) with the Eddington
// gamma1 (Toon et al. 1989, Table 1), g the
// droplets' asymmetry (0.8-0.85 for water clouds, ibid.). gamma is the
// Eddington closure's gamma1 = gamma2 = (7 - w (4 + 3g)) / 4 at single-
// scattering albedo w = 1, i.e. 3 (1 - g) / 4 (Meador & Weaver 1980; Toon
// et al. 1989, Table 1): its T falls off as 1 / (3/4 (1 - g) tau), the
// diffusion limit of thick slabs. Stephens' hemispheric (1 - g) / 2 lets
// 1.5x that through thick clouds, which lit fair-weather cumulus through
// and through: pale shaded sides, flat clouds (the --min-cloud-form check).
public static const float CLOUD_ASYMMETRY = 0.85;
public static const float CLOUD_TWO_STREAM_GAMMA = 0.75 * (1.0 - CLOUD_ASYMMETRY);

public float cloud_two_stream_transmittance(float tau) {
    return 1.0 / (1.0 + CLOUD_TWO_STREAM_GAMMA * max(tau, 0.0));
}

public float cloud_ambient_transmittance(CloudLayer L, float tau) {
    return cloud_two_stream_transmittance(tau);
}

// The ambient radiance a sample scatters (isotropically; per unit sigma_s),
// with optical depths tau_up to the layer's top and tau_down to its base.
// The sky fills the upper hemisphere and the ground the lower one, so the
// isotropic phase function's mean over the sphere, (1 / 4 pi) the integral of
// the incident radiance, takes half of each.
public float3 cloud_ambient(CloudLayer L, float3 sky, float3 ground, float tau_up, float tau_down) {
    return L.phase.w * 0.5 * (sky * cloud_ambient_transmittance(L, tau_up) +
                              ground * cloud_ambient_transmittance(L, tau_down));
}

// Radiance of the Lambertian ground below the layer (albedo L.ground.rgb):
// lit by the sky (radiance `sky` over the upper hemisphere: irradiance
// pi sky) through the layer (`sky_trans`) and by the sun at irradiance
// `e_sun` and cosine `mu_sun` through the layer's shadow (`sun_trans`),
// each the area mean the base sees.
public float3 cloud_ground_radiance(CloudLayer L, float3 sky, float sky_trans, float3 e_sun,
                                    float mu_sun, float sun_trans) {
    return L.ground.rgb * (sky * sky_trans + e_sun * (max(mu_sun, 0.0) * sun_trans / ATMOS_PI));
}

// The optical depth of the vertical column from `p` over `length_km`
// (negative: downward) to the layer's top or base, for the ambient light:
// CLOUD_COLUMN_SAMPLES cheap samples, stratified over the column and jittered
// within their strata (the temporal accumulation averages the jitter).
// A single probe standing for the whole column (as before) made the ambient
// binary: one sample in a dense core turned the column opaque (tau ~ 48), and
// rays whose first samples drew that printed dark specks on near, dense
// clouds that the temporal clamp kept (#212's 2-pixel checker).
public static const int CLOUD_COLUMN_SAMPLES = 3;

public float cloud_column_depth(CloudLayer L, Texture3D base, Texture3D detail, Texture2D curl,
                                Texture2D weather, SamplerState samp, float3 p, float length_km,
                                float jitter) {
    float seg = length_km / float(CLOUD_COLUMN_SAMPLES);
    float sum = 0.0;
    for (int i = 0; i < CLOUD_COLUMN_SAMPLES; ++i) {
        float y = (float(i) + 0.25 + 0.5 * jitter) * seg;
        sum += cloud_density(L, base, detail, curl, weather, samp, p + float3(0.0, y, 0.0), true,
                             0.0);
    }
    return sum * abs(seg) * L.medium.x;
}

// ---------------------------------------------------------------------------
// The march of one view ray through the layer (the cloud pass and the IBL
// probe). From the camera (ATMOS_VIEW_HEIGHT) along `dir` through the
// spherical shell, at most CLOUD_MAX_MARCH_KM and `limit_km`. Adaptive
// stepping (Schneider 2015): coarse steps through empty space on the cheap
// density; on a hit, step back and continue at a quarter of the step with
// the full density and lighting until CLOUD_EMPTY_FINE samples in a row are
// empty. `base_steps` coarse steps span a vertical ray (twice as many toward
// the horizon); `jitter` (0..1) offsets the start and the light samples.
// Returns the luminance, the transmittance and the transmittance-weighted
// distance (depth_sum / weight_sum, km).
// ---------------------------------------------------------------------------
public static const int   CLOUD_MAX_STEPS = 192; // iterations (coarse + fine) per ray
public static const int   CLOUD_EMPTY_FINE = 6;  // empty fine samples before stepping coarse again
// The moon's light march runs only where its irradiance exceeds this
// fraction of the sun's (by day it is ~1e-6 of it, invisible but as costly).
public static const float CLOUD_MOON_MIN_RATIO = 1e-3;

float max3(float3 v) {
    return max(v.x, max(v.y, v.z));
}
public static const float CLOUD_MAX_MARCH_KM = 60.0;

public struct CloudRay {
    public float3 lum;
    public float  trans;
    public float  depth_sum;
    public float  weight_sum;
    // The sun's (area-mean) transmittance through the layer above the air
    // between a camera below the layer and the clouds the ray meets; 1 from
    // inside or above the layer. Scales the air light in front of the clouds
    // (#246): under a closed deck that air is in the deck's shadow, and lit
    // as clear air it veiled the dark base in blue.
    public float  air_sun;
}

public float cloud_layer_distance(float r, float mu, float shell_radius) {
    float disc = r * r * (mu * mu - 1.0) + shell_radius * shell_radius;
    if (disc < 0.0) return -1.0;
    return -r * mu + sqrt(disc);
}

// The segment [t_in, t_out] (km) of a ray from radius r (zenith cosine mu)
// inside the cloud shell [bottom_r, top_r], for a camera below, inside or
// above it: the first stretch of shell along the ray (a downward ray from
// above leaves through the bottom; one from inside ends at the bottom or
// the top). False when the ray misses the shell or meets the ground first.
public bool cloud_shell_segment(float r, float mu, float bottom_r, float top_r, out float t_in,
                                out float t_out) {
    t_in = 0.0;
    t_out = 0.0;
    float r2m = r * r * (mu * mu - 1.0);
    float disc_b = r2m + bottom_r * bottom_r;
    float disc_t = r2m + top_r * top_r;
    if (r < bottom_r) {
        // Below: the ray leaves the inner sphere (always) and then the outer.
        if (intersects_ground(r, mu)) return false;
        t_in = -r * mu + sqrt(max(disc_b, 0.0));
        t_out = -r * mu + sqrt(max(disc_t, 0.0));
    } else if (r <= top_r) {
        // Inside: until the ray meets the bottom sphere (going down) or
        // leaves through the top.
        t_in = 0.0;
        float t_bottom = disc_b >= 0.0 ? -r * mu - sqrt(disc_b) : -1.0;
        t_out = t_bottom > 0.0 ? t_bottom : -r * mu + sqrt(max(disc_t, 0.0));
    } else {
        // Above: only rays that enter the outer sphere, until the inner one
        // or out of the outer.
        if (mu >= 0.0 || disc_t < 0.0) return false;
        t_in = -r * mu - sqrt(disc_t);
        float t_bottom = disc_b >= 0.0 ? -r * mu - sqrt(disc_b) : -1.0;
        t_out = t_bottom > 0.0 ? t_bottom : -r * mu + sqrt(disc_t);
    }
    return t_out > t_in;
}

public CloudRay march_cloud_layer(CloudLayer L, Texture3D g_base, Texture3D g_detail,
                                  Texture2D g_curl, Texture2D g_weather,
                                  SamplerState g_noise_sampler, Texture2D g_transmittance,
                                  SamplerState g_lut_sampler, float3 dir, float limit,
                                  float jitter, float3 ambient_top, float steps,
                                  float view_alt_km, float pixel_angle) {
    CloudRay out;
    out.lum = float3(0.0, 0.0, 0.0);
    out.trans = 1.0;
    out.depth_sum = 0.0;
    out.weight_sum = 0.0;
    out.air_sun = 1.0;
    float r = ATMOS_GROUND_RADIUS + view_alt_km;
    float mu = dir.y;
    float bottom_r = ATMOS_GROUND_RADIUS + L.shell.x;
    float top_r = bottom_r + L.shell.y;
    if (L.shell.z <= 0.001) return out;
    float t_in;
    float t_out;
    if (!cloud_shell_segment(r, mu, bottom_r, top_r, t_in, t_out)) return out;
    t_out = min(min(t_out, t_in + CLOUD_MAX_MARCH_KM), limit);
    if (t_out <= t_in) return out;
    float3 lum = float3(0.0, 0.0, 0.0);
    float trans = 1.0;
    float depth_sum = 0.0;
    float weight_sum = 0.0;
    // Twice the steps toward the horizon, where the segment is long and
    // shallow.
    float base_steps = steps * lerp(2.0, 1.0, saturate(abs(mu) * 3.0));
    float coarse = (t_out - t_in) / base_steps;
    float fine = coarse * 0.25;
    float cos_sun = dot(dir, L.sun.xyz);
    float cos_moon = dot(dir, L.moon.xyz);
    float bottom = L.shell.x;
    float top = bottom + L.shell.y;
    // The ground light the layer's base sees: the ground under where the ray
    // enters the layer, lit by the sun through the layer's shadow there and
    // by the sky through the column above it (diffusely), each spread by the
    // coverage to the area mean of a broken field (the base sees kilometres
    // of ground; an overcast deck shades all of it).
    float3 ground;
    {
        float3 below = float3(dir.x * t_in, 0.0, dir.z * t_in);
        float3 e_ground = cloud_light_irradiance(g_transmittance, g_lut_sampler, L.sun, 0.0);
        float tau_sky = cloud_path_depth(L, g_base, g_detail, g_curl, g_weather, g_noise_sampler,
                                         below, float3(0.0, 1.0, 0.0),
                                         CLOUD_GROUND_SHADOW_STEPS, L.shell.y);
        float sky_trans = lerp(1.0, cloud_ambient_transmittance(L, tau_sky), L.shell.z);
        float sun_trans = 1.0;
        if (any(e_ground > 0.0)) {
            float tau_sun = cloud_path_depth(L, g_base, g_detail, g_curl, g_weather,
                                             g_noise_sampler, below, L.sun.xyz,
                                             CLOUD_GROUND_SHADOW_STEPS, L.shell.y);
            sun_trans = lerp(1.0, cloud_octave_transmittance(L, tau_sun), L.shell.z);
        }
        ground = cloud_ground_radiance(L, ambient_top, sky_trans, e_ground, L.sun.y, sun_trans);
        // From below the layer, the air in front of the clouds lies under the
        // same stretch of layer as this ground.
        if (r < bottom_r) out.air_sun = sun_trans;
    }
    float t = t_in + jitter * coarse;
    bool in_cloud = false;
    bool left_fine = false; // the last coarse step left a cloud: do not step back into it
    int empty = 0;
    for (int i = 0; i < CLOUD_MAX_STEPS; ++i) {
        if (t >= t_out || trans < 0.005) break;
        float dt = in_cloud ? fine : coarse;
        float alt = sqrt(r * r + t * t + 2.0 * r * t * mu) - ATMOS_GROUND_RADIUS;
        float3 p = float3(dir.x * t, alt, dir.z * t);
        if (!in_cloud) {
            if (cloud_density(L, g_base, g_detail, g_curl, g_weather, g_noise_sampler, p, true,
                              0.0) > 0.0) {
                // Step back to where the cloud may begin, unless the march
                // just left fine mode: the samples behind were already
                // marched (empty), and stepping back would re-march them.
                in_cloud = true;
                empty = 0;
                if (!left_fine) t = max(t - coarse + fine * jitter, t_in);
            } else {
                t += coarse;
                left_fine = false;
            }
            continue;
        }
        float footprint = t * pixel_angle;
        float d_cheap;
        float d = cloud_density_and_cheap(L, g_base, g_detail, g_curl, g_weather, g_noise_sampler,
                                          p, false, cloud_detail_lod(L, footprint), d_cheap);
        if (d <= 0.0) {
            if (++empty >= CLOUD_EMPTY_FINE) {
                in_cloud = false;
                left_fine = true;
            }
            t += dt;
            continue;
        }
        empty = 0;
        float sigma_t = d * L.medium.x;
        float h_frac = (alt - bottom) / L.shell.y;
        float in_scatter = cloud_in_scatter_probability(h_frac, d_cheap);
        float sigma_s = sigma_t * L.medium.y;
        // Optical depth to the layer's top and base (cloud_column_depth).
        float up = max(top - alt, 0.0);
        float down = max(alt - bottom, 0.0);
        float tau_up = cloud_column_depth(L, g_base, g_detail, g_curl, g_weather,
                                          g_noise_sampler, p, up, jitter);
        float tau_down = cloud_column_depth(L, g_base, g_detail, g_curl, g_weather,
                                            g_noise_sampler, p, -down, jitter);
        float3 s = sigma_s * cloud_ambient(L, ambient_top, ground, tau_up, tau_down);
        float3 e_sun = cloud_light_irradiance(g_transmittance, g_lut_sampler, L.sun, alt);
        if (any(e_sun > 0.0)) {
            float tau = cloud_light_depth(L, g_base, g_detail, g_curl, g_weather, g_noise_sampler,
                                          p, L.sun.xyz, jitter, footprint);
            float away = cloud_away_depth(L, g_base, g_detail, g_curl, g_weather,
                                          g_noise_sampler, p, L.sun.xyz, jitter);
            s += cloud_light_scattering(L, e_sun, sigma_s, tau, away, cos_sun, in_scatter);
        }
        // The moon's own light march only where it is not negligible next to
        // the sun (~1e-6 of it by day): at night and in twilight.
        float3 e_moon = cloud_light_irradiance(g_transmittance, g_lut_sampler, L.moon, alt);
        if (any(e_moon > 0.0) && max3(e_moon) > CLOUD_MOON_MIN_RATIO * max3(e_sun)) {
            float tau = cloud_light_depth(L, g_base, g_detail, g_curl, g_weather, g_noise_sampler,
                                          p, L.moon.xyz, jitter, footprint);
            float away = cloud_away_depth(L, g_base, g_detail, g_curl, g_weather,
                                          g_noise_sampler, p, L.moon.xyz, jitter);
            s += cloud_light_scattering(L, e_moon, sigma_s, tau, away, cos_moon, in_scatter);
        }
        float step_len = min(dt, t_out - t);
        float before = trans;
        lum += integrate_step(s, sigma_t, step_len, trans);
        float w = before - trans;
        depth_sum += (t + 0.5 * step_len) * w;
        weight_sum += w;
        t += dt;
    }
    out.lum = lum;
    out.trans = trans;
    out.depth_sum = depth_sum;
    out.weight_sum = weight_sum;
    return out;
}

// ---------------------------------------------------------------------------
// The sun's transmittance through the layer (cloud shadow map, R13.1): the
// optical depth along the line from camera-relative `offset_km` toward
// `sun_dir` through the shell (midpoint rule, `steps` samples, at most
// CLOUD_SHADOW_PATH_KM), with the first octave's depth scale b so that the
// shadows carry the same multiple-scattering softening the clouds are lit
// with.
// ---------------------------------------------------------------------------
public static const float CLOUD_SHADOW_PATH_KM = 80.0;
// Steps of the ground-light shadow lookup (march_cloud_layer, once per ray).
public static const int CLOUD_GROUND_SHADOW_STEPS = 8;

// The optical depth along the line from `offset_km` toward `dir_up`
// (pointing up) through the shell. `footprint_km` is the width each sample
// stands for (the shadow map's texel; the detail is filtered to it or to the
// step, whichever is wider).
public float cloud_path_depth(CloudLayer L, Texture3D base, Texture3D detail, Texture2D curl,
                              Texture2D weather, SamplerState samp, float3 offset_km,
                              float3 dir_up, int steps, float footprint_km) {
    if (L.shell.z <= 0.001 || dir_up.y <= 1e-3) return 0.0;
    float y0 = offset_km.y;
    float bottom = L.shell.x;
    float top = bottom + L.shell.y;
    float t_in = max((bottom - y0) / dir_up.y, 0.0);
    float t_out = (top - y0) / dir_up.y;
    float len = min(t_out - t_in, CLOUD_SHADOW_PATH_KM);
    if (len <= 0.0) return 0.0;
    float dt = len / float(steps);
    float lod = cloud_detail_lod(L, max(footprint_km, dt));
    float depth = 0.0;
    for (int i = 0; i < steps; ++i) {
        float3 p = offset_km + dir_up * (t_in + (float(i) + 0.5) * dt);
        depth += cloud_density(L, base, detail, curl, weather, samp, p, false, lod) * dt;
    }
    return depth * L.medium.x;
}

public float cloud_shadow_transmittance(CloudLayer L, Texture3D base, Texture3D detail,
                                        Texture2D curl, Texture2D weather, SamplerState samp,
                                        float3 offset_km, float3 sun_dir, int steps,
                                        float footprint_km) {
    if (L.shell.z <= 0.001 || sun_dir.y <= 1e-3) return 1.0;
    return cloud_octave_transmittance(L, cloud_path_depth(L, base, detail, curl, weather, samp,
                                                          offset_km, sun_dir, steps,
                                                          footprint_km));
}

// Octave 0 transmittance through optical depth tau plus the forward-scattered
// octaves that still get through (diffuse light under the cloud), normalised.
public float cloud_octave_transmittance(CloudLayer L, float tau) {
    float t = 0.0;
    float a = 1.0;
    float b = 1.0;
    float norm = 0.0;
    int octaves = int(L.octaves.w);
    for (int i = 0; i < CLOUD_MAX_OCTAVES; ++i) {
        if (i >= octaves) break;
        t += a * exp(-tau * b);
        norm += a;
        a *= L.octaves.x;
        b *= L.octaves.y;
    }
    return t / max(norm, 1e-6);
}
