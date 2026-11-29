// instance_cull.slang — per-view GPU instance culling (ROADMAP R6 / R9.4).
//
// The data contract and the CPU reference these kernels mirror operation for
// operation are in include/engine/renderer/instance_cull.hpp.
//
// compute_main: one workgroup per chunk of up to 64 instances of one draw
// (the CPU lists the chunks, so no per-instance records are uploaded). Each
// thread builds its instance's world bounding sphere once and tests it
// against every view: the camera's planes, or a sun-shadow cascade whose
// planes come from the GPU-fitted cascade buffer (Gribb & Hartmann 2001,
// "Fast Extraction of Viewing Frustum Planes from the World-View-Projection
// Matrix"), its near plane pushed toward the sun by the caster reach, plus
// the projected-size and caster-distance tests for shadow views. A survivor
// takes a slot in its draw's range of the view's visible list with one
// atomic on that (view, draw)'s counter. The counters are descriptor-bound
// storage buffers: atomics through buffer-device-address pointers are
// mistranslated by MoltenVK's SPIRV-Cross (issue #130).
//
// Each survivor also gets a level of detail (R9.4.2, lib/instance_lod.slang;
// contract in engine/renderer/instance_lod.hpp) and is counted into a solid
// or fading bucket of its (view, draw) per level; the slot the atomic hands
// out is kept in the decision buffer.
//
// finalize_main: one thread per (view, draw) turns the bucket counts into
// offsets inside the draw's visible range and writes the indirect commands:
// per half (solid buckets, fading buckets) one command per submesh of each
// non-empty level (that level's index range, the bucket's survivors as the
// instance count, the bucket's start as firstInstance), compacted, the rest
// zeroed, and the half's draw count for vkCmdDrawIndexedIndirectCount.
//
// scatter_main: per instance and view, writes each decision's visible entry
// (instance index, fade) at its bucket's offset plus its slot.
//
// The structure follows Haar & Aaltonen 2015, "GPU-Driven Rendering
// Pipelines" (SIGGRAPH Advances in Real-Time Rendering).

import csm;
import instancing;
import instance_lod;

static const uint CHUNK = 64;
static const uint MAX_VIEWS = 5;
static const uint KIND_PLANES = 0;
static const uint KIND_CASCADE = 1;
static const uint KIND_ALL = 2;
static const uint NEVER_CULL = 1;

// Mirrors engine::renderer::CullDrawGpu (48 bytes).
struct CullDraw {
    float4 local_sphere;  // object-space bounds: xyz centre, w radius
    uint   first_instance;
    uint   instance_count;
    uint   first_command;
    uint   command_count;
    float  shadow_distance; // shadow views: max caster distance, 0 = unlimited
    uint   flags;
    float  lod_bias;        // size scaled by 2^-bias
    uint   lod_count;       // the mesh's levels
}

// Mirrors engine::renderer::CullViewGpu (112 bytes).
struct CullView {
    float4 planes[6]; // kind planes: inward, normalised
    uint   kind;
    uint   cascade;
    float  min_caster_texels;
    float  lod_scale; // planes: P11 (< 0 orthographic); cascade: 1 / reference height
}

// Mirrors engine::renderer::CullParamsGpu (736 bytes).
struct CullParams {
    float4   camera;
    uint     view_count;
    uint     chunk_count;
    uint     draw_count;
    uint     command_count;  // per view
    uint     instance_count; // per view (visible list stride)
    uint     groups_x;
    uint     has_receiver;   // 1: cascade views test the receiver slices
    float    receiver_margin_texels; // filter footprint (instance_cull.hpp)
    float4   receiver_sides[4]; // receiver camera side planes, inward
    float4   receiver_depth;    // view depth as a plane: dot(xyz, x) + w
    float4   lod_thresholds;    // xyz screen thresholds
    float4   lod_params;        // x hysteresis, y shadow-view bias, z 1: zero unused commands (no draw count)
    uint4    lod_info;          // x history slots per view, y frame, z planes fade step, w enabled
    CullView views[MAX_VIEWS];
}

ConstantBuffer<CullParams>       g_params;
StructuredBuffer<InstanceData>   g_instances;
StructuredBuffer<CullDraw>       g_draws;
StructuredBuffer<uint2>          g_chunks;    // (draw, first instance of the chunk within it)
StructuredBuffer<CascadeData>    g_cascades;
StructuredBuffer<uint2>          g_submeshes; // per (draw, level, submesh): (index count, first index)
RWStructuredBuffer<uint>         g_counts;    // [(view * draw_count + draw) * BUCKETS + bucket]
RWStructuredBuffer<uint>         g_offsets;   // same layout: bucket start in the draw's range
RWStructuredBuffer<uint4>        g_decisions; // [view * instance_count + instance]
RWStructuredBuffer<uint>         g_history;   // [view * slots + slot] (instance_lod.hpp)
RWStructuredBuffer<VisibleInstance> g_visible; // [view * 2 * instance_count + entry]
RWStructuredBuffer<uint>         g_commands;  // VkDrawIndexedIndirectCommand (5 uints) each
RWStructuredBuffer<uint>         g_draw_counts; // [(view * draw_count + draw) * 2 + half]

static const uint BUCKETS = 2 * MAX_LODS;

// Inward, normalised plane from a row of the clip matrix (cascade c).
float4 normalised(float4 p) {
    float len = length(p.xyz);
    return len > 0.0 ? p / len : p;
}

// Row r of cascade c's view-projection (stored as 4 columns).
float4 cascade_row(CascadeData d, uint c, uint r) {
    return float4(d.view_proj[c * 4][r], d.view_proj[c * 4 + 1][r], d.view_proj[c * 4 + 2][r],
                  d.view_proj[c * 4 + 3][r]);
}

// The cull test for one view (instance_cull.hpp cull_accepts).
bool accepts(CullView view, CullDraw draw, float3 centre, float radius) {
    if (view.kind != KIND_PLANES && view.kind != KIND_CASCADE) return true;
    if ((draw.flags & NEVER_CULL) != 0) return true;
    float4 planes[6];
    float near_extrude = 0.0;
    if (view.kind == KIND_CASCADE) {
        CascadeData d = g_cascades[0];
        uint c = min(view.cascade, 3u);
        float4 r0 = cascade_row(d, c, 0);
        float4 r1 = cascade_row(d, c, 1);
        float4 r2 = cascade_row(d, c, 2);
        float4 r3 = cascade_row(d, c, 3);
        planes[0] = normalised(r3 + r0);
        planes[1] = normalised(r3 - r0);
        planes[2] = normalised(r3 + r1);
        planes[3] = normalised(r3 - r1);
        planes[4] = normalised(r2);
        planes[5] = normalised(r3 - r2);
        near_extrude = max(d.limits.y, 0.0);
        if (g_params.has_receiver != 0) {
            // The caster's sphere swept away from the sun across the
            // cascade must reach the camera slice this cascade shades.
            float prev_start = c >= 2 ? d.split_far[c - 2] : d.params.y;
            float start = c == 0 ? d.params.y : d.split_far[c - 1];
            if (c > 0) start -= d.params.z * (start - prev_start);
            float3 b = centre + planes[4].xyz * (d.depth_range[c] + near_extrude);
            float slack = radius + g_params.receiver_margin_texels * d.texel_world[c];
            for (uint i = 0; i < 4; ++i) {
                float4 p = g_params.receiver_sides[i];
                float da = dot(p.xyz, centre) + p.w;
                float db = dot(p.xyz, b) + p.w;
                if (max(da, db) < -slack) return false;
            }
            float4 f = g_params.receiver_depth;
            float za = dot(f.xyz, centre) + f.w;
            float zb = dot(f.xyz, b) + f.w;
            if (max(za, zb) < start - slack) return false;
            if (min(za, zb) > d.split_far[c] + slack) return false;
        }
    } else {
        for (uint i = 0; i < 6; ++i) planes[i] = view.planes[i];
    }
    for (uint i = 0; i < 6; ++i) {
        float slack = i == 4 ? near_extrude : 0.0;
        if (dot(planes[i].xyz, centre) + planes[i].w < -(radius + slack)) return false;
    }
    if (view.kind == KIND_CASCADE) {
        CascadeData d = g_cascades[0];
        float texel = d.texel_world[min(view.cascade, 3u)];
        if (texel > 0.0 && view.min_caster_texels > 0.0 &&
            2.0 * radius < view.min_caster_texels * texel) {
            return false;
        }
        if (draw.shadow_distance > 0.0 &&
            length(centre - g_params.camera.xyz) - radius > draw.shadow_distance) {
            return false;
        }
    }
    return true;
}

// The LOD size of a sphere in a view (instance_cull.hpp cull_lod_size).
float lod_size(CullView view, float3 centre, float radius) {
    const float LOD0 = 3.402823e38;
    if (view.kind == KIND_CASCADE) {
        float texel = g_cascades[0].texel_world[min(view.cascade, 3u)];
        if (texel <= 0.0 || view.lod_scale <= 0.0) return LOD0;
        return 2.0 * radius / texel * view.lod_scale;
    }
    if (view.lod_scale < 0.0) return radius * -view.lod_scale;
    if (view.lod_scale == 0.0) return LOD0;
    float d = length(centre - g_params.camera.xyz);
    return radius * view.lod_scale / max(d, 1e-6);
}

// The caster-distance fade share of a sphere in a view
// (instance_cull.hpp cull_shadow_fade, before quantisation): 1 = solid.
static const float SHADOW_FADE_FRACTION = 0.1; // instance_cull.hpp shadow_fade_fraction
static const float SHADOW_FADE_MIN_BAND = 1.0; // metres, shadow_fade_min_band
float shadow_fade(CullView view, CullDraw draw, float3 centre, float radius) {
    if (view.kind != KIND_CASCADE || draw.shadow_distance <= 0.0 ||
        (draw.flags & NEVER_CULL) != 0) {
        return 1.0;
    }
    float edge = length(centre - g_params.camera.xyz) - radius;
    float band = min(draw.shadow_distance,
                     max(SHADOW_FADE_MIN_BAND, SHADOW_FADE_FRACTION * draw.shadow_distance));
    return saturate((draw.shadow_distance - edge) / band);
}

// A decision entry: bucket + 1 (0 = none), the fade progress, outgoing flag.
uint pack_entry(uint bucket, float fade) {
    uint progress = fade >= 1.0 ? LOD_FULL : uint(round(abs(fade) * float(LOD_FULL)));
    return (bucket + 1) | (progress << 8) | (fade < 0.0 ? (1u << 20) : 0u);
}

float entry_fade(uint e) {
    uint progress = (e >> 8) & 0xFFFu;
    if (progress >= LOD_FULL) return 1.0;
    float p = float(progress) / float(LOD_FULL);
    return (e & (1u << 20)) != 0 ? -p : p;
}

[shader("compute")]
[numthreads(64, 1, 1)]
void compute_main(uint3 group : SV_GroupID, uint3 thread : SV_GroupThreadID) {
    uint chunk = group.y * g_params.groups_x + group.x;
    if (chunk >= g_params.chunk_count) return;
    uint2 work = g_chunks[chunk];
    CullDraw draw = g_draws[work.x];
    uint local = work.y + thread.x;
    if (local >= draw.instance_count) return;
    uint index = draw.first_instance + local;

    // World bounding sphere: centre through the model, radius scaled by the
    // largest axis scale (instance_cull.hpp world_sphere).
    InstanceData inst = g_instances[index];
    float3 centre = inst.world_position(draw.local_sphere.xyz).xyz;
    float3x3 m = (float3x3)inst.model;
    float sx = dot(mul(m, float3(1, 0, 0)), mul(m, float3(1, 0, 0)));
    float sy = dot(mul(m, float3(0, 1, 0)), mul(m, float3(0, 1, 0)));
    float sz = dot(mul(m, float3(0, 0, 1)), mul(m, float3(0, 0, 1)));
    float radius = draw.local_sphere.w * sqrt(max(sx, max(sy, sz)));

    // History key (instance_lod.hpp set_lod_key): slot + 1 and its tag.
    uint slot1 = uint(inst.normal_c2.w);
    uint slots = g_params.lod_info.x;
    bool keyed = slot1 > 0 && slot1 <= slots;
    uint tag = keyed ? uint(inst.normal_c1.w) : 0u;

    for (uint v = 0; v < g_params.view_count; ++v) {
        uint4 decision = uint4(0);
        CullView view = g_params.views[v];
        if (accepts(view, draw, centre, radius)) {
            LodStep step;
            step.count = 1;
            step.buckets = uint2(solid_bucket(0), 0);
            step.fades = float2(1.0, 0.0);
            bool levels = g_params.lod_info.w != 0 && view.kind != KIND_ALL &&
                          (draw.flags & NEVER_CULL) == 0 && draw.lod_count > 1;
            if (levels) {
                float bias = draw.lod_bias + (view.kind == KIND_CASCADE ? g_params.lod_params.y : 0.0);
                float size = lod_size(view, centre, radius) * exp2(-bias);
                uint fade_step = view.kind == KIND_PLANES ? g_params.lod_info.z : LOD_FULL;
                uint at = v * slots + (slot1 - 1);
                uint word = keyed ? g_history[at] : 0u;
                step = lod_step(size, word, tag, g_params.lod_info.y, draw.lod_count,
                                g_params.lod_thresholds.xyz, g_params.lod_params.x, fade_step);
                if (keyed) g_history[at] = step.word;
            }
            // Past the start of the caster distance's fade band the solid
            // entry fades instead (shadow views never crossfade levels).
            float fade = shadow_fade(view, draw, centre, radius);
            if (fade < 1.0 && step.count == 1) {
                step.buckets.x = fading_bucket(step.buckets.x % MAX_LODS);
                step.fades.x = fade;
            }
            uint base = (v * g_params.draw_count + work.x) * BUCKETS;
            for (uint e = 0; e < step.count; ++e) {
                uint slot;
                InterlockedAdd(g_counts[base + step.buckets[e]], 1u, slot);
                decision[e * 2] = pack_entry(step.buckets[e], step.fades[e]);
                decision[e * 2 + 1] = slot;
            }
        }
        g_decisions[v * g_params.instance_count + index] = decision;
    }
}

[shader("compute")]
[numthreads(64, 1, 1)]
void scatter_main(uint3 group : SV_GroupID, uint3 thread : SV_GroupThreadID) {
    uint chunk = group.y * g_params.groups_x + group.x;
    if (chunk >= g_params.chunk_count) return;
    uint2 work = g_chunks[chunk];
    CullDraw draw = g_draws[work.x];
    uint local = work.y + thread.x;
    if (local >= draw.instance_count) return;
    uint index = draw.first_instance + local;
    for (uint v = 0; v < g_params.view_count; ++v) {
        uint4 decision = g_decisions[v * g_params.instance_count + index];
        uint base = (v * g_params.draw_count + work.x) * BUCKETS;
        for (uint e = 0; e < 2; ++e) {
            uint packed = decision[e * 2];
            if (packed == 0) continue;
            uint bucket = (packed & 0xFFu) - 1;
            uint pos = 2 * draw.first_instance + g_offsets[base + bucket] + decision[e * 2 + 1];
            VisibleInstance entry;
            entry.index = index;
            entry.fade = entry_fade(packed);
            g_visible[v * 2 * g_params.instance_count + pos] = entry;
        }
    }
}

[shader("compute")]
[numthreads(64, 1, 1)]
void finalize_main(uint3 id : SV_DispatchThreadID) {
    uint total = g_params.view_count * g_params.draw_count;
    if (id.x >= total) return;
    uint v = id.x / g_params.draw_count;
    CullDraw draw = g_draws[id.x - v * g_params.draw_count];
    uint levels = clamp(draw.lod_count, 1u, MAX_LODS);
    uint per_half = draw.command_count / 2;   // levels * submeshes
    uint submeshes = per_half / levels;
    uint base = id.x * BUCKETS;
    uint offset = 0;
    for (uint b = 0; b < BUCKETS; ++b) {
        g_offsets[base + b] = offset;
        offset += g_counts[base + b];
    }
    for (uint half = 0; half < 2; ++half) {
        uint written = 0;
        uint first = v * g_params.command_count + draw.first_command + half * per_half;
        for (uint lod = 0; lod < levels; ++lod) {
            uint bucket = half * MAX_LODS + lod;
            uint count = g_counts[base + bucket];
            if (count == 0) continue;
            uint start = 2 * draw.first_instance + g_offsets[base + bucket];
            for (uint s = 0; s < submeshes; ++s) {
                uint cmd = (first + written) * 5;
                uint2 range = g_submeshes[draw.first_command / 2 + lod * submeshes + s];
                g_commands[cmd + 0] = range.x; // indexCount
                g_commands[cmd + 1] = count;   // instanceCount
                g_commands[cmd + 2] = range.y; // firstIndex
                g_commands[cmd + 3] = 0;       // vertexOffset
                g_commands[cmd + 4] = start;   // firstInstance
                ++written;
            }
        }
        g_draw_counts[id.x * 2 + half] = written;
        // The draws without a draw count read every command of the half
        // (lod_params.z); with one, the commands past it are never read.
        if (g_params.lod_params.z == 0.0) continue;
        for (uint k = written; k < per_half; ++k) {
            uint cmd = (first + k) * 5;
            for (uint w = 0; w < 5; ++w) g_commands[cmd + w] = 0;
        }
    }
}
