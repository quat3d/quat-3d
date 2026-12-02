// cloud_noise_mip.slang — one mip level of the clouds' detail volume
// (ROADMAP R13.4, CloudNoisePass). Each texel of level n + 1 is the mean of
// the 2x2x2 texels of level n it covers: an exact box filter, since every
// level of the power-of-two, tileable volume halves its edge. The march
// samples the detail at the level its footprint covers (cloud_detail_lod in
// lib/clouds.slang), so distant erosion is the filtered noise instead of an
// aliased point sample. CPU twin: cloud_noise::downsample_volume.

struct MipPush {
    uint size; // edge of the destination level in texels
    uint pad0;
    uint pad1;
    uint pad2;
}
[[vk::push_constant]] MipPush pc;

Texture3D                        g_src; // level n (a single-level view)
[format("rgba16")] RWTexture3D<float4> g_dst; // level n + 1

[shader("compute")]
[numthreads(4, 4, 4)]
void compute_main(uint3 tid : SV_DispatchThreadID) {
    if (any(tid >= uint3(pc.size))) return;
    int3   s = int3(tid) * 2;
    float4 sum = float4(0.0, 0.0, 0.0, 0.0);
    for (int i = 0; i < 8; ++i) {
        int3 o = int3(i & 1, (i >> 1) & 1, (i >> 2) & 1);
        sum += g_src.Load(int4(s + o, 0));
    }
    g_dst[tid] = sum * 0.125;
}
