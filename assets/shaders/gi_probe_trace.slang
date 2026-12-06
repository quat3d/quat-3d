// gi_probe_trace.slang — the tier-0 radiance tracer of R15.1: traces every
// probe's rays through the voxel scene (lib/gi_voxels.slang) and writes the
// radiance each one brings back and its hit distance, one texel per (ray,
// probe) — the ray results every tier hands the shared probe update
// (gi_probe_relocate.slang, gi_probe_blend.slang).
//
// At a hit the voxel's diffuse albedo reflects the sun (visibility from a
// second march toward it; the cascaded shadow map only covers the view, the
// probes do not), the punctual lights (each with its own shadow march), and
// last frame's probe irradiance at the hit point — DDGI's recursive
// "infinite bounce" (Majercik et al. 2019, sec. 4.3); the voxel's emission
// adds on. A miss returns the sky: the IBL environment (what the irradiance
// cube the probes replace was convolved from) or the flat ambient without
// one. Back-face hits store radiance 0 and -0.2 x their distance (Majercik
// et al. 2021).

import probe_volume;
import gi_voxels;
import clustered_lights;
import atmosphere;
import hdr; // decode_ibl

// Terrain tiles the far march reads (TerrainHeightTile; voxel_tracer_impl.hpp).
static const uint TRACE_TERRAIN_TILES = 16;

// Mirrors GiTraceConstants in voxel_tracer_impl.hpp (std140, 320 bytes).
struct TraceConstants {
    float4 sun_dir;      // xyz toward the sun, w sky mode (0 flat, 1 procedural, 2 atmosphere, 3 HDRI)
    float4 sun_radiance; // rgb sun irradiance (colour x intensity), w 1 = IBL environment bound
    float4 ambient;      // rgb flat ambient (the sky's radiance without IBL), w IBL intensity
    float4 misc;         // x environment LOD for misses, y lights bound, z terrain tiles, w far march m
    float4 tiles[TRACE_TERRAIN_TILES]; // xy origin_xz, z size m, w base_y
}

ConstantBuffer<ProbeVolumeConstants> g_volume;
ConstantBuffer<VoxelCascadeConstants> g_voxels;
ConstantBuffer<TraceConstants>       g_trace;
Texture3D<float4>                    g_vox_albedo;
Texture3D<float4>                    g_vox_normals;
Texture3D<float4>                    g_vox_emission;
Texture3D<float4>                    g_vox_positions; // mean surface point in each voxel
// Last frame's cache (infinite bounce) and the probe states.
Texture2D                            g_irradiance;
Texture2D                            g_visibility;
Texture2D                            g_probe_data;
SamplerState                         g_linear_clamp;
// The sky: IBL environment + irradiance cubes and the atmosphere's
// transmittance LUT (tints the sun as lighting.slang does).
TextureCube                          g_environment;
TextureCube                          g_sky_irradiance;
SamplerState                         g_ibl_sampler;
Texture2D                            g_transmittance_lut;
ConstantBuffer<ClusterParams>        g_cluster_params;
StructuredBuffer<GpuLight>           g_lights;
[format("rgba32f")] RWTexture2D<float4> g_rays; // rgb radiance, a hit distance
// Terrain heights beyond the voxel volume (R32F metres + tiles[i].w).
Texture2D<float>                     g_heights[TRACE_TERRAIN_TILES];

static const float TRACE_PI = 3.14159265358979;
// Punctual lights a hit is lit by at most (the nearest are not sorted: a
// scene with more lights inside the voxel volume lights its bounce with the
// first ones).
static const uint TRACE_MAX_LIGHTS = 32;
// How far (voxels) off the surface a hit's shadow marches start. The hit is
// on the voxel's plane or surface box, but its neighbours' stand up to one
// box slice (1 / VOXEL_BOX_SLICES) further out, and their planes' storage
// differs by VOXEL_PLANE_EPSILON: two slices clear both. (A full voxel, as
// before #413, put the start of a march from a box's top 0.5 m above it,
// into light the surface never sees.)
static const float TRACE_SURFACE_OFFSET = 2.0 / float(VOXEL_BOX_SLICES);

float3 sky_radiance(float3 dir) {
    if (g_trace.sun_radiance.w > 0.5) {
        return decode_ibl(g_environment.SampleLevel(g_ibl_sampler, dir, g_trace.misc.x)) *
               g_trace.ambient.w;
    }
    return g_trace.ambient.rgb;
}

// E / pi from the sky alone, where the probe volume does not reach.
float3 sky_irradiance(float3 n) {
    if (g_trace.sun_radiance.w > 0.5) {
        return decode_ibl(g_sky_irradiance.SampleLevel(g_ibl_sampler, n, 0.0)) * g_trace.ambient.w;
    }
    return g_trace.ambient.rgb;
}

// Terrain height under `xz` (false where no tile covers it).
bool terrain_height(float2 xz, out float h) {
    h = 0.0;
    uint count = min(uint(g_trace.misc.z), TRACE_TERRAIN_TILES);
    for (uint i = 0; i < count; ++i) {
        float4 t = g_trace.tiles[i];
        float2 uv = (xz - t.xy) / t.z;
        if (all(uv >= 0.0) && all(uv < 1.0)) {
            h = g_heights[i].SampleLevel(g_linear_clamp, uv, 0.0) + t.w;
            return true;
        }
    }
    return false;
}

// Beyond the voxel volume a ray can still hit the terrain: a probe near
// the edge of a valley must see the far slope, not sky through the ground.
// March the height tiles from `t0` with steps growing with distance (2 %
// of it, at least `step0`), then refine the crossing by bisection.
bool terrain_march(float3 o, float3 dir, float t0, float step0, out float t_hit) {
    t_hit = 0.0;
    if (g_trace.misc.z < 0.5) return false;
    float t_max = g_trace.misc.w;
    float t = t0;
    float prev = t0;
    for (int i = 0; i < 96 && t < t_max; ++i) {
        float3 p = o + dir * t;
        float h;
        if (terrain_height(p.xz, h) && p.y < h) {
            float lo = prev;
            float hi = t;
            for (int k = 0; k < 5; ++k) {
                float mid = 0.5 * (lo + hi);
                float3 q = o + dir * mid;
                float hm;
                bool below = terrain_height(q.xz, hm) && q.y < hm;
                if (below) hi = mid; else lo = mid;
            }
            t_hit = hi;
            return true;
        }
        prev = t;
        t += max(step0, 0.02 * t);
    }
    return false;
}

// Radiance a far terrain hit sends back: its albedo lit by the sun
// (unshadowed: nothing beyond the voxels is known to occlude it) and the
// sky above it.
float3 terrain_radiance(VoxelSceneConstants v, float3 p, float step) {
    float h0, hx, hz;
    terrain_height(p.xz, h0);
    if (!terrain_height(p.xz + float2(step, 0.0), hx)) hx = h0;
    if (!terrain_height(p.xz + float2(0.0, step), hz)) hz = h0;
    float3 n = normalize(float3(h0 - hx, step, h0 - hz));
    float3 ldir = normalize(g_trace.sun_dir.xyz);
    float3 sun = g_trace.sun_radiance.rgb;
    if (g_trace.sun_dir.w > 1.5 && g_trace.sun_dir.w < 2.5) {
        sun *= sun_transmittance_above_ground(g_transmittance_lut, g_ibl_sampler, ATMOS_VIEW_HEIGHT,
                                              ldir.y);
    }
    float3 e = sun * saturate(dot(n, ldir)) / TRACE_PI + sky_irradiance(n);
    return v.terrain_albedo.rgb * e;
}

// The first hit along a ray through the voxel cascade from level `first`
// up to `t_max` m: each coarser level continues from where the ray left
// the finer one (the clipmap convention), so rays leaving the fine volume
// still meet the walls only a coarser level holds instead of the sky behind
// them. `level` receives the level of the hit (or of the last one marched),
// `t_out` where the ray left the coarsest level.
VoxelHit cascade_march(int first, float3 origin, float3 dir, float t_max, out int level,
                       out float t_out) {
    VoxelHit h;
    h.hit = false;
    h.backface = false;
    h.t = t_max;
    h.voxel = int3(0, 0, 0);
    h.face_normal = -dir;
    h.lift = 0.0;
    level = first;
    float t_min = 0.0;
    int levels = max(g_voxels.info.x, 1);
    for (int l = min(first, levels - 1); l < levels; ++l) {
        VoxelSceneConstants v = g_voxels.levels[l];
        level = l;
        h = voxel_march_from(v, g_vox_albedo, g_vox_normals, g_vox_positions, origin, dir, t_min,
                             t_max);
        if (h.hit) break;
        t_min = max(t_min, voxel_exit_distance(v, origin, dir));
        if (t_min >= t_max) break;
    }
    t_out = t_min;
    return h;
}

// 1 when nothing solid lies within `dist` of `p` toward `dir`, from level
// `first` outward.
float visibility(int first, float3 p, float3 dir, float dist) {
    int level;
    float t_out;
    VoxelHit h = cascade_march(first, p, dir, dist, level, t_out);
    return h.hit ? 0.0 : 1.0;
}

[shader("compute")]
[numthreads(32, 1, 1)]
void compute_main(uint3 tid : SV_DispatchThreadID) {
    ProbeVolumeConstants c = g_volume;
    uint ray = tid.x;
    uint index = tid.y;
    if (ray >= probe_ray_columns(c) || index >= probe_total(c)) return;
    ProbeRef probe = probe_of_linear(c, index);
    int3 local = probe_local_of_slot(c, probe);
    // Not this frame's share of the probes: its rays stay unread.
    if (!probe_updates(c, probe.level, local)) return;
    // A probe without history (its slot holds the probe that left, or it
    // waited for its phase) starts from its lattice point, active.
    float4 stored = probe_restarts(c, probe.level, local)
                        ? float4(0.0, 0.0, 0.0, PROBE_UNSET)
                        : g_probe_data.Load(int3(probe_tile(c, probe), 0));
    float4 data = probe_is_unset(stored) ? float4(0.0, 0.0, 0.0, PROBE_ACTIVE) : stored;
    int2 out_texel = probe_ray_texel(c, index, ray);
    // Inactive probes trace only the fixed rays their classification reads.
    if (data.a > 0.5 && ray >= uint(PROBE_FIXED_RAYS)) {
        g_rays[out_texel] = float4(0.0, 0.0, 0.0, PROBE_UNTRACED);
        return;
    }
    float3 origin = probe_position(c, probe.level, local, data);
    float3 dir = probe_ray_direction(c, ray);

    // Each probe level marches its own voxel level (twice the voxel size and
    // extent per level, like the probes), then the coarser ones.
    int hit_level;
    float t_exit;
    VoxelHit h = cascade_march(probe.level, origin, dir, c.params.x, hit_level, t_exit);
    VoxelSceneConstants v = g_voxels.levels[hit_level];
    if (!h.hit) {
        // The voxels (terrain included) cover the volume: march the
        // terrain only beyond the coarsest level.
        float t_far;
        if (terrain_march(origin, dir, t_exit, v.voxel.x * 2.0, t_far)) {
            g_rays[out_texel] =
                float4(terrain_radiance(v, origin + dir * t_far, v.voxel.x), t_far);
            return;
        }
        g_rays[out_texel] = float4(sky_radiance(dir), PROBE_MISS_DISTANCE);
        return;
    }
    if (h.backface) {
        g_rays[out_texel] = float4(0.0, 0.0, 0.0, -PROBE_BACKFACE_SCALE * h.t);
        return;
    }
    // Shade the hit with the surface the march found: the voxel's plane or
    // the face of its surface box.
    float4 albedo = g_vox_albedo.Load(int4(voxel_texel(v, h.voxel), 0));
    float3 n = h.face_normal;
    float3 emission = g_vox_emission.Load(int4(voxel_texel(v, h.voxel), 0)).rgb;
    float vs = v.voxel.x;
    float3 hit = origin + dir * h.t;
    // The shadow marches start just off the surface (TRACE_SURFACE_OFFSET).
    float3 surface = hit + n * (h.lift + TRACE_SURFACE_OFFSET * vs);

    float3 irradiance = float3(0.0, 0.0, 0.0); // E (not / pi) from the direct lights
    float3 ldir = normalize(g_trace.sun_dir.xyz);
    float ndotl = dot(n, ldir);
    if (ndotl > 0.0 && any(g_trace.sun_radiance.rgb > 0.0)) {
        float3 sun = g_trace.sun_radiance.rgb;
        if (g_trace.sun_dir.w > 1.5 && g_trace.sun_dir.w < 2.5) {
            sun *= sun_transmittance_above_ground(g_transmittance_lut, g_ibl_sampler,
                                                  ATMOS_VIEW_HEIGHT, ldir.y);
        }
        irradiance += sun * ndotl * visibility(hit_level, surface, ldir, c.params.x);
    }
    if (g_trace.misc.y > 0.5) {
        uint count = min(g_cluster_params.dims.w, TRACE_MAX_LIGHTS);
        for (uint k = 0; k < count; ++k) {
            float3 lp;
            float3 radiance;
            if (!light_incident(g_lights[k], hit, lp, radiance)) continue;
            float nl = dot(n, lp);
            if (nl <= 0.0) continue;
            float dist = length(g_lights[k].position_range.xyz - surface);
            irradiance += radiance * nl * visibility(hit_level, surface, lp, max(dist - vs, 0.0));
        }
    }
    // Last frame's cache at the hit (blended to the sky at its edges).
    ProbeVolumeCache cache;
    cache.c = c;
    cache.irradiance_atlas = g_irradiance;
    cache.visibility_atlas = g_visibility;
    cache.probe_data = g_probe_data;
    cache.linear_clamp = g_linear_clamp;
    // Probes without history (a restart, scrolled in) are skipped: their
    // slots hold the light of the probes that left. Where none is left the
    // bounce starts dark and builds up over the next frames (the sky there
    // would light closed rooms until the hysteresis let it decay); outside
    // the volume, the sky.
    cache.history_only = true;
    float3 bounce_at = hit + n * (0.5 * vs);
    float4 bounce = cache.irradiance(bounce_at, n, dir);
    float3 indirect = lerp(sky_irradiance(n), bounce.rgb, bounce.a);
    float3 radiance = emission + albedo.rgb * (irradiance / TRACE_PI + indirect);
    g_rays[out_texel] = float4(radiance, h.t);
}
