// ocean_fft.slang — one pass of the FFT ocean's 2D inverse FFT (R16.1,
// OceanSimPass): every workgroup transforms one row (or column) of one
// packed spectrum in shared memory, in place in g_spectrum. Radix-2 Stockham
// autosort (Govindaraju et al. 2008, "High Performance Discrete Fourier
// Transforms on Graphics Processors", SC08): no bit reversal, log2 N
// ping-pong stages. Unnormalised, e^{+2 pi i jk / N}, like
// engine::water::inverse_fft_2d. Each element holds two complex numbers,
// transformed together.

import ocean_common;

[[vk::push_constant]] OceanFftGpu pc;

RWStructuredBuffer<float4> g_spectrum; // [cascade][pair][j][i]

static const uint MAX_N = 256u;
groupshared float4 s_line[2][MAX_N];

float4 twiddle_mul(float2 w, float4 v) {
    return float4(w.x * v.x - w.y * v.y, w.x * v.y + w.y * v.x,
                  w.x * v.z - w.y * v.w, w.x * v.w + w.y * v.z);
}

[shader("compute")]
[numthreads(128, 1, 1)]
void compute_main(uint3 group : SV_GroupID, uint3 lid : SV_GroupThreadID) {
    uint n = pc.resolution;
    uint half_n = n / 2u;
    uint line = group.x;
    uint slab = group.y + group.z * 2u; // pair + cascade * 2
    uint base = slab * n * n;
    uint j = lid.x;
    // Element p of this line.
    uint stride = pc.vertical != 0u ? n : 1u;
    uint start = pc.vertical != 0u ? base + line : base + line * n;
    if (j < half_n) {
        s_line[0][j] = g_spectrum[start + j * stride];
        s_line[0][j + half_n] = g_spectrum[start + (j + half_n) * stride];
    }
    uint src = 0u;
    uint ns = 1u;
    for (uint stage = 0u; stage < pc.log2_n; ++stage) {
        GroupMemoryBarrierWithGroupSync();
        if (j < half_n) {
            float4 v0 = s_line[src][j];
            float4 v1 = s_line[src][j + half_n];
            uint k = j % ns;
            float angle = OCEAN_PI * float(k) / float(ns);
            v1 = twiddle_mul(float2(cos(angle), sin(angle)), v1);
            uint d = (j / ns) * ns * 2u + k;
            s_line[1u - src][d] = v0 + v1;
            s_line[1u - src][d + ns] = v0 - v1;
        }
        src = 1u - src;
        ns *= 2u;
    }
    GroupMemoryBarrierWithGroupSync();
    if (j < half_n) {
        g_spectrum[start + j * stride] = s_line[src][j];
        g_spectrum[start + (j + half_n) * stride] = s_line[src][j + half_n];
    }
}
