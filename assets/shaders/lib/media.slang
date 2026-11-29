// media.slang — the participating media between a surface and the camera
// (ROADMAP R13.3 / R27.4), shared by everything that composites over the lit
// image: the atmospherics composite (opaque pixels and the sky), the
// transparent pass and the particles. One description of the frame's media
// (MediaFrame) and one function per term, so a glass pane, a smoke puff and
// the mountain behind them all recede into the same haze.
//
// From the surface toward the camera:
//   1. aerial perspective (Hillaire 2020's froxel volume at the surface's
//      distance: the air and, from the froxel grid's range on, the height
//      fog — R27.4);
//   2. the exponential height fog in closed form where the volume does not
//      carry it (no LUT atmosphere, or aerial perspective off);
//   3. the integrated froxel fog (Wronski 2014 / Hillaire 2015).
// Each is L = L_behind T + S.

import aerial_perspective;
import atmosphere;
import fog;

// std140, 144 bytes; engine::renderer::MediaFrameGpu.
public struct MediaFrame {
    public float4 camera;       // xyz world (m), w unused
    public float4 flags;        // x aerial perspective, y clouds, z froxel fog,
                                // w analytic height fog (1 every pixel, 2 sky pixels only)
    public float4 scale;        // x unused (the volumes are stored pre-exposed), y pre-exposure,
                                // z fog far (m), w IBL intensity
    public float4 height_fog;   // as FogFrame.height_fog
    public float4 fog_albedo;   // rgb albedo
    public float4 sun;          // xyz unit toward the light, w unused
    public float4 sun_radiance; // rgb (scene units)
    public float4 ambient;      // rgb flat ambient radiance
    public float4 atmosphere;   // x: 1 = the sun reaches the fog through the transmittance LUT,
                                // y: the camera's radius (km; 0 = the reference height)
}

// Distance (m) at which a ray from the camera at zenith cosine `mu` meets
// the planet's surface (MEDIA_FOG_RANGE_M when it does not): the camera's
// radius is MediaFrame.atmosphere.y (0 = the reference view height).
public static const float MEDIA_FOG_RANGE_M = 4.0e5;

public float media_ground_distance_m(MediaFrame m, float mu) {
    float r = m.atmosphere.y > 0.0 ? m.atmosphere.y : ATMOS_VIEW_HEIGHT;
    float d = intersects_ground(r, mu) ? distance_to_ground(r, mu) : -1.0;
    return d > 0.0 ? min(d * 1000.0, MEDIA_FOG_RANGE_M) : MEDIA_FOG_RANGE_M;
}

// The analytic height fog along `dir` over [t0, t1] (m) from the camera, on
// the curved planet (R27.4, #222): rgb in-scattered radiance (pre-exposed),
// a transmittance; `onset` receives the depth (m) by which 5 % of its
// effective optical depth (capped at 3: what is seen through) has built up.
//
// Long rays (a sky pixel's runs to the horizon, ~190 km from 2.8 km up, or
// past it) are split into segments of at most MEDIA_FOG_SEGMENT_M. Each is
// integrated exactly between the curved heights of its ends
// (height_fog_depth_curved: over a few km the height is linear to within
// centimetres) and lit where it lies: the sun's transmittance at the
// segment's radius and its own sun zenith, as the AP march lights its fog,
// so distant fog under a low sun is reddened by the air the sunlight
// crossed to reach it. Energy-conserving per segment (Hillaire 2015).
public static const float MEDIA_FOG_SEGMENT_M = 6250.0;
public static const int MEDIA_FOG_MAX_SEGMENTS = 64;

public float4 media_fog_march(MediaFrame m, TextureCube irradiance, Texture2D transmittance,
                              SamplerState samp, float3 dir, float t0, float t1,
                              out float onset) {
    onset = t0;
    if (m.height_fog.x <= 0.0 || t1 <= t0) return float4(0.0, 0.0, 0.0, 1.0);
    float r_cam = m.atmosphere.y > 0.0 ? m.atmosphere.y : ATMOS_VIEW_HEIGHT;
    float mu = dir.y;
    int n = clamp(int(ceil((t1 - t0) / MEDIA_FOG_SEGMENT_M)), 1, MEDIA_FOG_MAX_SEGMENTS);
    float dt = (t1 - t0) / float(n);
    // Pass 1: the total optical depth (for the onset's target).
    float tau_total = 0.0;
    for (int i = 0; i < n; ++i) {
        float a = t0 + float(i) * dt;
        tau_total += height_fog_depth_curved(m.height_fog, m.camera.y, r_cam, mu, a, a + dt);
    }
    if (tau_total <= 0.0) return float4(0.0, 0.0, 0.0, 1.0);
    float target = 0.05 * min(tau_total, 3.0);

    float3 ambient = fog_ambient(irradiance, samp, m.ambient.rgb, m.scale.w);
    float phase = fog_hg_phase(dot(dir, m.sun.xyz), m.height_fog.w);
    float cos_sun = dot(dir, m.sun.xyz);
    float3 s = float3(0.0, 0.0, 0.0);
    float trans = 1.0;
    float tau_acc = 0.0;
    bool found = false;
    for (int i = 0; i < n; ++i) {
        float a = t0 + float(i) * dt;
        float tau = height_fog_depth_curved(m.height_fog, m.camera.y, r_cam, mu, a, a + dt);
        if (tau <= 0.0) continue;
        if (!found && tau_acc + tau >= target) {
            onset = a + dt * saturate((target - tau_acc) / tau);
            found = true;
        }
        tau_acc += tau;
        float3 sun_rad = m.sun_radiance.rgb;
        if (m.atmosphere.x > 0.5) {
            // The segment's middle: its radius and its own sun zenith.
            float tm = a + 0.5 * dt;
            float r_mid = r_cam + (fog_curved_height(m.camera.y, r_cam, mu, tm) - m.camera.y) * 0.001;
            float mu_sun = clamp((r_cam * m.sun.y + tm * 0.001 * cos_sun) / r_mid, -1.0, 1.0);
            sun_rad *= fog_sun_transmittance(transmittance, samp, mu_sun, r_mid);
        }
        float seg_t = exp(-tau);
        s += trans * (ambient + sun_rad * phase) * (1.0 - seg_t);
        trans *= seg_t;
    }
    return float4(m.fog_albedo.rgb * s * m.scale.y, trans);
}

// The analytic height fog along `dir` over [t0, t1] (m): rgb in-scattered
// radiance (pre-exposed), a transmittance (media_fog_march).
public float4 media_analytic_height_fog_range(MediaFrame m, TextureCube irradiance,
                                              Texture2D transmittance, SamplerState samp,
                                              float3 dir, float t0, float t1) {
    float onset;
    return media_fog_march(m, irradiance, transmittance, samp, dir, t0, t1, onset);
}

// The fog's span along `dir` for a pixel `dist` (m) away: from the froxel
// grid's range when it runs, to the pixel or to where the ray meets the
// planet (R27.4) — a sky pixel there is the distant land of the sky-view
// LUT, not endless fog. Rays above the horizon run MEDIA_FOG_RANGE_M, past
// their tangent point and back out of the layer.
public float2 media_fog_span(MediaFrame m, float3 dir, float dist) {
    float t0 = m.flags.z > 0.5 ? m.scale.z : 0.0;
    return float2(t0, min(dist, media_ground_distance_m(m, dir.y)));
}

// The analytic height fog along `dir` to `dist` (m): rgb in-scattered
// radiance (pre-exposed), a transmittance.
public float4 media_analytic_height_fog(MediaFrame m, TextureCube irradiance,
                                        Texture2D transmittance, SamplerState samp, float3 dir,
                                        float dist) {
    float2 span = media_fog_span(m, dir, dist);
    return media_analytic_height_fog_range(m, irradiance, transmittance, samp, dir, span.x,
                                           span.y);
}

// A sky pixel's colour with the analytic fog inserted at its depth rather
// than in front of everything (R27.4): from a camera kilometres up, a fog
// layer below the horizon lies tens of kilometres away, behind that much
// air. With the fog (rgb S, a T_fog), the aerial perspective volume at the
// fog's onset t_c, A (rgb in-scattering, a transmittance: the air in front),
// and the sky-view colour `sky` = A.rgb + A.a X (X: the air and land
// behind), the pixel is  A.rgb + A.a (S + T_fog X), i.e.
//     sky T_fog + (1 - T_fog) A.rgb + A.a S
// It reduces to sky T + S when the fog starts at the camera (A = no air).
public float3 media_fog_over_sky(MediaFrame m, Texture3D ap, TextureCube irradiance,
                                 Texture2D transmittance, SamplerState samp, float2 uv,
                                 float3 dir, float3 sky) {
    float2 span = media_fog_span(m, dir, 1.0e9);
    float t_c;
    float4 hf = media_fog_march(m, irradiance, transmittance, samp, dir, span.x, span.y, t_c);
    if (hf.a >= 1.0) return sky;
    float4 a = float4(0.0, 0.0, 0.0, 1.0);
    if (m.flags.x > 0.5) a = sample_aerial_perspective(ap, samp, uv, t_c * 0.001);
    return sky * hf.a + (1.0 - hf.a) * a.rgb + a.a * hf.rgb;
}

// The media in front of a surface at `world_pos`, seen at screen `uv`:
// rgb in-scattered radiance (HDR units, pre-exposed), a transmittance, so
// the surface's radiance L becomes L a + rgb. The clouds are not included
// (they sit kilometres up, behind any surface this is called for).
public float4 media_in_front(MediaFrame m, Texture3D ap, Texture3D froxels,
                             TextureCube irradiance, Texture2D transmittance, SamplerState samp,
                             float2 uv, float3 world_pos) {
    float3 to_p = world_pos - m.camera.xyz;
    float dist = length(to_p);
    float3 dir = to_p / max(dist, 1e-6);
    float3 s = float3(0.0, 0.0, 0.0);
    float t = 1.0;
    // Far to near: each nearer term attenuates what lies behind it.
    if (m.flags.x > 0.5) {
        float4 a = sample_aerial_perspective(ap, samp, uv, dist * 0.001);
        s = a.rgb; // stored pre-exposed
        t = a.a;
    }
    if (m.flags.w > 0.5 && m.flags.w < 1.5) {
        float4 h = media_analytic_height_fog(m, irradiance, transmittance, samp, dir, dist);
        s = s * h.a + h.rgb;
        t *= h.a;
    }
    if (m.flags.z > 0.5) {
        float4 f = sample_fog(froxels, samp, uv, dist, m.scale.z);
        s = s * f.a + f.rgb;
        t *= f.a;
    }
    return float4(s, t);
}
