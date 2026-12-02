// foliage_wind_sample.slang — the wind at each bending instance's root
// (ROADMAP R14.2, engine/renderer/foliage_wind_pass.hpp).
//
// One thread per work item: an instance of a bending draw that survived the
// pass's CPU culling (the CPU builds the compact list, so instances that do
// not bend cost nothing). Each gets the R13.1 wind field
// (lib/wind_common.slang, the twin of the CPU reference, the same function
// wind_field.slang writes into the grass wind texture) evaluated at its root
// for this frame and, at last frame's root, with last frame's field and
// time: the vertex shaders bend the instance with the first and evaluate its
// velocity with the second (lib/foliage_wind.slang). Every part of a plant
// reads the same root, so bark and leaves bend alike. Records of instances
// without a work item are never written and never read.
//
// Evaluating the field once per instance keeps the ~40 hashes of a field
// sample out of the vertex shaders, and needs no descriptor: everything is
// read and written through buffer device addresses.

import foliage_wind;
import instancing;
import velocity;
import wind_common;

// Mirrors engine::renderer::FoliageWindFrame (240 bytes).
struct FoliageWindFrame {
    WindFieldGpu current;
    WindFieldGpu previous;
    float4       time; // x this frame's wrapped wind time, y last frame's, zw unused
}

// One work item (mirrors engine::renderer::FoliageWindWork): the instance
// and its draw's record.
struct WindWork {
    uint instance; // index into `instances` / `motion` / `out`
    uint draw;     // index into `draws`
}

// Mirrors engine::renderer::FoliageWindPush (56 bytes).
struct PushConstants {
    FoliageWindFrame* frame;
    InstanceData*     instances;
    InstanceMotion*   motion; // parallel to instances; read when has_motion != 0
    WindWork*         work;   // `count` items
    FoliageWindDraw*  draws;
    InstanceWind*     out;    // parallel to instances
    uint              count;
    uint              has_motion;
}
[[vk::push_constant]] PushConstants pc;

[shader("compute")]
[numthreads(64, 1, 1)]
void compute_main(uint3 tid : SV_DispatchThreadID) {
    if (tid.x >= pc.count) return;
    const WindWork item = pc.work[tid.x];
    const uint i = item.instance;
    const FoliageWindDraw d = pc.draws[item.draw];
    const float4x4 model = pc.instances[i].model;
    const float4x4 prev_model = pc.has_motion != 0 ? pc.motion[i].prev_model : model;
    const float3 root = mul(model, float4(d.root.xyz, 1.0)).xyz;
    const float3 prev_root = mul(prev_model, float4(d.root.xyz, 1.0)).xyz;
    const FoliageWindFrame frame = pc.frame[0];
    const float4 w = wind_field_sample(frame.current, root.xz);
    const float4 wp = wind_field_sample(frame.previous, prev_root.xz);
    InstanceWind o;
    o.current = float4(w.x, w.z, w.w, frame.time.x);
    o.previous = float4(wp.x, wp.z, wp.w, frame.time.y);
    pc.out[i] = o;
}
