// ocean_spectrum.slang — the FFT ocean's initial spectrum h0(k) (R16.1,
// OceanSimPass). One thread per bin and cascade, mirroring
// engine::water::build_cascade_spectrum: the bin's wave vector, its band, the
// directional JONSWAP variance and the hashed Gaussian amplitude (Tessendorf
// 2001, eq. 25). Runs only when the sea state changes.

import ocean_common;

[[vk::push_constant]] OceanSpectrumGpu pc;

// [cascade][row j][column i]: x, y h0 (m), z frequency steps, w 1 in band.
RWStructuredBuffer<float4> g_h0;

[shader("compute")]
[numthreads(8, 8, 1)]
void compute_main(uint3 tid : SV_DispatchThreadID) {
    uint n = pc.info.x;
    uint c = tid.z;
    if (tid.x >= n || tid.y >= n || c >= pc.info.z) return;
    uint i = tid.x;
    uint j = tid.y;
    uint idx = (c * n + j) * n + i;
    int sn = ocean_signed_index(i, n);
    int sm = ocean_signed_index(j, n);
    float patch = ocean_patch(pc.patch, c);
    float dk = 2.0 * OCEAN_PI / patch;
    float2 k = float2(float(sn) * dk, float(sm) * dk);
    float kl = sqrt(k.x * k.x + k.y * k.y);
    float k_min = c == 0u ? 0.0 : (c == 1u ? pc.band_max.x : pc.band_max.y);
    float k_max = c == 0u ? pc.band_max.x : (c == 1u ? pc.band_max.y : pc.band_max.z);
    bool nyquist = sn == -int(n / 2u) || sm == -int(n / 2u);
    if (nyquist || kl < k_min || kl >= k_max || kl <= 0.0) {
        g_h0[idx] = float4(0.0);
        return;
    }
    float amp = sqrt(ocean_spectrum_k(pc, k) * dk * dk) * 0.5 * max(pc.wind.w, 0.0);
    float2 h0 = ocean_gaussian_pair(pc.info.y, c, i, j, pc.info.z) * amp;
    float steps = floor(ocean_dispersion(kl, pc.jonswap.w) / pc.patch.w);
    g_h0[idx] = float4(h0, steps, 1.0);
}
