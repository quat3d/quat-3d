// decal_apply.slang — deferred box-projected decals written into the GBuffer
// (ROADMAP R24.1), after every opaque GBuffer writer and before the wet
// surfaces, GTAO, SSR and the lighting, so every later pass sees one surface.
//
// Tiled like Andersson's tiled deferred shading ("DirectX 11 Rendering in
// Battlefield 3", GDC 2011): one 16x16 workgroup per screen tile reduces the
// tile's depth range, tests every decal's culled bounds (decal_cull.slang)
// against the tile's rectangle and depth range into a bit mask in shared
// memory — one bit per decal, so the list keeps the decals' draw order — and
// then each pixel applies the tile's decals in that order. Every invocation
// of the workgroup walks the same list, so a decal's texture slots are
// dynamically uniform and index the texture array without non-uniform
// indexing.
//
// Per pixel and decal (Kim, SIGGRAPH 2012): the GBuffer position rebuilt
// from depth is moved into the decal's box; outside it nothing happens.
// Inside, opacity = the decal's alpha x its albedo texture's alpha x the
// angle fade (against the pixel's GBuffer normal as drawn) x the fade toward
// the box's faces x the distance fade, and each enabled channel blends
// over the GBuffer: albedo, roughness, metallic, and the normal map moved
// onto the surface (decal_reorient_normal) and blended toward it. Textures
// are sampled with the ray-differential footprint (decal_uv_gradients), so
// mips and anisotropic filtering never jump at depth edges.
//
// The normal goes to a new target (as weather_gbuffer.slang: read-write
// access to an RG16F storage image is not portable); every pixel writes it,
// bit for bit unchanged where no decal touches it. Albedo and material are
// rewritten in place only where a decal changed them.

import csm; // mul_cols
import decal;
import depth_normal;
import octahedral;
import shading_model; // shading_receives_decals (R24.3)

static const uint TILE = 16;
static const uint GROUP = TILE * TILE;
// engine::renderer::decal_max_count / decal_max_textures.
static const uint DECAL_MAX_COUNT = 1024;
static const uint DECAL_MAX_TEXTURES = 64;
static const uint MASK_WORDS = DECAL_MAX_COUNT / 32;
// A uv footprint wider than the whole decal samples its smallest mip anyway.
static const float MAX_FOOTPRINT = 1.0;

ConstantBuffer<DecalFrame>       g_frame;
StructuredBuffer<DecalGpu>       g_decals;
StructuredBuffer<DecalBoundsGpu> g_bounds;
Texture2D                        g_depth;
[format("rgba8")] RWTexture2D<float4> g_albedo;   // read-modify-write in place
Texture2D                        g_shading; // GBuffer shading-model target (lib/shading_model.slang)
Texture2D                        g_normal_in;
[format("rg16f")] RWTexture2D<float2> g_normal;   // every pixel written
[format("rgba8")] RWTexture2D<float4> g_material; // r metallic, g roughness, b occlusion, a coverage
[format("rgba16f")] RWTexture2D<float4> g_emissive; // rgb emitted radiance, a diffuse transmission; read-modify-write
SamplerState                     g_sampler;       // trilinear, anisotropic, clamp to edge
Texture2D                        g_textures[DECAL_MAX_TEXTURES];

groupshared uint s_depth_min;
groupshared uint s_depth_max;
groupshared uint s_mask[MASK_WORDS];

float4 sample_slot(uint slot, float2 uv, float2 ddx_uv, float2 ddy_uv) {
    return g_textures[slot].SampleGrad(g_sampler, uv, ddx_uv, ddy_uv);
}

[shader("compute")]
[numthreads(16, 16, 1)]
void compute_main(uint3 group : SV_GroupID, uint3 tid : SV_DispatchThreadID,
                  uint local : SV_GroupIndex) {
    const uint2 size = uint2(g_frame.extent.xy);
    const uint count = min(uint(g_frame.extent.z), DECAL_MAX_COUNT);
    const uint words = (count + 31u) / 32u;
    const bool in_image = tid.x < size.x && tid.y < size.y;
    const int2 coord = int2(tid.xy);

    if (local == 0u) {
        s_depth_min = 0x7F7FFFFFu; // FLT_MAX bits: depths are non-negative
        s_depth_max = 0u;
    }
    for (uint w = local; w < MASK_WORDS; w += GROUP) {
        s_mask[w] = 0u;
    }
    GroupMemoryBarrierWithGroupSync();

    float2 encoded = float2(0.0, 0.0);
    float4 mat = float4(0.0, 0.0, 0.0, 0.0);
    float  depth = 1.0;
    if (in_image) {
        encoded = g_normal_in.Load(int3(coord, 0)).xy;
        mat = g_material[coord];
        depth = g_depth.Load(int3(coord, 0)).r;
    }
    const bool covered = in_image && mat.a >= 0.5; // background takes no decal
    if (covered) {
        InterlockedMin(s_depth_min, asuint(depth));
        InterlockedMax(s_depth_max, asuint(depth));
    }
    GroupMemoryBarrierWithGroupSync();

    // Bin: decals whose bounds overlap the tile's pixels and depth range.
    if (s_depth_min <= s_depth_max) {
        const float2 tile_lo = float2(group.xy * TILE);
        const float2 tile_hi = tile_lo + float(TILE - 1u);
        const float dmin = asfloat(s_depth_min);
        const float dmax = asfloat(s_depth_max);
        for (uint i = local; i < count; i += GROUP) {
            const DecalBoundsGpu b = g_bounds[i];
            const bool hit = b.rect.x <= tile_hi.x && b.rect.z >= tile_lo.x &&
                             b.rect.y <= tile_hi.y && b.rect.w >= tile_lo.y &&
                             b.depth.x <= dmax && b.depth.y >= dmin && b.depth.z > 0.0;
            if (hit) {
                InterlockedOr(s_mask[i >> 5u], 1u << (i & 31u));
            }
        }
    }
    GroupMemoryBarrierWithGroupSync();

    if (!in_image) {
        return;
    }
    float3 p = float3(0.0, 0.0, 0.0);
    float3 n0 = float3(0.0, 1.0, 0.0);
    if (covered) {
        p = world_from_depth_cols(g_frame.inv_view_proj, coord, size, depth);
        n0 = oct_decode(encoded);
    }
    float3 n = n0;
    float4 albedo = covered ? g_albedo[coord] : float4(0.0, 0.0, 0.0, 0.0);
    // R24.3: surfaces flagged no_decals (characters, foliage) carry the
    // no-decals bit in the shading-model target (lib/shading_model.slang).
    const bool receiver = !covered || shading_receives_decals(g_shading.Load(int3(coord, 0)));
    float3 geometric = float3(0.0, 0.0, 0.0); // the depth buffer's normal, built on first use
    bool   have_geometric = false;
    bool   changed = false;
    float3 emitted = float3(0.0, 0.0, 0.0); // light the decals add (R24.3)
    bool   emissive_changed = false;
    bool   normal_changed = false;

    for (uint w = 0; w < words; ++w) {
        uint bits = s_mask[w];
        while (bits != 0u) {
            const uint bit = firstbitlow(bits);
            bits &= bits - 1u;
            if (!covered || !receiver) {
                continue;
            }
            const uint index = w * 32u + bit;
            const DecalGpu d = g_decals[index];
            const float3 q = decal_local(d, p);
            if (!decal_inside(q)) {
                continue;
            }
            float alpha = d.color.a * g_bounds[index].depth.z * decal_angle_fade(d, n0) *
                          decal_edge_fade(d, q.y);
            if (alpha <= 0.0) {
                continue;
            }
            if (!have_geometric) {
                const float3 v = normalize(g_frame.camera.xyz - p);
                geometric = depth_geometric_normal(g_depth, g_frame.inv_view_proj, coord, size,
                                                   depth, p, v, n0);
                have_geometric = true;
            }
            float2 ddx_uv;
            float2 ddy_uv;
            decal_uv_gradients(d, g_frame.inv_view_proj, float2(coord), float2(size), p, geometric,
                               MAX_FOOTPRINT, ddx_uv, ddy_uv);
            const float2 uv = decal_uv(q);
            const uint channels = d.textures.w;

            float3 colour = d.color.rgb;
            float3 tex_rgb = float3(1.0, 1.0, 1.0);
            if (d.textures.x != DECAL_NO_TEXTURE) {
                const float4 t = sample_slot(d.textures.x, uv, ddx_uv, ddy_uv);
                tex_rgb = t.rgb;
                colour *= t.rgb;
                alpha *= t.a;
            }
            if (alpha <= 0.0) {
                continue;
            }
            float roughness = d.surface.x;
            float metallic = d.surface.y;
            if (d.textures.z != DECAL_NO_TEXTURE) {
                const float4 orm = sample_slot(d.textures.z, uv, ddx_uv, ddy_uv);
                roughness *= orm.g;
                metallic *= orm.b;
            }
            if ((channels & DECAL_ALBEDO) != 0u) {
                albedo.rgb = lerp(albedo.rgb, colour, alpha);
                changed = true;
            }
            if ((channels & DECAL_EMISSIVE) != 0u) {
                // Added, weighted by the opacity; the albedo texture's colour
                // (not the tint) shapes it (forward_decal_apply does the same).
                emitted += d.emissive.rgb * tex_rgb * alpha;
                emissive_changed = true;
            }
            if ((channels & DECAL_ROUGHNESS) != 0u) {
                mat.g = lerp(mat.g, roughness, alpha);
                changed = true;
            }
            if ((channels & DECAL_METALLIC) != 0u) {
                mat.r = lerp(mat.r, metallic, alpha);
                changed = true;
            }
            if ((channels & DECAL_NORMAL) != 0u && d.textures.y != DECAL_NO_TEXTURE) {
                // Z rebuilt from XY, as lib/material.slang reads normal maps.
                float2 nxy = sample_slot(d.textures.y, uv, ddx_uv, ddy_uv).xy * 2.0 - 1.0;
                nxy *= d.surface.z;
                const float nz = sqrt(saturate(1.0 - dot(nxy, nxy)));
                const float3 ts = normalize(float3(nxy, max(nz, 1e-3)));
                const float3 decal_n = decal_reorient_normal(d, n, ts);
                // decal_n lies in n's hemisphere (ts.z > 0), so the blend
                // cannot cancel for a unit n; the guard keeps a malformed
                // GBuffer normal from turning into NaN.
                const float3 blended = lerp(n, decal_n, alpha);
                const float len2 = dot(blended, blended);
                n = len2 > 1e-12 ? blended * rsqrt(len2) : decal_n;
                normal_changed = true;
            }
        }
    }

    // Untouched pixels keep the normal bit for bit (no decode / encode round trip).
    g_normal[coord] = normal_changed ? oct_encode(n) : encoded;
    if (emissive_changed) {
        const float4 e = g_emissive[coord];
        g_emissive[coord] = float4(e.rgb + emitted, e.a);
    }
    if (changed) {
        g_albedo[coord] = saturate(albedo);
        g_material[coord] = saturate(mat);
    }
}
