// cloud_noise_bake.slang — bakes the clouds' 3D noise volumes (ROADMAP R13.4,
// CloudNoisePass). One thread per texel, evaluated at the texel centre:
// volume 0 is the 128³ base (Perlin-Worley + Worley fBm), volume 1 the 32³
// detail (Worley fBm); see lib/cloud_noise.slang. Run once at startup.

import cloud_noise;

struct BakePush {
    uint  volume;   // 0 base, 1 detail
    uint  size;     // edge in texels, a power of two
    float inv_size; // 1 / size, exact for a power of two
    uint  pad0;
}
[[vk::push_constant]] BakePush pc;

// The RGBA16 UNORM volume through its integer view (lib/cloud_noise.slang
// unorm16_bits).
[format("rgba16ui")] RWTexture3D<uint4> g_volume;

[shader("compute")]
[numthreads(4, 4, 4)]
void compute_main(uint3 tid : SV_DispatchThreadID) {
    if (any(tid >= uint3(pc.size))) return;
    // A multiply by the exact reciprocal, not a division (which Vulkan lets
    // differ by 2.5 ULP): tid + 0.5 and the product by 2^-n are exact, so
    // every device evaluates the noise at the CPU's uvw (#450).
    float3 uvw = (float3(tid) + 0.5) * pc.inv_size;
    float4 v = pc.volume == 0u ? cloud_base_noise(uvw) : cloud_detail_noise(uvw);
    g_volume[tid] = unorm16_bits(v);
}
