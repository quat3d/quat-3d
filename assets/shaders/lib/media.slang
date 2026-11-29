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
// the planet's surface (200 km when it does not): the camera's radius is
// MediaFrame.atmosphere.y (0 = the reference view height).
public float media_ground_distance_m(MediaFrame m, float mu) {
    float r = m.atmosphere.y > 0.0 ? m.atmosphere.y : ATMOS_VIEW_HEIGHT;
    float d = intersects_ground(r, mu) ? distance_to_ground(r, mu) : -1.0;
    return d > 0.0 ? min(d * 1000.0, 2.0e5) : 2.0e5;
}

// The exponential height fog in closed form along `dir` over [t0, t1] (m)
// from the camera: rgb in-scattered radiance (pre-exposed), a transmittance.
public float4 media_analytic_height_fog_range(MediaFrame m, TextureCube irradiance,
                                              Texture2D transmittance, SamplerState samp,
                                              float3 dir, float t0, float t1) {
    float tau = height_fog_optical_depth(m.height_fog, m.camera.y, dir.y, t0, t1);
    if (tau <= 0.0) return float4(0.0, 0.0, 0.0, 1.0);
    float trans = exp(-tau);
    float3 sun_rad = m.sun_radiance.rgb;
    if (m.atmosphere.x > 0.5) {
        sun_rad *= fog_sun_transmittance(transmittance, samp, m.sun.y, m.atmosphere.y);
    }
    float3 lin = fog_ambient(irradiance, samp, m.ambient.rgb, m.scale.w) +
                 sun_rad * fog_hg_phase(dot(dir, m.sun.xyz), m.height_fog.w);
    return float4(m.fog_albedo.rgb * lin * (1.0 - trans) * m.scale.y, trans);
}

// The exponential height fog in closed form along `dir` to `dist` (m), from
// the froxel grid's range when it runs: rgb in-scattered radiance
// (pre-exposed), a transmittance.
public float4 media_analytic_height_fog(MediaFrame m, TextureCube irradiance,
                                        Texture2D transmittance, SamplerState samp, float3 dir,
                                        float dist) {
    float t0 = m.flags.z > 0.5 ? m.scale.z : 0.0;
    // A ray below the horizon ends on the planet's surface (R27.4): a sky
    // pixel there is the distant land of the sky-view LUT, not an endless
    // fog layer (which would turn the band below the horizon into flat,
    // fully fogged colour from a camera kilometres up).
    float t1 = min(dist, media_ground_distance_m(m, dir.y));
    return media_analytic_height_fog_range(m, irradiance, transmittance, samp, dir, t0, t1);
}

// Where the analytic fog along `dir` begins (m): the depth by which 5 % of
// its effective optical depth (capped at 3: what is seen through) has
// accumulated, by bisection on the closed form. Before it the ray crosses
// air alone (the AP volume's fog starts at the same grid range).
public float media_fog_onset_distance(MediaFrame m, float3 dir, float dist) {
    float t0 = m.flags.z > 0.5 ? m.scale.z : 0.0;
    float t1 = min(dist, media_ground_distance_m(m, dir.y));
    float tau = height_fog_optical_depth(m.height_fog, m.camera.y, dir.y, t0, t1);
    float target = 0.05 * min(tau, 3.0);
    float lo = t0;
    float hi = t1;
    for (int i = 0; i < 14; ++i) {
        float mid = 0.5 * (lo + hi);
        if (height_fog_optical_depth(m.height_fog, m.camera.y, dir.y, t0, mid) < target) {
            lo = mid;
        } else {
            hi = mid;
        }
    }
    return 0.5 * (lo + hi);
}

// A sky pixel's colour with the analytic fog `hf` (rgb S, a T) inserted at
// its depth rather than in front of everything (R27.4): from a camera
// kilometres up, a fog layer below the horizon lies tens of kilometres away,
// behind that much air. With the aerial perspective volume at the fog's
// onset t_c, A (rgb in-scattering, a transmittance: the air in front), and
// the sky-view colour `sky` = A.rgb + A.a X (X: the air and land behind),
// the pixel is  A.rgb + A.a (S + T_fog X), i.e.
//     sky T_fog + (1 - T_fog) A.rgb + A.a S
// It reduces to sky T + S when the fog starts at the camera (A = no air).
public float3 media_fog_over_sky(MediaFrame m, Texture3D ap, SamplerState samp, float2 uv,
                                 float3 dir, float3 sky, float4 hf) {
    if (hf.a >= 1.0) return sky;
    float4 a = float4(0.0, 0.0, 0.0, 1.0);
    if (m.flags.x > 0.5) {
        float t_c = media_fog_onset_distance(m, dir, 2.0e5);
        a = sample_aerial_perspective(ap, samp, uv, t_c * 0.001);
    }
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
