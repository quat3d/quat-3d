// Clouds by night (#343): with the sun and the moon below the horizon, the
// only light is the natural night-sky floor (stars, airglow, zodiacal
// light), a uniform dome in the sky-view LUT. The clouds scatter it like any
// sky light: their texels are lit, a fair fraction of the dome's radiance,
// not black holes in the starry sky. The ambient crosses the column above
// a sample with the two-stream diffuse transmittance (lib/clouds.slang
// cloud_two_stream_transmittance, #341); Wrenninge's octaves, whose
// smallest depth scale is 1/4, let almost nothing through a thick cloud's
// column, and its interior rendered black (#343).

#include <cstdint>
#include <cstdio>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/renderer/atmosphere_pass.hpp"
#include "engine/renderer/photometry.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/volumetrics_harness.hpp"

namespace {

namespace r = engine::renderer;

TEST(GpuCloudNight, TheNightSkyLightsTheClouds) {
    QUAT_REQUIRE_GPU(g);
    quat::test::VolumetricsScene s;
    s.extent = {480, 270};
    s.clouds.coverage = 0.45F;
    s.clouds.type = 0.95F;
    s.clouds.cirrus_coverage = 0.0F;
    s.camera = {-650.0F, 300.0F, 300.0F};
    s.target = {-150.0F, 520.0F, -500.0F};
    s.sun_to = glm::normalize(glm::vec3(0.3F, -0.3F, 0.9F)); // ~17 degrees down
    s.sky_lights.sun_irradiance = 1.0F;
    s.sky_lights.moon_irradiance = 0.0F;
    s.sky_lights.night_irradiance =
        r::photometry::k_night_sky_floor_lux / r::photometry::k_sun_reference_lux;
    // The night floor is ~1e-8 of the sun: stored pre-exposed, as the frame
    // loop does at night, so it does not underflow the RGBA16F targets.
    const double dome = s.sky_lights.night_irradiance / 3.14159265358979; // L = E / pi
    s.pre_exposure = static_cast<float>(1.0 / dome);
    auto h = quat::test::VolumetricsHarness::create(*g);
    ASSERT_OK(h);
    quat::test::HostImage last;
    for (std::uint64_t f = 0; f < 8; ++f) {
        auto out = (*h)->render(s, f, 0.0F);
        ASSERT_OK(out);
        last = out->clouds;
    }
    glm::dvec3 sum(0.0);
    std::size_t n = 0;
    for (std::uint32_t y = 0; y < last.extent.height; ++y) {
        for (std::uint32_t x = 0; x < last.extent.width; ++x) {
            const glm::vec4 c = last.rgba16f(x, y);
            if (c.a >= 0.5F) continue;
            sum += glm::dvec3(c);
            ++n;
        }
    }
    ASSERT_GT(n, last.extent.width * last.extent.height / 20U) << "no clouds in view";
    // In units of the dome's radiance (the pre-exposure).
    const glm::dvec3 mean = sum / static_cast<double>(n);
    const double ratio = (mean.r + mean.g + mean.b) / 3.0;
    std::printf("[cloud night] cloud texels %zu, mean %.3e %.3e %.3e = %.3f x the dome\n", n,
                mean.r, mean.g, mean.b, ratio);
    // Master 0.15 (through its single probe's noise); 0.009 through the
    // column's mean depth with the octave sum; the two-stream diffusion
    // (#341) restores the light a cloud passes.
    EXPECT_GT(ratio, 0.15) << "clouds under the night sky render black";
}

} // namespace
