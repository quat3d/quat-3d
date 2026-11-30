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

#include <gtest/gtest.h>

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
            const glm::vec2 xz(static_cast<float>(i) * 17.3F - 200.0F, static_cast<float>(i * i) * 0.9F - 77.0F);
            f.feed(snap.height(xz));
            const glm::vec3 d = snap.displacement(xz);
            f.feed(d.x);
            f.feed(d.y);
            f.feed(d.z);
        }
    }
    std::printf("[ocean] heights golden 0x%016llx\n", static_cast<unsigned long long>(f.h));
    EXPECT_EQ(f.h, 0x8920e6e59268382eULL) << std::hex << "actual 0x" << f.h;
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
