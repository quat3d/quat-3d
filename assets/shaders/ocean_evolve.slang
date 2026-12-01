// ocean_evolve.slang — the FFT ocean's spectrum at time t (R16.1,
// OceanSimPass), mirroring CascadeField::prepare in
// src/water/ocean_reference.cpp:
//
//   h(k, t) = h0(k) e^{-i w t} + conj(h0(-k)) e^{i w t}   (Tessendorf eq. 26,
//                                                         waves travel along k)
//
// with w t = 2 pi fract(steps(k) tau), and the derived spectra packed two per
// complex number for the inverse FFTs (each pair of Hermitian spectra gives
// two real fields):
//
//   pair 0:  h + i Dx            Dz + i dh/dx
//   pair 1:  dh/dz + i dDx/dx    dDz/dz + i dDx/dz
//
// D = i k_hat h is the choppy displacement (Tessendorf eq. 29, Gerstner-signed);
// the slopes are i k h and the displacement derivatives -(k_a k_b / k) h.

import ocean_common;

[[vk::push_constant]] OceanEvolveGpu pc;

StructuredBuffer<float4>   g_h0;       // ocean_spectrum.slang's output
RWStructuredBuffer<float4> g_spectrum; // [cascade][pair][j][i]: two complex numbers

[shader("compute")]
[numthreads(8, 8, 1)]
void compute_main(uint3 tid : SV_DispatchThreadID) {
    uint n = pc.info.x;
    uint c = tid.z;
    if (tid.x >= n || tid.y >= n || c >= pc.info.y) return;
    uint i = tid.x;
    uint j = tid.y;
    uint plane = n * n;
    uint idx = j * n + i;
    uint mirror = ((n - j) % n) * n + ((n - i) % n);
    float4 b0 = g_h0[c * plane + idx];
    float4 bm = g_h0[c * plane + mirror];
    uint out0 = (c * 2u) * plane + idx;
    uint out1 = (c * 2u + 1u) * plane + idx;
    if (b0.w == 0.0) {
        g_spectrum[out0] = float4(0.0);
        g_spectrum[out1] = float4(0.0);
        return;
    }
    float cycles = b0.z * pc.patch.w;
    float phase = 2.0 * OCEAN_PI * (cycles - floor(cycles));
    float cp = cos(phase);
    float sp = -sin(phase);
    float hr = b0.x * cp - b0.y * sp + bm.x * cp - bm.y * sp;
    float hi = b0.x * sp + b0.y * cp - bm.x * sp - bm.y * cp;
    float dk = 2.0 * OCEAN_PI / ocean_patch(pc.patch, c);
    float kx = float(ocean_signed_index(i, n)) * dk;
    float kz = float(ocean_signed_index(j, n)) * dk;
    float kl = sqrt(kx * kx + kz * kz);
    float inv_k = 1.0 / kl;
    float2 h = float2(hr, hi);
    // D = i k_hat h.
    float2 dx = float2(-kx * inv_k * hi, kx * inv_k * hr);
    float2 dz = float2(-kz * inv_k * hi, kz * inv_k * hr);
    // Slopes i k h; displacement derivatives -(k_a k_b / k) h.
    float2 sx = float2(-kx * hi, kx * hr);
    float2 sz = float2(-kz * hi, kz * hr);
    float2 dxdx = -(kx * kx * inv_k) * h;
    float2 dzdz = -(kz * kz * inv_k) * h;
    float2 dxdz = -(kx * kz * inv_k) * h;
    g_spectrum[out0] = float4(ocean_pack(h, dx), ocean_pack(dz, sx));
    g_spectrum[out1] = float4(ocean_pack(sz, dxdx), ocean_pack(dzdz, dxdz));
}
