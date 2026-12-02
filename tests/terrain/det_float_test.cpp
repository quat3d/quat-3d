// Deterministic float functions (terrain/det_float.hpp, #392): accurate to a
// few ULP, exact where the vista relies on it, and the same bits on every
// platform. The GPU mirror (det_float.slang) is held to these bits by
// GpuTerrainVista.TilesTrackTheCpuReferenceOnTheSameWorld.

#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <initializer_list>

#include <gtest/gtest.h>

#include "terrain/det_float.hpp"

namespace {

namespace detf = engine::terrain::detf;

constexpr double k_flt_epsilon = 1.1920928955078125e-7; // 2^-23

[[nodiscard]] std::uint64_t fnv_step(std::uint64_t h, float f) {
    std::uint32_t bits = 0;
    std::memcpy(&bits, &f, sizeof bits);
    for (int b = 0; b < 4; ++b) {
        h ^= (bits >> (8 * b)) & 0xFFU;
        h *= 1099511628211ULL;
    }
    return h;
}

} // namespace

// The gully phases stay within a few turns; Vulkan's built-in sin and cos
// may be 2^-11 off there, these are within one float step of 1.
TEST(DetFloat, SinCosAreAccurate) {
    double worst = 0.0;
    for (int i = -200000; i <= 200000; ++i) {
        const float x = static_cast<float>(i) * 1e-4F;
        float s = 0.0F;
        float c = 0.0F;
        detf::sincos(x, s, c);
        worst = std::max(worst, std::abs(static_cast<double>(s) - std::sin(static_cast<double>(x))));
        worst = std::max(worst, std::abs(static_cast<double>(c) - std::cos(static_cast<double>(x))));
    }
    EXPECT_LT(worst, k_flt_epsilon);
    float s = 1.0F;
    float c = 0.0F;
    detf::sincos(0.0F, s, c);
    EXPECT_EQ(s, 0.0F);
    EXPECT_EQ(c, 1.0F);
}

// Ridge sharpening raises s in [0, 1] to e in [1, 4] (and e - 1).
TEST(DetFloat, Pow01IsAccurateAndExactAtTheEnds) {
    double worst = 0.0;
    for (int i = 1; i <= 100000; ++i) {
        const float x = static_cast<float>(i) * 1e-5F;
        for (const float e : {0.5F, 1.0F, 1.37F, 2.0F, 3.0F, 4.0F}) {
            const double want = std::pow(static_cast<double>(x), static_cast<double>(e));
            worst = std::max(worst, std::abs(detf::pow01(x, e) - want));
        }
    }
    EXPECT_LT(worst, k_flt_epsilon);
    EXPECT_EQ(detf::pow01(0.0F, 2.5F), 0.0F);
    EXPECT_EQ(detf::pow01(1.0F, 2.5F), 1.0F);
    EXPECT_EQ(detf::pow01(0.3F, 0.0F), 1.0F);
    EXPECT_EQ(detf::pow01(0.5F, 2.0F), 0.25F);
}

// The vista's ridge takes s^e and s^(e - 1) from one ln s (pow01_pair): the
// same bits as the two calls, so sharing it changed no height.
TEST(DetFloat, Pow01PairEqualsTheTwoCalls) {
    for (int i = 0; i <= 2000; ++i) {
        const float x = static_cast<float>(i) * 0.0005F;
        for (const float e : {1.0F, 1.37F, 2.0F, 3.25F, 4.0F}) {
            float x_e = -1.0F;
            float x_e1 = -1.0F;
            detf::pow01_pair(x, e, x_e, x_e1);
            EXPECT_EQ(std::bit_cast<std::uint32_t>(x_e), std::bit_cast<std::uint32_t>(detf::pow01(x, e)))
                << x << " ^ " << e;
            EXPECT_EQ(std::bit_cast<std::uint32_t>(x_e1),
                      std::bit_cast<std::uint32_t>(detf::pow01(x, e - 1.0F)))
                << x << " ^ " << e << " - 1";
        }
    }
}

TEST(DetFloat, ReciprocalsAreWithinAFewUlp) {
    double rcp = 0.0;
    double rsqrt = 0.0;
    for (int i = 0; i < 200000; ++i) {
        const float x = std::ldexp(1.0F + static_cast<float>(i) / 200000.0F, (i % 60) - 30);
        rcp = std::max(rcp, std::abs(detf::rcp(x) * static_cast<double>(x) - 1.0));
        rsqrt = std::max(rsqrt,
                         std::abs(detf::rsqrt(x) * std::sqrt(static_cast<double>(x)) - 1.0));
    }
    EXPECT_LT(rcp, 2.0 * k_flt_epsilon);
    EXPECT_LT(rsqrt, 2.0 * k_flt_epsilon);
    EXPECT_FLOAT_EQ(detf::smoothstep(0.08F, 0.6F, 0.34F), 0.5F);
    EXPECT_EQ(detf::smoothstep(0.08F, 0.6F, 0.0F), 0.0F);
    EXPECT_EQ(detf::smoothstep(0.08F, 0.6F, 1.0F), 1.0F);
}

// The same bits on the Linux, macOS and Windows CI (only + - *, floor and
// bit casts, engine_terrain without contraction): CPU vista tiles are then
// the same everywhere, as the GPU's are. A change to det_float changes these
// on purpose; update them then, and det_float.slang with it.
TEST(DetFloat, GoldenBitsMatchOnEveryPlatform) {
    std::uint64_t h = 1469598103934665603ULL;
    for (int i = 0; i < 4000; ++i) {
        float s = 0.0F;
        float c = 0.0F;
        // One multiply per input: a multiply-add here could be fused in
        // this file (built with the default contraction) on arm64.
        detf::sincos(static_cast<float>(i - 2000) * 0.01F, s, c);
        h = fnv_step(fnv_step(h, s), c);
    }
    for (int i = 0; i <= 1000; ++i) {
        for (const float e : {1.37F, 2.0F, 3.2F}) {
            h = fnv_step(h, detf::pow01(static_cast<float>(i) * 0.001F, e));
        }
    }
    for (int i = 0; i < 1000; ++i) {
        const float x = static_cast<float>(i + 1) * 0.0017F;
        h = fnv_step(fnv_step(h, detf::rcp(x)), detf::rsqrt(x));
    }
    EXPECT_EQ(h, 0xda4ca08f882213c4ULL);
}
