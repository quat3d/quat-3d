#pragma once

// Deterministic single-precision functions shared bit for bit with the GPU
// (assets/shaders/lib/det_float.slang, operation for operation). The vista
// refinement (vista_synth.cpp, terrain_vista_common.slang) uses them so a GPU
// tile reproduces the CPU reference exactly (#392).
//
// A GPU's built-in sin / cos / pow / sqrt and division are not correctly
// rounded: Vulkan allows sin and cos an absolute error of 2^-11 on [-pi, pi],
// pow the error of exp2(y log2 x), division 2.5 ULP and sqrt that of
// 1 / inversesqrt, and the results differ between drivers. Everything here
// is built from + - *, floor, comparisons and bit casts only, which IEEE-754
// rounds identically everywhere once floating-point contraction is off
// (engine_terrain builds with -ffp-contract=off; the GPU kernels load with
// ShaderLoadOptions::strict_float). On MoltenVK, strict float asks Metal
// for its safe math mode; CI's Metal device gives the CPU's bits (#474), and
// the vista's runtime guard falls back to the CPU on any device that does
// not. The
// results are not correctly rounded, only identical. Measured against
// double-precision libm (#425 review, 20 M inputs): sin / cos within 7.7e-8
// absolute on [-20, 20] (up to 14 ULP near their zeros), pow01 within 7.3e-8
// absolute (up to 55 ULP on tiny results), rcp within 1.5 ULP, rsqrt within
// 2.2 ULP.
//
// Sources (docs/reading/README.md):
// - sin / cos: Cody & Waite's range reduction by pi/2 with the constant split
//   in three ("Software Manual for the Elementary Functions", 1980), then the
//   single-precision minimax kernels of Moshier's Cephes library (sinf.c,
//   cosf.c; "Methods and Programs for Mathematical Functions", 1989).
// - pow01: exp(e ln x) from Cephes logf.c and expf.c (frexp / ldexp as bit
//   operations).
// - rcp / rsqrt: a bit-pattern seed (Lomont, "Fast Inverse Square Root",
//   2003, for rsqrt; the same idea for the reciprocal) refined by a fixed
//   number of Newton-Raphson steps.
//
// Inputs are meant to be normal floats: the GPU may flush subnormals to zero,
// so sincos treats a subnormal argument as 0 on both sides.

namespace engine::terrain::detf {

// sin(x) and cos(x) for |x| below about 1e4 (one range reduction).
void sincos(float x, float& s, float& c);
// x^e for x in [0, 1] and e >= 0 (0 stays 0, as pow(0, e) for e > 0).
[[nodiscard]] float pow01(float x, float e);
// pow01(x, e) and pow01(x, e - 1) for e >= 1, sharing ln x: the same bits as
// the two calls.
void pow01_pair(float x, float e, float& x_e, float& x_e1);
// 1 / x for a positive normal x.
[[nodiscard]] float rcp(float x);
// 1 / sqrt(x) for a positive normal x.
[[nodiscard]] float rsqrt(float x);
// smoothstep(e0, e1, x) with the division as rcp (e1 > e0).
[[nodiscard]] float smoothstep(float e0, float e1, float x);

} // namespace engine::terrain::detf
