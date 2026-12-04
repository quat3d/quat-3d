// parallax_probe.slang — runs the parallax occlusion march (lib/parallax.slang,
// R28) over a list of rays against an analytic height field, so a test can
// compare the GPU with the CPU reference (engine/renderer/parallax.hpp,
// tests/render/parallax_gpu_test.cpp). Not used by the renderer.
//
// Each ray is 7 float4 (mirrors ParallaxProbeRay in the test):
//   [dpdx, scale] [dpdy, reference] [normal, texels_per_uv] [to_eye, lod]
//   [to_light, fade_with_lod] [duvdx, duvdy] [uv, 0, 0]
// and writes 2 float4: [hit uv, depth, travel] [steps, shadow, scale used, frame valid].
// codec_main runs the self-shadow's alpha codec (lib/relief_shadow.slang):
// each item is [shadow, alpha, 0, 0] and writes
// [encode(shadow) x 255, decode(alpha), 0, 0].
// depth_codec_main runs the relief-depth codec (albedo alpha, #459): each
// item is [depth_m, alpha, 0, 0] and writes
// [encode(depth_m) x 255, decode(alpha), 0, 0].
// receiver_codec_main runs the decal-receiver code (R24.3): each item is
// [alpha, 0, 0, 0] and writes [is_receiver(alpha), no_receiver_alpha x 255,
// relief_depth_decode(alpha), ALBEDO_ALPHA_NO_RECEIVER_CODE].
// fade_main runs the self-shadow's fade (relief_shadow_weight): each item is
// 2 float4, [depth_m, cos_light, texel_world, pcf_radius] [shadow, 0, 0, 0],
// and writes [weight, relief_self_shadow(shadow, weight), 0, 0].

import parallax;
import relief_shadow;

// Mirrors engine::renderer::parallax_reference_bricks (parallax.cpp): bricks
// of 4 x 8 per uv unit, offset every other row, with sloped mortar joints.
struct BrickField : IHeightField {
    float height(float2 uv) {
        const float2 cells = float2(4.0, 8.0);
        float2 c = uv * cells;
        const float row = floor(c.y);
        c.x += 0.5 * (row - 2.0 * floor(row * 0.5)); // every other row offset by half a brick
        const float2 f = c - floor(c);
        const float2 edge = min(f, 1.0 - f) / cells; // distance to the joint, in uv
        const float joint = min(edge.x, edge.y);
        // 0 in the joint's centre, 1 on the brick face 0.01 uv in.
        return 0.15 + 0.85 * smoothstep(0.0, 0.01, joint);
    }
}

struct PushConstants {
    float4* rays;
    float4* hits;
    uint    count;
}
[[vk::push_constant]] PushConstants pc;

[shader("compute")]
[numthreads(64, 1, 1)]
void compute_main(uint3 tid: SV_DispatchThreadID) {
    const uint i = tid.x;
    if (i >= pc.count) return;
    const uint base = i * 7;
    const float4 a = pc.rays[base];
    const float4 b = pc.rays[base + 1];
    const float4 c = pc.rays[base + 2];
    const float4 d = pc.rays[base + 3];
    const float4 e = pc.rays[base + 4];
    const float4 g = pc.rays[base + 5];
    const float4 h = pc.rays[base + 6];
    const ParallaxFrame frame = parallax_frame(a.xyz, b.xyz, g.xy, g.zw, c.xyz);
    ParallaxParams p;
    p.uv = h.xy;
    p.scale = a.w;
    p.reference = b.w;
    p.texels_per_uv = c.w;
    p.lod = d.w;
    p.fade_with_lod = e.w > 0.5;
    BrickField field;
    const ParallaxHit hit = parallax_march(field, frame, d.xyz, p);
    const float shadow = parallax_self_shadow(field, frame, hit, e.xyz, p);
    pc.hits[i * 2] = float4(hit.uv, hit.depth, hit.travel);
    pc.hits[i * 2 + 1] = float4(hit.steps, shadow, hit.scale, frame.valid ? 1.0 : 0.0);
}

[shader("compute")]
[numthreads(64, 1, 1)]
void codec_main(uint3 tid: SV_DispatchThreadID) {
    const uint i = tid.x;
    if (i >= pc.count) return;
    const float4 in_item = pc.rays[i];
    pc.hits[i] = float4(relief_shadow_encode(in_item.x) * 255.0, relief_shadow_decode(in_item.y),
                        0.0, 0.0);
}

[shader("compute")]
[numthreads(64, 1, 1)]
void depth_codec_main(uint3 tid: SV_DispatchThreadID) {
    const uint i = tid.x;
    if (i >= pc.count) return;
    const float4 in_item = pc.rays[i];
    pc.hits[i] = float4(relief_depth_encode(in_item.x) * 255.0, relief_depth_decode(in_item.y),
                        0.0, 0.0);
}

[shader("compute")]
[numthreads(64, 1, 1)]
void receiver_codec_main(uint3 tid: SV_DispatchThreadID) {
    const uint i = tid.x;
    if (i >= pc.count) return;
    const float alpha = pc.rays[i].x;
    pc.hits[i] = float4(albedo_alpha_is_receiver(alpha) ? 1.0 : 0.0,
                        albedo_alpha_no_receiver() * 255.0, relief_depth_decode(alpha),
                        ALBEDO_ALPHA_NO_RECEIVER_CODE);
}

[shader("compute")]
[numthreads(64, 1, 1)]
void fade_main(uint3 tid: SV_DispatchThreadID) {
    const uint i = tid.x;
    if (i >= pc.count) return;
    const float4 a = pc.rays[i * 2];
    const float shadow = pc.rays[i * 2 + 1].x;
    const float w = relief_shadow_weight(a.x, a.y, a.z, a.w);
    pc.hits[i] = float4(w, relief_self_shadow(shadow, w), 0.0, 0.0);
}
