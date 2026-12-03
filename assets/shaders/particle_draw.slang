// particle_draw.slang — camera-facing particle quads (ROADMAP R10.3).
//
// One indexed instance per drawn particle (vkCmdDrawIndexedIndirect with the
// simulation's arguments); the vertex shader builds the rotated quad from the
// particle, evaluates the size / colour curves and the flipbook frames, and —
// for lit emitters — lights the corner with the sun, the ambient term and the
// clustered point / spot lights of its froxel (R10.1), treating the particle
// as a small isotropic volume (no N.L); R15.2: the ambient is the radiance
// cache's mean radiance where it covers the particle. The fragment shader blends two
// flipbook frames and fades the particle out near the scene depth (soft
// particles), then writes either
//   fragment_additive — premultiplied light, blended ONE, ONE into the HDR, or
//   fragment_wboit    — weighted blended OIT (McGuire & Bavoil, JCGT 2013):
//                       accumulation (RGBA16F, ONE, ONE) and revealage
//                       (R16F, ZERO, ONE_MINUS_SRC_COLOR) for the composite.
// Depth is tested read-only against the scene, so particles hide behind
// geometry and never occlude each other.
//
// R27.4: each corner takes the frame's participating media in front of it
// (lib/media.slang: aerial perspective, fog), per vertex as Hillaire 2020
// suggests for particles. Alpha particles become L T + S; additive ones,
// light added on top of what is already hazed, only L T. The media are
// pre-exposed; the particles' light is in scene units until R22.2.1 (#127)
// pre-exposes it, as for the transparents.

import particle_common;
import clustered_lights;
import instancing; // instance_index() / vertex_index(): Vulkan builtins (no DrawParameters)
import media;
import probe_volume;
import gi_lookup;

ConstantBuffer<ParticleFrame> g_frame;
StructuredBuffer<Emitter>     g_emitters;
StructuredBuffer<Particle>    g_particles;
StructuredBuffer<uint>        g_alive;
StructuredBuffer<uint>        g_counters; // which alive list is live
Texture2D<float>              g_depth;   // scene depth (read-only attachment too)
Texture2D                     g_texture; // flipbook atlas
SamplerState                  g_sampler;
ConstantBuffer<ClusterParams> g_cluster_params;
StructuredBuffer<GpuLight>    g_lights;
StructuredBuffer<uint2>       g_cluster_grid;
StructuredBuffer<uint>        g_cluster_indices;
ConstantBuffer<MediaFrame>    g_media;
Texture3D                     g_media_ap;
Texture3D                     g_media_fog;
Texture2D                     g_media_transmittance;
TextureCube                   g_media_irradiance;
// R15.2: the radiance cache (zeroed constants without one) and each probe's
// mean radiance, the ambient of a lit particle where the cache covers it.
ConstantBuffer<ProbeVolumeConstants> g_gi_volume;
Texture2D                     g_gi_ambient;
Texture2D                     g_gi_visibility;
Texture2D                     g_gi_probe_data;

// Mirrors engine::renderer ParticlePush (particle_pass.cpp).
struct PushConstants {
    uint emitter;
    uint k;
    uint j;
    uint pad;
}
[[vk::push_constant]] PushConstants pc;

static const float INV_PI = 0.31830988618;

struct VsOut {
    float4 position : SV_Position;
    float4 uv : TEXCOORD0;                     // flipbook frame a (xy), frame b (zw)
    float4 color : COLOR0;                     // rgb light (premultiplied by nothing), a alpha
    float  view_depth : TEXCOORD1;
    nointerpolation float frame_blend : TEXCOORD2;
    float4 media : TEXCOORD3; // rgb in-scattering in front of the corner, a transmittance
}

// Light arriving at a world position from the clustered lights.
float3 clustered_radiance(float3 world_pos) {
    float3 sum = float3(0.0, 0.0, 0.0);
    if (g_cluster_params.dims.w == 0) {
        return sum;
    }
    uint2 range = g_cluster_grid[cluster_index_of_world(g_cluster_params, world_pos)];
    for (uint k = 0; k < range.y; ++k) {
        GpuLight light = g_lights[g_cluster_indices[range.x + k]];
        float3 l;
        float3 radiance;
        if (light_incident(light, world_pos, l, radiance)) {
            sum += radiance;
        }
    }
    return sum;
}

float2 flipbook_cell(Emitter e, uint frame) {
    uint columns = uint(e.flipbook.x);
    return float2(float(frame % columns), float(frame / columns));
}

[shader("vertex")]
VsOut vertex_main() {
    const uint vertex_id = vertex_index();
    Emitter e = g_emitters[pc.emitter];
    uint list = particle_live_list(g_counters, e.ids.z);
    uint slot = g_alive[list * g_frame.misc.y + e.range.x + instance_index()];
    Particle p = g_particles[slot];

    float t = saturate(p.age / p.lifetime);
    float size = p.size * particle_size_at(e, t);
    float4 color = particle_color_at(e, t);

    float2 corner = float2(float(vertex_id & 1u), float(vertex_id >> 1u)) - 0.5;
    float s = sin(p.rotation);
    float c = cos(p.rotation);
    float2 r = float2(corner.x * c - corner.y * s, corner.x * s + corner.y * c) * size;
    float3 centre = particle_world_position(e, p.position);
    float3 world_pos = centre + g_frame.camera_right.xyz * r.x + g_frame.camera_up.xyz * r.y;

    VsOut o;
    o.position = particle_mul(g_frame.view_proj, float4(world_pos, 1.0));
    o.view_depth = particle_view_depth(g_frame, world_pos);

    // Flipbook: `fps` loops through the frames; fps 0 plays them once over the life.
    uint frames = max(uint(e.flipbook.z), 1u);
    float phase = e.flipbook.w > 0.0 ? p.age * e.flipbook.w : t * float(frames);
    float whole = floor(phase);
    uint f0;
    uint f1;
    if (e.flipbook.w > 0.0) {
        f0 = uint(whole) % frames;
        f1 = (f0 + 1) % frames;
    } else {
        f0 = min(uint(whole), frames - 1);
        f1 = min(f0 + 1, frames - 1);
    }
    o.frame_blend = phase - whole;
    float2 quad_uv = float2(corner.x + 0.5, 0.5 - corner.y);
    float2 cell_size = 1.0 / e.flipbook.xy;
    o.uv = float4((flipbook_cell(e, f0) + quad_uv) * cell_size,
                  (flipbook_cell(e, f1) + quad_uv) * cell_size);

    float3 rgb = color.rgb;
    if ((e.config.y & PARTICLE_FLAG_LIT) != 0) {
        float3 light = g_frame.sun_color.rgb + clustered_radiance(world_pos);
        // A small isotropic volume scatters the mean incident radiance:
        // the cache's where it covers the particle (lib/gi_lookup.slang).
        ProbeMediaCache gi;
        gi.c = g_gi_volume;
        gi.ambient = g_gi_ambient;
        gi.visibility_atlas = g_gi_visibility;
        gi.probe_data = g_gi_probe_data;
        gi.linear_clamp = g_sampler; // clamp to edge; sampled at level 0
        float3 ambient = gi_media(gi, world_pos, g_frame.ambient.rgb);
        rgb *= ambient + light * INV_PI;
    } else {
        rgb *= e.render.y;
    }
    // Pre-exposed like every light written into the HDR (R22.2.1); the
    // media are stored pre-exposed too.
    o.color = float4(rgb * g_frame.sun_color.w, color.a);
    float2 screen_uv = saturate(o.position.xy / max(o.position.w, 1e-4) * 0.5 + 0.5);
    o.media = media_in_front(g_media, g_media_ap, g_media_fog, g_media_irradiance,
                             g_media_transmittance, g_sampler, screen_uv, world_pos);
    return o;
}

// Shaded colour (rgb, not premultiplied) and coverage of a fragment.
float4 shade(VsOut input) {
    Emitter e = g_emitters[pc.emitter];
    float4 a = g_texture.Sample(g_sampler, input.uv.xy);
    float4 b = g_texture.Sample(g_sampler, input.uv.zw);
    float4 tex = lerp(a, b, input.frame_blend);
    float alpha = input.color.a * tex.a;
    if (e.render.x > 0.0) {
        float2 px = input.position.xy;
        float scene = g_depth.Load(int3(int2(px), 0));
        float2 ndc = px * g_frame.screen.zw * 2.0 - 1.0;
        float scene_depth = particle_linear_depth(g_frame, ndc, scene);
        alpha *= saturate((scene_depth - input.view_depth) * e.render.x);
    }
    return float4(input.color.rgb * tex.rgb, alpha);
}

[shader("fragment")]
float4 fragment_additive(VsOut input) : SV_Target0 {
    float4 s = shade(input);
    return float4(s.rgb * input.media.a * s.a, 0.0);
}

struct WboitOut {
    float4 accum : SV_Target0;
    float4 reveal : SV_Target1;
}

[shader("fragment")]
WboitOut fragment_wboit(VsOut input) {
    float4 s = shade(input);
    s.rgb = s.rgb * input.media.a + input.media.rgb;
    float z = input.view_depth / 5.0;
    float far = input.view_depth / 200.0;
    float far2 = far * far;
    float w = s.a * clamp(10.0 / (1e-5 + z * z + far2 * far2 * far2), 1e-2, 3e3);
    WboitOut o;
    o.accum = float4(s.rgb * s.a, s.a) * w;
    o.reveal = float4(s.a, 0.0, 0.0, 0.0);
    return o;
}
