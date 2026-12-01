// ocean_common.slang — the FFT ocean's shared GPU code (R16.1).
//
// The spectrum functions mirror the CPU reference in
// src/water/ocean_spectrum.cpp operation for operation (Horvath 2015,
// "Empirical directional wave spectra for computer graphics": JONSWAP with
// the TMA depth attenuation and Hasselmann spreading with the swell term), so
// the GPU builds the same h0 bins; scalars that depend only on the sea state
// (peak frequency, alpha, the spreading exponent's slope) arrive precomputed
// from the CPU. Keep the two in sync: tests compare them.

// Mirrors engine::renderer::OceanSpectrumGpu (push constants, 96 bytes).
public struct OceanSpectrumGpu {
    public float4 wind;     // xy unit heading (XZ), z wind speed m/s, w amplitude scale
    public float4 jonswap;  // x peak omega, y alpha, z gamma, w depth m
    public float4 spread;   // x swell 0..1, y Hasselmann exponent above the peak, zw unused
    public float4 patch;    // xyz patch size m per cascade, w frequency quantum (2 pi / repeat)
    public float4 band_max; // xyz upper wavenumber of each cascade's band, w unused
    public uint4  info;     // x resolution N, y seed, z cascade count, w unused
}

// Mirrors engine::renderer::OceanEvolveGpu (push constants, 48 bytes).
public struct OceanEvolveGpu {
    public float4 patch;  // xyz patch size m per cascade, w time fraction tau in [0, 1)
    public uint4  info;   // x resolution N, y cascade count, zw unused
    public float4 unused;
}

// Mirrors engine::renderer::OceanFftGpu (push constants, 16 bytes).
public struct OceanFftGpu {
    public uint resolution; // N (a power of two, <= 256)
    public uint log2_n;
    public uint vertical;   // 0: transform rows (along x), 1: columns (along z)
    public uint cascades;
}

// Mirrors engine::renderer::OceanAssembleGpu (push constants, 32 bytes).
public struct OceanAssembleGpu {
    public float4 foam; // x choppiness lambda, y decay factor exp(-dt / decay), z Jacobian below which crests foam, w reset (1: ignore the old foam)
    public uint4  info; // x resolution N, y cascade count, zw unused
}

public static const float OCEAN_PI = 3.14159265358979;
public static const float OCEAN_G = 9.81;

// pcg3d (Jarzynski & Olano 2020), bit-identical to engine::core::pcg3d.
public uint3 ocean_pcg3d(uint3 v) {
    v = v * 1664525u + 1013904223u;
    v.x += v.y * v.z;
    v.y += v.z * v.x;
    v.z += v.x * v.y;
    v ^= v >> 16u;
    v.x += v.y * v.z;
    v.y += v.z * v.x;
    v.z += v.x * v.y;
    return v;
}

public float ocean_unit(uint h) { return float(h >> 8u) * (1.0 / 16777216.0); }

// engine::water::gaussian_pair: Box-Muller on the bin's hash.
public float2 ocean_gaussian_pair(uint seed, uint c, uint i, uint j, uint cascades) {
    uint3 h = ocean_pcg3d(uint3(i, j, seed * cascades + c));
    float u1 = 1.0 - ocean_unit(h.x);
    float u2 = ocean_unit(h.y);
    float r = sqrt(-2.0 * log(u1));
    float a = 2.0 * OCEAN_PI * u2;
    return float2(r * cos(a), r * sin(a));
}

public float ocean_tma(float omega, float depth) {
    float wh = omega * sqrt(max(depth, 0.01) / OCEAN_G);
    if (wh <= 1.0) return 0.5 * wh * wh;
    if (wh < 2.0) {
        float t = 2.0 - wh;
        return 1.0 - 0.5 * t * t;
    }
    return 1.0;
}

public float ocean_jonswap(OceanSpectrumGpu p, float omega) {
    if (!(omega > 0.0)) return 0.0;
    float wp = p.jonswap.x;
    float sigma = omega <= wp ? 0.07 : 0.09;
    float d = (omega - wp) / (sigma * wp);
    float r = exp(-0.5 * d * d);
    float ratio = wp / omega;
    float ratio2 = ratio * ratio;
    float omega2 = omega * omega;
    float s = p.jonswap.y * OCEAN_G * OCEAN_G / (omega2 * omega2 * omega) *
              exp(-1.25 * ratio2 * ratio2) * pow(max(p.jonswap.z, 1.0), r);
    return s * ocean_tma(omega, p.jonswap.w);
}

public float ocean_log_gamma(float x) {
    float shift = 0.0;
    for (int i = 0; i < 8 && x < 7.0; ++i) {
        shift += log(x);
        x += 1.0;
    }
    float inv = 1.0 / x;
    float inv2 = inv * inv;
    float series = inv * (1.0 / 12.0 - inv2 * (1.0 / 360.0 - inv2 * (1.0 / 1260.0)));
    return (x - 0.5) * log(x) - x + 0.91893853320467274 + series - shift;
}

public float ocean_spread(OceanSpectrumGpu p, float omega, float theta) {
    float wp = p.jonswap.x;
    float ratio = omega / wp;
    float s = omega <= wp ? 6.97 * pow(ratio, 4.06) : 9.77 * pow(ratio, p.spread.y);
    float swell = clamp(p.spread.x, 0.0, 1.0);
    s += 16.0 * tanh(wp / max(omega, 1e-4)) * swell * swell;
    s = clamp(s, 0.01, 200.0);
    float log_q = (2.0 * s - 1.0) * 0.69314718055994531 - 1.1447298858494002 +
                  2.0 * ocean_log_gamma(s + 1.0) - ocean_log_gamma(2.0 * s + 1.0);
    float c = abs(cos(0.5 * theta));
    if (c <= 0.0) return 0.0;
    return exp(log_q + 2.0 * s * log(c));
}

public float ocean_dispersion(float k, float depth) {
    return sqrt(OCEAN_G * k * tanh(min(k * depth, 20.0)));
}

public float ocean_dispersion_derivative(float k, float depth) {
    float kh = min(k * depth, 20.0);
    float th = tanh(kh);
    float omega = sqrt(OCEAN_G * k * th);
    float sech2 = 1.0 - th * th;
    return OCEAN_G * (th + kh * sech2) / (2.0 * max(omega, 1e-6));
}

public float ocean_spectrum_k(OceanSpectrumGpu p, float2 k) {
    float kl = sqrt(k.x * k.x + k.y * k.y);
    if (kl < 1e-6) return 0.0;
    float omega = ocean_dispersion(kl, p.jonswap.w);
    float2 w = p.wind.xy;
    float theta = atan2(w.x * k.y - w.y * k.x, w.x * k.x + w.y * k.y);
    return ocean_jonswap(p, omega) * ocean_spread(p, omega, theta) *
           ocean_dispersion_derivative(kl, p.jonswap.w) / kl;
}

// The signed frequency index of FFT bin i.
public int ocean_signed_index(uint i, uint n) {
    return int(i) - (i >= n / 2u ? int(n) : 0);
}

public float ocean_patch(float4 patch, uint c) {
    return c == 0u ? patch.x : (c == 1u ? patch.y : patch.z);
}

// (P + i Q) for two Hermitian spectra P and Q: one inverse FFT yields p + i q.
public float2 ocean_pack(float2 p, float2 q) {
    return float2(p.x - q.y, p.y + q.x);
}
