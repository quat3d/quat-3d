// The FFT ocean's CPU reference is bit-identical on every platform (R16.1):
// buoyancy feeds physics and, later, networking, so the spectrum and the
// heights hash to golden values computed on Linux / clang; CI checks them on
// Windows (MSVC) and macOS (Apple clang, arm64). The reference uses only
// IEEE-exact arithmetic, the deterministic fdlibm kernels of
// src/geometry/det_math.hpp, and no FP contraction. Also: how much of the sea
// buoyancy leaves out with its default physics_cascades = 2.

#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <optional>

#include <gtest/gtest.h>

#include "engine/scene/ocean.hpp"
#include "engine/water/ocean_reference.hpp"
#include "engine/water/ocean_spectrum.hpp"

namespace w = engine::water;

namespace {

struct Fnv {
    std::uint64_t h = 14695981039346656037ULL;
    void feed(float v) {
        const auto bits = std::bit_cast<std::uint32_t>(v);
        for (int k = 0; k < 4; ++k) h = (h ^ ((bits >> (8 * k)) & 0xFFU)) * 1099511628211ULL;
    }
};

w::OceanSurfaceParams sea() {
    w::OceanSurfaceParams p;
    p.spectrum.wind_speed = 11.5F;
    p.spectrum.wind_direction = glm::vec2(0.6F, 0.8F);
    p.spectrum.fetch_m = 150000.0F;
    p.spectrum.depth_m = 40.0F; // shallow enough for the TMA term to act
    p.spectrum.swell = 0.4F;
    p.spectrum.seed = 3;
    p.layout.resolution = 64;
    p.layout.patch_m = {200.0F, 40.0F, 8.0F};
    p.choppiness = 1.1F;
    return p;
}

} // namespace

// Spot values first, so a platform that differs names the first value it
// gets wrong (a hash alone would only say "something differs").
struct SpectrumBin {
    int c;
    std::uint32_t idx;
    std::uint32_t re;
    std::uint32_t im;
};
constexpr SpectrumBin k_bins[] = {
    {0, 1, 0x3b22c300U, 0x3c135003U},    {0, 773, 0x3be3c3a9U, 0x3c19cef8U},
    {0, 1799, 0x3a296195U, 0xba0ec898U}, {0, 3320, 0xb68c40b3U, 0x35d70954U},
    {1, 6, 0x399a8a0fU, 0x3bc61e4bU},    {1, 814, 0x3929b80dU, 0xb91f1b24U},
    {1, 1847, 0x393caee0U, 0xb92cf5b3U}, {1, 3289, 0xb72b4d35U, 0x390730ecU},
    {2, 6, 0x3ab029a1U, 0x3ac0f318U},    {2, 859, 0xb85a93e8U, 0xb7fcae6eU},
    {2, 1973, 0x37a529fbU, 0x37306ecbU}, {2, 3244, 0x371dfc47U, 0xb801d2bbU},
};
struct HeightSample {
    double t;
    int i;
    std::uint32_t bits;
};
constexpr HeightSample k_heights[] = {
    {13.3, 0, 0x3f6a5472U},          {13.3, 1, 0x3fa24e24U},          {13.3, 2, 0x3fa7361aU},
    {13.3, 3, 0xbf3e7cb6U},          {1.0e6 + 0.125, 0, 0xbd34cd01U}, {1.0e6 + 0.125, 1, 0xbecb9e05U},
    {1.0e6 + 0.125, 2, 0xbd878e1eU}, {1.0e6 + 0.125, 3, 0x3e627268U},
};

// OceanGolden.SceneWindHeadingIsBitIdentical: cos / sin of 35 degrees and
// the spectrum + heights hash.
constexpr std::uint32_t k_heading_x = 0x3f51b3f3U;
constexpr std::uint32_t k_heading_y = 0x3f12d5e8U;
constexpr std::uint64_t k_scene_golden = 0x9a0fa7efd527765cULL;

// Probe points with exactly representable products: the test itself builds
// with FP contraction (arm64 clang fuses a * b - c), and an exact product
// rounds the same fused or not.
glm::vec2 probe(int i) {
    return {static_cast<float>(i) * 17.25F - 200.0F, static_cast<float>(i * i) * 0.875F - 77.0F};
}

TEST(OceanGolden, SpotValuesAreBitIdentical) {
    w::OceanReference ref;
    ASSERT_TRUE(ref.configure(sea()));
    for (const SpectrumBin& b : k_bins) {
        const glm::vec2 h = ref.spectra()[static_cast<std::size_t>(b.c)].h0[b.idx];
        ASSERT_EQ(std::bit_cast<std::uint32_t>(h.x), b.re)
            << "first difference: cascade " << b.c << " bin " << b.idx << " re = " << h.x;
        ASSERT_EQ(std::bit_cast<std::uint32_t>(h.y), b.im)
            << "first difference: cascade " << b.c << " bin " << b.idx << " im = " << h.y;
    }
    w::OceanSnapshot snap;
    for (const HeightSample& s : k_heights) {
        snap.prepare(ref, s.t, w::k_ocean_cascades);
        const float h = snap.height(probe(s.i));
        ASSERT_EQ(std::bit_cast<std::uint32_t>(h), s.bits)
            << "first difference: height at t = " << s.t << ", probe " << s.i << " = " << h;
    }
}

TEST(OceanGolden, SpectrumIsBitIdentical) {
    w::OceanReference ref;
    ASSERT_TRUE(ref.configure(sea()));
    Fnv f;
    for (const auto& c : ref.spectra()) {
        for (const glm::vec2 h : c.h0) {
            f.feed(h.x);
            f.feed(h.y);
        }
        for (const float s : c.omega_steps) f.feed(s);
    }
    std::printf("[ocean] spectrum golden 0x%016llx\n", static_cast<unsigned long long>(f.h));
    EXPECT_EQ(f.h, 0xf6b9b86b8f91fdd4ULL) << std::hex << "actual 0x" << f.h;
}

TEST(OceanGolden, HeightsAreBitIdentical) {
    w::OceanReference ref;
    ASSERT_TRUE(ref.configure(sea()));
    Fnv f;
    w::OceanSnapshot snap;
    for (const double t : {0.0, 13.3, 250.75, 1.0e6 + 0.125}) {
        snap.prepare(ref, t, w::k_ocean_cascades);
        for (int i = 0; i < 25; ++i) {
            const glm::vec2 xz = probe(i);
            f.feed(snap.height(xz));
            const glm::vec3 d = snap.displacement(xz);
            f.feed(d.x);
            f.feed(d.y);
            f.feed(d.z);
        }
    }
    std::printf("[ocean] heights golden 0x%016llx\n", static_cast<unsigned long long>(f.h));
    EXPECT_EQ(f.h, 0xa46bb5d342ae88a1ULL) << std::hex << "actual 0x" << f.h;
}

// The whole path a scene takes (review of #282): its Ocean component's
// heading in degrees through ocean_surface() (det_math's sincos, not libm)
// into the spectrum. The heading's bits are checked first, so a platform
// whose sincos differs names it.
TEST(OceanGolden, SceneWindHeadingIsBitIdentical) {
    engine::scene::Ocean o;
    o.wind_from_weather = false;
    o.wind_speed = 11.5F;
    o.wind_dir_deg = 35.0F;
    o.fetch_km = 150.0F;
    o.depth_m = 40.0F;
    o.swell = 0.4F;
    o.seed = 3;
    o.resolution = 64;
    o.cascade_m = {200.0F, 40.0F, 8.0F};
    o.choppiness = 1.1F;
    const w::OceanSurfaceParams p = engine::scene::ocean_surface(o, std::nullopt);
    ASSERT_EQ(std::bit_cast<std::uint32_t>(p.spectrum.wind_direction.x), k_heading_x)
        << "first difference: heading x = " << p.spectrum.wind_direction.x;
    ASSERT_EQ(std::bit_cast<std::uint32_t>(p.spectrum.wind_direction.y), k_heading_y)
        << "first difference: heading y = " << p.spectrum.wind_direction.y;
    w::OceanReference ref;
    ASSERT_TRUE(ref.configure(p));
    Fnv f;
    for (const auto& c : ref.spectra()) {
        for (const glm::vec2 h : c.h0) {
            f.feed(h.x);
            f.feed(h.y);
        }
    }
    w::OceanSnapshot snap;
    snap.prepare(ref, 41.5, w::k_ocean_cascades);
    for (int i = 0; i < 25; ++i) f.feed(snap.height(probe(i)));
    std::printf("[ocean] scene heading golden 0x%016llx (heading 0x%08x 0x%08x)\n",
                static_cast<unsigned long long>(f.h),
                std::bit_cast<std::uint32_t>(p.spectrum.wind_direction.x),
                std::bit_cast<std::uint32_t>(p.spectrum.wind_direction.y));
    EXPECT_EQ(f.h, k_scene_golden) << std::hex << "actual 0x" << f.h;
}

TEST(OceanGolden, BuoyancyCascadesLeaveOutCentimetreWaves) {
    // The default layout's third cascade holds the waves shorter than about
    // 2.5 m: Hs of 8-10 cm whatever the wind, 0.07 % of the total Hs at
    // 10 m/s (4 % in a calm 3 m/s sea, where it matters least).
    for (const float wind : {5.0F, 10.0F, 20.0F, 30.0F}) {
        w::OceanSurfaceParams p;
        p.spectrum.wind_speed = wind;
        w::OceanReference ref;
        ASSERT_TRUE(ref.configure(p));
        double v[w::k_ocean_cascades] = {};
        for (int c = 0; c < w::k_ocean_cascades; ++c) {
            for (const glm::vec2 h : ref.spectra()[static_cast<std::size_t>(c)].h0) {
                v[c] += 2.0 * (static_cast<double>(h.x) * h.x + static_cast<double>(h.y) * h.y);
            }
        }
        const double total = v[0] + v[1] + v[2];
        const double hs_loss = 1.0 - std::sqrt((v[0] + v[1]) / total);
        std::printf("[ocean] %4.1f m/s: left-out cascade Hs %.3f m, total Hs loss %.3f %%\n", wind,
                    4.0 * std::sqrt(v[2]), 100.0 * hs_loss);
        EXPECT_LT(4.0 * std::sqrt(v[2]), 0.15);
        EXPECT_LT(hs_loss, wind >= 10.0F ? 0.002 : 0.01);
    }
}
