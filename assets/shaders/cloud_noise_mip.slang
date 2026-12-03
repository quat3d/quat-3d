// cloud_noise_mip.slang — one mip level of the clouds' detail volume
// (ROADMAP R13.4, CloudNoisePass). Each texel of level n + 1 is the mean of
// the 2x2x2 texels of level n it covers: an exact box filter, since every
// level of the power-of-two, tileable volume halves its edge. The march
// samples the detail at the level its footprint covers (cloud_detail_lod in
// lib/clouds.slang), so distant erosion is the filtered noise instead of an
// aliased point sample. CPU twin: cloud_noise::downsample_volume.
//
// In integers, through the RGBA16 UINT views of both levels: the mean of the
// eight UNORM16 values is (sum + 4) >> 3, the nearest step with ties up. A
// float path would leave its result to the device twice: the UNORM -> float
// load need not be exact, and the float -> UNORM store may round to either
// neighbour of any non-integer (#450).

struct MipPush {
    uint size; // edge of the destination level in texels
    uint pad0;
    uint pad1;
    uint pad2;
}
[[vk::push_constant]] MipPush pc;

Texture3D<uint4>                     g_src; // level n (a single-level integer view)
[format("rgba16ui")] RWTexture3D<uint4> g_dst; // level n + 1

[shader("compute")]
[numthreads(4, 4, 4)]
void compute_main(uint3 tid : SV_DispatchThreadID) {
    if (any(tid >= uint3(pc.size))) return;
    int3   s = int3(tid) * 2;
    uint4 sum = uint4(0u, 0u, 0u, 0u);
    for (int i = 0; i < 8; ++i) {
        int3 o = int3(i & 1, (i >> 1) & 1, (i >> 2) & 1);
        sum += g_src.Load(int4(s + o, 0));
    }
    g_dst[tid] = (sum + 4u) >> 3u;
}
