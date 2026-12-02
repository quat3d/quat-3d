// Deterministic single-precision functions; see det_float.hpp. Each one is
// mirrored operation for operation by assets/shaders/lib/det_float.slang:
// change both together. The constants are the float values of the cited
// coefficients, written with nine significant digits so that every compiler
// reads the same bits.

#include "det_float.hpp"

#include <algorithm>
#include <bit>
#include <cfloat>
#include <cmath>
#include <cstdint>

// Every float operation must round to float, as the GPU's: no x87-style
// evaluation in a wider type (the targets are SSE2 x86-64 and arm64).
static_assert(FLT_EVAL_METHOD == 0, "det_float needs float arithmetic evaluated in float");

namespace engine::terrain::detf {

namespace {

constexpr float k_min_normal = 1.17549435e-38F; // FLT_MIN

[[nodiscard]] float from_bits(std::uint32_t u) { return std::bit_cast<float>(u); }
[[nodiscard]] std::uint32_t to_bits(float f) { return std::bit_cast<std::uint32_t>(f); }

// ln x for a positive normal x (Cephes logf.c): x = m 2^e with m in
// [sqrt(1/2), sqrt(2)), ln(m) from a degree-9 polynomial in m - 1, and
// ln 2 split as 0.693359375 - 2.12194440e-4 so e ln 2 adds exactly.
[[nodiscard]] float log_normal(float x) {
    const std::uint32_t bits = to_bits(x);
    int e = static_cast<int>((bits >> 23U) & 0xffU) - 126;
    float m = from_bits((bits & 0x007fffffU) | 0x3f000000U); // [0.5, 1)
    if (m < 0.707106769F) {
        e -= 1;
        m = m + m - 1.0F;
    } else {
        m = m - 1.0F;
    }
    const float z = m * m;
    float y = ((((((((0.0703768358F * m - 0.115146101F) * m + 0.116769984F) * m - 0.12420141F) *
                       m +
                   0.142493233F) *
                      m -
                  0.166680574F) *
                     m +
                 0.200007141F) *
                    m -
                0.24999994F) *
                   m +
               0.333333313F) *
              m * z;
    const float fe = static_cast<float>(e);
    y = y + -0.000212194442F * fe;
    y = y + -0.5F * z;
    float r = m + y;
    r = r + 0.693359375F * fe;
    return r;
}

// e^y for y <= 0 (Cephes expf.c): y = n ln 2 + x with |x| <= ln 2 / 2,
// e^x from a degree-7 polynomial, 2^n from its exponent bits. 0 below -87,
// where the result would be subnormal (which the GPU may flush).
[[nodiscard]] float exp_nonpositive(float y) {
    if (y < -87.0F) return 0.0F;
    const float z = std::floor(1.44269502F * y + 0.5F);
    float x = y - z * 0.693359375F;
    x = x - z * -0.000212194442F;
    const int n = static_cast<int>(z);
    const float xx = x * x;
    const float p = (((((0.000198756912F * x + 0.00139819994F) * x + 0.00833345205F) * x +
                       0.0416657962F) *
                          x +
                      0.166666657F) *
                         x +
                     0.5F) *
                        xx +
                    x + 1.0F;
    return p * from_bits(static_cast<std::uint32_t>(n + 127) << 23U);
}

} // namespace

void sincos(float x, float& s, float& c) {
    if (std::abs(x) < k_min_normal) x = 0.0F;
    // x = j pi/2 + r, |r| <= pi/4; pi/2 in three parts, the first two with
    // few enough bits that j times them is exact.
    const float j = std::floor(x * 0.636619747F + 0.5F);
    const float r = ((x - j * 1.5703125F) - j * 0.000483751297F) - j * 7.54979013e-08F;
    const float z = r * r;
    const float sr = ((-0.000195152956F * z + 0.00833216123F) * z - 0.166666552F) * z * r + r;
    const float cr =
        ((2.44331568e-05F * z - 0.00138873165F) * z + 0.0416666456F) * z * z - 0.5F * z + 1.0F;
    switch (static_cast<int>(j) & 3) {
    case 0: s = sr; c = cr; break;
    case 1: s = cr; c = -sr; break;
    case 2: s = -sr; c = -cr; break;
    default: s = -cr; c = sr; break;
    }
}

float pow01(float x, float e) {
    if (!(x >= k_min_normal)) return 0.0F;
    const float y = e * log_normal(x);
    return exp_nonpositive(y);
}

void pow01_pair(float x, float e, float& x_e, float& x_e1) {
    if (!(x >= k_min_normal)) {
        x_e = 0.0F;
        x_e1 = 0.0F;
        return;
    }
    const float ln_x = log_normal(x);
    x_e = exp_nonpositive(e * ln_x);
    x_e1 = exp_nonpositive((e - 1.0F) * ln_x);
}

float rcp(float x) {
    float y = from_bits(0x7ef311c3U - to_bits(x));
    y = y * (2.0F - x * y);
    y = y * (2.0F - x * y);
    y = y * (2.0F - x * y);
    y = y * (2.0F - x * y);
    return y;
}

float rsqrt(float x) {
    const float h = 0.5F * x;
    float y = from_bits(0x5f375a86U - (to_bits(x) >> 1U));
    y = y * (1.5F - h * y * y);
    y = y * (1.5F - h * y * y);
    y = y * (1.5F - h * y * y);
    return y;
}

float smoothstep(float e0, float e1, float x) {
    const float t = std::clamp((x - e0) * rcp(e1 - e0), 0.0F, 1.0F);
    return t * t * (3.0F - 2.0F * t);
}

} // namespace engine::terrain::detf
