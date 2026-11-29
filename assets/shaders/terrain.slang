// terrain.slang — heightmap terrain into the deferred GBuffer (Phase 12,
// R27.2 CDLOD).
//
// Geometry is CDLOD (F. Strugar, "Continuous Distance-Dependent Level of
// Detail for Rendering Heightmaps", JGGGT 14(4), 2009): one instanced
// 16x16-quad patch mesh, drawn with one indexed indirect command per bucket
// (a loaded tile, or the far field) from the patches terrain_lod_select.slang
// selected on the GPU. The vertex stage (lib/terrain_cdlod.slang) morphs the
// patch grid by distance and reads the composite height H (near tiles blended
// into the far field), so neighbouring patches meet without cracks or skirts.
// Positions are camera-relative (the view-projections carry no translation
// beyond the camera's); set 1 holds the CDLOD frame, height pages and
// patches, set 0 the bucket's per-tile material resources.
//
// Shading is fully procedural: slope/height splat between grass, rock and
// snow, broken up by triplanar FBM detail (sin-free hash — NVIDIA fast-trig
// collapses frac(sin()) lattices). Painted edit channels (paths, gravel,
// garden soil) replace the grass / rock splat under the snow. Normals come
// from H at the finest source's spacing (or the pixel footprint, whichever is
// larger), independent of the patch's LOD. Writes the same GBuffer layout as
// gbuffer.slang; the deferred lighting pass shades terrain like any mesh.

import velocity;
import terrain_cdlod;
import terrain_cdlod_draw;
import instancing; // vertex_index(): Vulkan VertexIndex (no DrawParameters)

// Mirrors TerrainDrawPush in terrain_cdlod.cpp (192 bytes).
struct PushConstants {
    float4x4 view_proj;      // jittered, camera-relative
    float4x4 prev_view_proj; // last frame, unjittered, camera-relative (this frame's camera)
    float4   camera;         // xyz camera world position, w = snowline m
    float4   shade;          // x = rock slope (n.y), y = radians per pixel, zw unused
    float4   motion;         // xy = this frame's jitter (NDC), zw unused
    uint4    draw;           // x = view, y = bucket, zw unused
}
[[vk::push_constant]] PushConstants pc;

// Set 0: the bucket's tile (or the far field's defaults). The heightmap is
// the tile's own page; per-tile material layers bind here too.
[[vk::binding(0)]] Texture2D    g_heightmap; // R32F, metres
[[vk::binding(1)]] SamplerState g_sampler;   // linear clamp
// Edit paint (G19.1, engine/terrain/edits.hpp): r dirt, g gravel, b garden
// soil weights, a grass-density mask (read by the grass pass, not here).
[[vk::binding(2)]] Texture2D    g_paint;

struct VsOut {
    float4 clip      : SV_Position;
    float3 world     : WORLD_POS;
    float2 lattice   : LATTICE;   // CDLOD lattice, relative to the frame origin
    float2 uv        : TEXCOORD0; // the bucket tile's uv (far bucket: unused)
    float4 cur_clip  : CUR_CLIP;
    float4 prev_clip : PREV_CLIP;
}

[shader("vertex")]
VsOut vertex_main() {
    const uint id = vertex_index();
    DrawData d;
    const CdlodHeader h = d.header();
    const CdlodPatch patch = cdlod_draw_patch(pc.draw.x, pc.draw.y);
    const uint2 g = cdlod_grid_vertex(id);
    const CdlodVertex v = cdlod_vertex(d, h, patch, g.x, g.y);
    const float3 rel = v.eye_relative(h);

    VsOut o;
    o.world = rel + pc.camera.xyz;
    o.lattice = v.lattice;
    const float q = float(h.quads_per_tile);
    o.uv = frac(v.lattice / q); // O is tile-aligned
    if (patch.bucket != CDLOD_FAR_BUCKET) {
        // The tile's texel convention (Heightmap::sample, physics, grass):
        // texel i at uv (i + 0.5) / res, so per-texel data such as the edit
        // paint lines up with the heights it was painted on.
        const int2 tile = cdlod_tile_of(h, float2(patch.corner - h.origin) + 0.5);
        const float res = float(d.page(patch.bucket).resolution);
        const float2 local = (v.lattice - float2(tile * h.quads_per_tile - h.origin)) / q;
        o.uv = local * (1.0 - 1.0 / res) + 0.5 / res;
    }
    o.clip = mul(pc.view_proj, float4(rel, 1.0));
    o.cur_clip = o.clip;
    o.prev_clip = mul(pc.prev_view_proj, float4(rel, 1.0));
    return o;
}

// --------------------------------------------------------------------------
// Procedural detail noise (sin-free hash12 + rotated-octave FBM).
// --------------------------------------------------------------------------
float detail_hash(float2 p) {
    float3 q = frac(float3(p.x, p.y, p.x) * 0.1031);
    q += dot(q, float3(q.y, q.z, q.x) + 33.33);
    return frac((q.x + q.y) * q.z);
}

float detail_noise(float2 p) {
    float2 i = floor(p);
    float2 f = frac(p);
    float2 u = f * f * (3.0 - 2.0 * f);
    float a = detail_hash(i);
    float b = detail_hash(i + float2(1, 0));
    float c = detail_hash(i + float2(0, 1));
    float d = detail_hash(i + float2(1, 1));
    return lerp(lerp(a, b, u.x), lerp(c, d, u.x), u.y);
}

float detail_fbm(float2 p) {
    const float2x2 rot = float2x2(0.80, 0.60, -0.60, 0.80);
    float v = 0.0;
    float amp = 0.5;
    for (int i = 0; i < 4; ++i) {
        v += amp * detail_noise(p);
        p = mul(rot, p) * 2.13 + float2(7.3, 3.1);
        amp *= 0.5;
    }
    return v;
}

// Triplanar FBM: blend the three world-plane projections by the normal.
float triplanar_fbm(float3 wp, float3 n, float freq) {
    float3 w = abs(n);
    w /= (w.x + w.y + w.z);
    return detail_fbm(wp.zy * freq) * w.x + detail_fbm(wp.xz * freq) * w.y +
           detail_fbm(wp.xy * freq) * w.z;
}

float2 sign_nonzero(float2 v) {
    return float2(v.x >= 0.0 ? 1.0 : -1.0, v.y >= 0.0 ? 1.0 : -1.0);
}

float2 oct_encode(float3 n) {
    n /= (abs(n.x) + abs(n.y) + abs(n.z));
    float2 e = n.xy;
    if (n.z < 0.0) {
        e = (1.0 - abs(float2(e.y, e.x))) * sign_nonzero(e);
    }
    return e;
}

struct GBufferOut {
    float4 albedo    : SV_Target0;
    float2 normal    : SV_Target1;
    float4 material  : SV_Target2; // r metallic, g roughness, b occlusion, a mask
    float2 clearcoat : SV_Target3;
    float4 emissive  : SV_Target4; // terrain emits nothing
    float2 velocity  : SV_Target5;
}

[shader("fragment")]
GBufferOut fragment_main(VsOut input) {
    // World normal from H at the finest source's spacing, widened to the
    // pixel footprint far away (LOD-independent, so morphing never shifts it).
    DrawData d;
    const CdlodHeader h = d.header();
    const float dist = length(input.world - pc.camera.xyz);
    const float footprint = dist * pc.shade.y / h.quad_m;
    const float e = max(cdlod_source_step(d, h, input.lattice), footprint);
    const float3 n = cdlod_normal(d, h, input.lattice, e);

    // Procedural splat: grass on flat ground, rock on slopes, snow up high.
    const float detail = triplanar_fbm(input.world, n, 0.15);    // metre-scale
    const float macro = triplanar_fbm(input.world, n, 0.011);    // ~100 m patches

    const float3 grass = lerp(float3(0.10, 0.17, 0.06), float3(0.16, 0.22, 0.09), macro);
    const float3 rock = lerp(float3(0.21, 0.19, 0.17), float3(0.30, 0.27, 0.24), detail);
    const float3 snow = float3(0.83, 0.86, 0.90);

    const float rock_w =
        smoothstep(pc.shade.x + 0.12, pc.shade.x - 0.12, n.y + (detail - 0.5) * 0.10);
    // Snow holds on slopes up to ~50 degrees at the snowline, rising to ~60
    // degrees 200 m above it, where colder, wind-packed snow and rime plaster
    // steeper faces (slopes past ~60 degrees shed their snow and stay rock).
    const float above_snowline = saturate((input.world.y - pc.camera.w) / 200.0);
    const float snow_hold_ny = lerp(0.643, 0.5, above_snowline); // cos 50 .. cos 60 deg
    const float snow_w = smoothstep(pc.camera.w - 12.0, pc.camera.w + 12.0,
                                    input.world.y + (macro - 0.5) * 30.0) *
                         smoothstep(snow_hold_ny - 0.06, snow_hold_ny + 0.06,
                                    n.y + (detail - 0.5) * 0.08);

    float3 albedo = lerp(grass, rock, rock_w);
    float roughness = lerp(0.95, 0.90, rock_w);

    // Painted materials, normalised when they overlap, with their own
    // metre-scale break-up (packed dirt, speckled gravel, dark loam).
    const float4 paint = g_paint.SampleLevel(g_sampler, input.uv, 0.0);
    const float painted = paint.r + paint.g + paint.b;
    if (painted > 1.0 / 255.0) {
        const float fine = triplanar_fbm(input.world, n, 0.9); // ~1 m grit
        const float3 dirt = lerp(float3(0.20, 0.14, 0.085), float3(0.30, 0.22, 0.14), detail);
        const float3 gravel = lerp(float3(0.28, 0.27, 0.25), float3(0.46, 0.44, 0.41), fine);
        const float3 soil = lerp(float3(0.085, 0.060, 0.040), float3(0.13, 0.09, 0.06), detail);
        const float3 paint_albedo =
            (dirt * paint.r + gravel * paint.g + soil * paint.b) / max(painted, 1e-4);
        const float paint_rough =
            (0.92 * paint.r + 0.80 * paint.g + 0.97 * paint.b) / max(painted, 1e-4);
        const float w = min(painted, 1.0);
        albedo = lerp(albedo, paint_albedo, w);
        roughness = lerp(roughness, paint_rough, w);
    }

    albedo = lerp(albedo, snow, snow_w);
    albedo *= 0.85 + 0.3 * detail; // break up tiling
    roughness = lerp(roughness, 0.55, snow_w);

    GBufferOut o;
    o.albedo = float4(albedo, 1.0);
    o.normal = oct_encode(n);
    o.material = float4(0.0, roughness, 1.0, 1.0);
    o.clearcoat = float2(0.0, 0.0);
    o.emissive = float4(0.0, 0.0, 0.0, 0.0);
    o.velocity = surface_velocity(input.cur_clip, input.prev_clip, pc.motion.xy);
    return o;
}
