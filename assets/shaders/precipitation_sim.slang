// precipitation_sim.slang — camera-anchored rain / snow particles (R13.2).
//
// One thread per particle of one layer (PrecipitationPass records a dispatch
// per layer): engine::weather::precipitation_step on the GPU
// (lib/precipitation_common.slang mirrors the CPU reference). The local wind
// comes from the global wind field texture (R13.1) where there is one, the
// mean wind otherwise; particles under cover in the rain-occlusion map, or
// fallen out of the box, respawn at its top. Entry points:
//   init_main      fills the layer's whole capacity (first frame, reset);
//   simulate_main  steps the layer's active particles.

import precipitation_common;
import wind_common;

ConstantBuffer<PrecipFrame>        g_frame;
RWStructuredBuffer<PrecipParticle> g_particles;
Texture2D                          g_wind;      // WindFieldPass (rgba16f), or a stand-in
Texture2D<float>                   g_occlusion; // rain-occlusion map depth
SamplerState                       g_sampler;   // linear, clamp

// Mirrors engine::renderer::PrecipitationSimPush (16 bytes).
struct PushConstants {
    uint layer;
    uint base;  // first particle of the layer
    uint count; // particles to touch
    uint pad;
}
[[vk::push_constant]] PushConstants pc;

LayerStep layer_step(uint layer) {
    LayerStep l;
    l.centre = g_frame.layer_centre[layer].xyz;
    l.half = g_frame.layer_half[layer].xyz;
    l.micro = g_frame.micro;
    l.dt = g_frame.camera.w;
    l.seed = layer == 0 ? g_frame.seeds.x : g_frame.seeds.y;
    return l;
}

OccFrame occ_frame() {
    OccFrame f;
    f.origin = g_frame.occ_origin;
    f.u = g_frame.occ_u;
    f.v = g_frame.occ_v;
    f.fall = g_frame.occ_fall;
    return f;
}

[shader("compute")]
[numthreads(64, 1, 1)]
void init_main(uint3 tid : SV_DispatchThreadID) {
    if (tid.x >= pc.count) {
        return;
    }
    g_particles[pc.base + tid.x] = respawn_particle(layer_step(pc.layer), tid.x, 0u, true);
}

[shader("compute")]
[numthreads(64, 1, 1)]
void simulate_main(uint3 tid : SV_DispatchThreadID) {
    if (tid.x >= pc.count) {
        return;
    }
    uint index = tid.x;
    LayerStep l = layer_step(pc.layer);
    PrecipParticle p = g_particles[pc.base + index];

    float3 wind = g_frame.wind_mean.xyz;
    if (g_frame.wind_rect.w > 0.5) {
        float4 w = wind_texture_sample(g_wind, g_sampler, float4(g_frame.wind_rect.xyz, 0.0),
                                       p.position.xz);
        wind = float3(w.x, w.z, w.y);
    }
    float fall = particle_fall_speed(p, l.micro.y);
    float3 target = wind * g_frame.motion.x;
    target.y -= fall;
    if (precip_is_flake(p)) {
        // Zikmunda & Vali (1972): flakes zig-zag as they fall.
        float phase = precip_random01(l.seed, index, precip_generation(p), 5) * PRECIP_TWO_PI;
        float rate = 1.5 + 2.0 * precip_random01(l.seed, index, precip_generation(p), 6);
        float a = g_frame.motion.z * rate + phase;
        target.x += g_frame.motion.y * sin(a);
        target.z += g_frame.motion.y * cos(a * 0.77);
    }
    float tau = fall / PRECIP_GRAVITY;
    float k = 1.0 - exp(-l.dt / tau);
    p.velocity += (target - p.velocity) * k;
    float3 inside = wrap_into_volume(p.position, l.centre, l.half);
    float3 moved = inside + p.velocity * l.dt;
    float bottom = l.centre.y - l.half.y;
    if (moved.y < bottom || rain_occluded(occ_frame(), g_occlusion, moved)) {
        g_particles[pc.base + index] = respawn_particle(l, index, precip_generation(p) + 1u, false);
        return;
    }
    p.position = wrap_into_volume(moved, l.centre, l.half);
    g_particles[pc.base + index] = p;
}
