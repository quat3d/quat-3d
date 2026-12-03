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
// Shading is the layered terrain material (R26.1, lib/terrain_material.slang)
// through ITerrainMaterial: texture-set layers from the cooked texture arrays
// (ArrayLayerSource; an untextured layer falls back to its tinted colour with
// procedural detail), placed by slope, altitude, the per-tile curvature /
// flow attributes (terrain_attributes.slang) and the edit paint channels.
// Normals come from H at the finest source's spacing (or the pixel
// footprint, whichever is larger), independent of the patch's LOD; the
// altitude rules read the uncurved H. Writes the same GBuffer layout as
// gbuffer.slang; the deferred lighting pass shades terrain like any mesh.

import velocity;
import terrain_cdlod;
import terrain_cdlod_draw;
import terrain_material;
import instancing; // vertex_index(): Vulkan VertexIndex (no DrawParameters)
import pick;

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
// Edit paint (G19 terrain edits): r dirt, g gravel, b garden soil weights,
// a grass-density mask (read by the grass pass, not here). A 1x1 "unpainted"
// texel for tiles without edits.
[[vk::binding(2)]] Texture2D    g_paint;
// Per-tile attributes (terrain_attributes.slang): r = concavity * 0.5 + 0.5,
// g = flow (0 dry .. 1 water collects).
[[vk::binding(3)]] Texture2D    g_attributes;
[[vk::binding(4)]] ConstantBuffer<TerrainMaterialParams> g_material;
// Layer texture sets, one array slice per textured set: sRGB albedo, X/Y
// normal (RG), packed R roughness / G occlusion / B height.
[[vk::binding(5)]] Texture2DArray g_albedo;
[[vk::binding(6)]] Texture2DArray g_normal;
[[vk::binding(7)]] Texture2DArray g_packed;
[[vk::binding(8)]] SamplerState   g_wrap; // trilinear + anisotropic, repeat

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

// The cooked texture arrays; untextured layers (slice < 0) are their tinted
// colour with procedural metre-scale detail.
struct ArrayLayerSource : ITerrainLayerSource {
    float4 global(uint index) {
        if (index == 0) return g_material.global0;
        if (index == 1) return g_material.global1;
        float4 g = g_material.global2;
        g.y = pc.camera.w; // this frame's snowline
        return g;
    }

    TerrainLayerGpu layer(uint index) { return g_material.layers[index]; }

    LayerTexel sample(TerrainLayerGpu l, float2 uv, float2 duvdx, float2 duvdy) {
        LayerTexel t;
        if (l.surface.w < 0.0) {
            const float d = terrain_fbm(uv * 2.0);
            t.albedo = l.fallback.rgb * (0.8 + 0.4 * d);
            t.normal_xy = float2(0.0, 0.0);
            t.roughness = l.fallback.w;
            t.occlusion = 1.0;
            t.height = d;
            return t;
        }
        const float3 a = float3(uv, l.surface.w);
        t.albedo = g_albedo.SampleGrad(g_wrap, a, duvdx, duvdy).rgb;
        t.normal_xy = g_normal.SampleGrad(g_wrap, a, duvdx, duvdy).rg * 2.0 - 1.0;
        const float3 p = g_packed.SampleGrad(g_wrap, a, duvdx, duvdy).rgb;
        t.roughness = p.r;
        t.occlusion = p.g;
        t.height = p.b;
        return t;
    }

    LayerTexel mean(TerrainLayerGpu l) {
        LayerTexel t;
        t.normal_xy = float2(0.0, 0.0);
        if (l.surface.w < 0.0) {
            t.albedo = l.fallback.rgb;
            t.roughness = l.fallback.w;
            t.occlusion = 1.0;
            t.height = 0.5;
            return t;
        }
        const float3 a = float3(0.5, 0.5, l.surface.w);
        const float lod = g_material.global2.z; // the 1x1 mip
        t.albedo = g_albedo.SampleLevel(g_wrap, a, lod).rgb;
        const float3 p = g_packed.SampleLevel(g_wrap, a, lod).rgb;
        t.roughness = p.r;
        t.occlusion = p.g;
        t.height = p.b;
        return t;
    }
}

struct GBufferOut {
    float4 albedo    : SV_Target0;
    float2 normal    : SV_Target1;
    float4 material  : SV_Target2; // r metallic, g roughness, b occlusion, a mask
    float4 clearcoat : SV_Target3; // lib/shading_model.slang: standard, no coat
    float4 emissive  : SV_Target4; // terrain emits nothing; a = 0: no diffuse transmission
    float2 velocity  : SV_Target5;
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

// Shading of one ground point by material M.
TerrainSurface shade<M : ITerrainMaterial>(M material, VsOut input) {
    // World normal from H at the finest source's spacing, widened to the
    // pixel footprint far away (LOD-independent, so morphing never shifts it).
    DrawData d;
    const CdlodHeader h = d.header();
    const float dist = length(input.world - pc.camera.xyz);
    const float footprint = dist * pc.shade.y / h.quad_m;
    const float e = max(cdlod_source_step(d, h, input.lattice), footprint);
    const float3 n = cdlod_normal(d, h, input.lattice, e);

    // The far bucket has no tile attributes or paint: set 0 binds the flat /
    // dry and unpainted 1x1 defaults there, sampled at any uv.
    const float2 attr = g_attributes.SampleLevel(g_sampler, input.uv, 0.0).rg;
    TerrainSurfaceInput s;
    // The drawn (curved) position for distance and derivatives, but the
    // uncurved H for the altitude rules: the snowline and altitude layers
    // must not sink with the curvature drop (126 m at 40 km).
    const float2 off = (input.lattice - h.eye) * h.quad_m;
    s.world_pos = input.world;
    s.world_pos.y += cdlod_curvature_drop(length(off), h.planet_radius);
    s.normal = n;
    s.slope_deg = degrees(acos(saturate(n.y)));
    s.concavity = attr.r * 2.0 - 1.0;
    s.flow = attr.g;
    s.paint = g_paint.SampleLevel(g_sampler, input.uv, 0.0);
    s.view_distance = dist;
    s.dpdx = ddx(input.world);
    s.dpdy = ddy(input.world);
    return material.evaluate(s);
}

[shader("fragment")]
GBufferOut fragment_main(VsOut input) {
    LayeredTerrainMaterial<ArrayLayerSource> material;
    material.source = ArrayLayerSource();
    const TerrainSurface surf = shade(material, input);

    GBufferOut o;
    o.albedo = float4(surf.albedo, 1.0);
    o.normal = oct_encode(surf.normal);
    o.material = float4(0.0, surf.roughness, surf.occlusion, 1.0);
    o.clearcoat = float4(0.0, 0.0, 0.0, 0.0);
    o.emissive = float4(0.0, 0.0, 0.0, 0.0);
    o.velocity = surface_velocity(input.cur_clip, input.prev_clip, pc.motion.xy);
    return o;
}

// The pick pass (render.pick, lib/pick.slang): the terrain's id and its
// geometric normal (the rasterised surface's, from the position's screen
// derivatives, turned up).
[shader("fragment")]
PickOut pick_main(VsOut input) {
    float3 n = normalize(cross(ddy(input.world), ddx(input.world)));
    if (n.y < 0.0) n = -n;
    PickOut o;
    o.id = k_pick_terrain;
    o.normal = float4(n, input.cur_clip.w);
    return o;
}
