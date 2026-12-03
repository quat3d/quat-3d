// The ocean's orbital velocity on the CPU reference (ROADMAP R16.3): the
// analytic time derivative of the evolved spectrum matches a central
// difference of the displacement itself, decays with depth per cascade as
// Airy's e^{-k d}, leaves the displacement bit for bit as it was, and the
// prefetcher prepares it ahead like the surface.

#include <algorithm>
#include <cmath>
#include <memory>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/water/ocean_prefetch.hpp"
#include "engine/water/ocean_reference.hpp"

namespace {

namespace w = engine::water;

std::shared_ptr<w::OceanReference> make_reference() {
    w::OceanSurfaceParams p;
    p.spectrum.wind_speed = 11.0F;
    p.spectrum.wind_direction = glm::vec2(0.8F, 0.6F);
    p.spectrum.fetch_m = 120000.0F;
    p.spectrum.seed = 7;
    p.layout.resolution = 64;
    p.layout.patch_m = {200.0F, 40.0F, 8.0F};
    p.choppiness = 0.9F;
    auto ref = std::make_shared<w::OceanReference>();
    EXPECT_TRUE(ref->configure(p));
    return ref;
}

} // namespace

TEST(OceanVelocity, AnalyticDerivativeMatchesACentralDifference) {
    const auto ref = make_reference();
    // Near t = 3 s the float time fraction resolves 2.4e-7 s, so +-2 ms
    // differences are accurate to ~1e-4 (their truncation error is
    // (w dt)^2 / 6 < 2e-4 for the shortest waves here).
    const double t = 3.0;
    const double dt = 2.0e-3;
    for (int c = 0; c < w::k_ocean_cascades; ++c) {
        w::CascadeField now;
        w::CascadeField ahead;
        w::CascadeField behind;
        now.prepare(*ref, c, t, true);
        ahead.prepare(*ref, c, t + dt);
        behind.prepare(*ref, c, t - dt);
        ASSERT_TRUE(now.has_velocity());
        EXPECT_FALSE(ahead.has_velocity());
        float peak = 0.0F;
        float worst = 0.0F;
        for (std::uint32_t j = 0; j < now.resolution(); j += 3) {
            for (std::uint32_t i = 0; i < now.resolution(); i += 5) {
                const glm::vec3 fd = (ahead.texel(i, j) - behind.texel(i, j)) / static_cast<float>(2.0 * dt);
                const glm::vec3 v = now.velocity_texel(i, j);
                peak = std::max(peak, glm::length(v));
                worst = std::max(worst, glm::length(v - fd));
            }
        }
        EXPECT_GT(peak, 0.01F) << "cascade " << c; // the waves move
        EXPECT_LT(worst, 2.0e-3F * peak + 1.0e-4F) << "cascade " << c << " peak " << peak;
    }
}

TEST(OceanVelocity, VelocityLeavesTheDisplacementUntouched) {
    const auto ref = make_reference();
    w::OceanSnapshot plain;
    w::OceanSnapshot with;
    plain.prepare(*ref, 41.25, 3);
    with.prepare(*ref, 41.25, 3, true);
    EXPECT_FALSE(plain.has_velocity());
    EXPECT_TRUE(with.has_velocity());
    for (const glm::vec2 xz : {glm::vec2(0.0F), glm::vec2(13.5F, -7.25F), glm::vec2(-310.0F, 92.0F)}) {
        EXPECT_EQ(plain.height(xz), with.height(xz));
        EXPECT_EQ(plain.displacement(xz), with.displacement(xz));
        // height() is the displacement of the inverted source point.
        EXPECT_EQ(with.height(xz), with.displacement(with.source(xz)).y);
        // Without velocity fields there is no velocity.
        EXPECT_EQ(plain.velocity_at_source(plain.source(xz)), glm::vec3(0.0F));
    }
}

TEST(OceanVelocity, EachCascadeDecaysWithDepthAsAiry) {
    const auto ref = make_reference();
    // Shorter cascades carry larger wavenumbers, so they decay faster.
    const auto spectra = ref->spectra();
    for (std::size_t c = 0; c < spectra.size(); ++c) EXPECT_GT(spectra[c].velocity_k, 0.0F);
    EXPECT_LT(spectra[0].velocity_k, spectra[1].velocity_k);
    EXPECT_LT(spectra[1].velocity_k, spectra[2].velocity_k);
    w::OceanSnapshot snap;
    snap.prepare(*ref, 12.5, 1, true); // one cascade: a single decay factor
    const glm::vec2 x0 = snap.source(glm::vec2(4.0F, 9.0F));
    const glm::vec3 surface = snap.velocity_at_source(x0);
    EXPECT_EQ(snap.velocity_at_source(x0, -2.0F), surface); // no decay above the surface
    const float d = 1.0F / spectra[0].velocity_k; // one e-folding depth
    const glm::vec3 deep = snap.velocity_at_source(x0, d);
    EXPECT_NEAR(glm::length(deep), glm::length(surface) * std::exp(-1.0F), 1e-4F * glm::length(surface) + 1e-7F);
    // Far below, the water is still.
    EXPECT_LT(glm::length(snap.velocity_at_source(x0, 40.0F * d)), 1e-6F);
}

TEST(OceanVelocity, PrefetcherPreparesTheVelocityAhead) {
    const auto ref = make_reference();
    w::OceanPrefetcher prefetch;
    prefetch.request(ref, 2.0, 2, {{glm::vec2(0.0F), 5.0F}}, 2.0F, true);
    w::OceanSnapshot& a = prefetch.acquire(ref, 2.0, 2, true);
    EXPECT_TRUE(a.has_velocity());
    EXPECT_EQ(prefetch.stats().hits, 1U);
    // A surface prepared without velocity is not handed out for a velocity
    // request: prepared again, here.
    prefetch.request(ref, 2.5, 2, {}, 2.0F, false);
    w::OceanSnapshot& b = prefetch.acquire(ref, 2.5, 2, true);
    EXPECT_TRUE(b.has_velocity());
    EXPECT_EQ(prefetch.stats().misses, 1U);
    // The same results as preparing it directly.
    w::OceanSnapshot direct;
    direct.prepare(*ref, 2.5, 2, true);
    const glm::vec2 xz(3.0F, -1.0F);
    EXPECT_EQ(b.velocity_at_source(b.source(xz), 0.5F), direct.velocity_at_source(direct.source(xz), 0.5F));
}
