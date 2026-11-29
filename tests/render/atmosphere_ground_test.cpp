// The planet surface below the horizon (R22.2.1, issues #98 and #13): a
// Lambertian ground lit by the transmitted Sun / Moon and the sky irradiance
// LUT, seen through the sky-view LUT's aerial perspective.
//   - It meets the sky without a hard step: across sun elevations 2.5..90 deg
//     the sky just above the horizon is at most 2.5x the ground just below
//     (#98's step was ~10x with a hue jump). Some step is physical: the
//     farthest ground seen from 200 m is ~50 km away (the 0.45 deg dip),
//     where clear air passes about half of its light, while the horizon sky
//     integrates hundreds of km of haze; measured 1.6-2.1x at low sun.
//     With the sun at or below the horizon the horizon sky glows above the
//     ground: each sample sees the sun at its own zenith (R27.4, Hillaire
//     2020's IntegrateScatteredLuminance), so the air hundreds of km along
//     the ray toward the sun is still sunlit while the near ground has only
//     skylight. There both sides of the horizon are checked against the CPU
//     reference (atmosphere_ref::integrate_sky_ray through the device's
//     LUTs) at five azimuths, within 3 %: a seam or band of any size fails.
//   - At a 2.5 deg sun it is not the saturated rust of #98: skylight keeps
//     it bluish-neutral.
//   - Under a moon alone, the ground straight down has the luminance of an
//     albedo-0.24 surface under the moon's (transmitted) illuminance.
//   - The LUT's per-update scale keeps a moonlit night inside RGBA16F.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/renderer/atmosphere_pass.hpp"
#include "engine/renderer/photometry.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/render_readback.hpp"
#include "support/sky_reference.hpp"

namespace {

namespace r = engine::renderer;
using engine::core::Error;

constexpr VkExtent2D k_sky = r::AtmospherePass::skyview_extent;
// lib/atmosphere.slang ATMOS_GROUND_ALBEDO.
const glm::vec3 k_albedo{0.24F, 0.25F, 0.21F};

[[nodiscard]] glm::vec3 toward(float elevation_deg, float azimuth_deg) {
    const float e = glm::radians(elevation_deg);
    const float az = glm::radians(azimuth_deg);
    return {std::cos(e) * std::sin(az), std::sin(e), -std::cos(e) * std::cos(az)};
}

// The decoded sky-view LUT (luminance per unit extra-atmospheric sun).
[[nodiscard]] std::expected<std::vector<glm::vec3>, Error>
skyview(quat::test::GpuContext& g, r::AtmospherePass& pass, const glm::vec3& sun,
        const r::SkyLights& lights) {
    if (auto s = pass.ensure_skyview(sun, lights); !s) return std::unexpected(s.error());
    auto raw = quat::test::read_rgba16f(g, pass.skyview_image(), 0, 0, k_sky.width, k_sky.height);
    if (!raw) return std::unexpected(raw.error());
    std::vector<glm::vec3> out;
    out.reserve(raw->size());
    for (const glm::vec4& t : *raw) out.push_back(glm::vec3(t) * std::exp2(t.a));
    return out;
}

[[nodiscard]] float luminance(const glm::vec3& c) {
    return 0.2126F * c.r + 0.7152F * c.g + 0.0722F * c.b;
}

[[nodiscard]] glm::vec3 texel(const std::vector<glm::vec3>& lut, std::uint32_t x, std::uint32_t y) {
    return lut[static_cast<std::size_t>(y) * k_sky.width + x];
}

} // namespace

TEST(GpuAtmosphereGround, MeetsTheSkyWithoutAStepAtEverySunElevation) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::AtmospherePass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(pass);
    r::SkyLights lights;
    lights.night_irradiance = r::photometry::k_night_sky_floor_lux / r::photometry::k_sun_reference_lux;
    // Rows just above (v < 0.5) and just below (v > 0.5) the horizon.
    const std::uint32_t above = k_sky.height / 2 - 1;
    const std::uint32_t below = k_sky.height / 2;
    for (const float elevation : {-6.0F, -3.0F, 0.0F, 2.5F, 5.0F, 10.0F, 30.0F, 60.0F, 90.0F}) {
        auto lut = skyview(*g, *pass, toward(elevation, 0.0F), lights);
        ASSERT_OK(lut) << elevation;
        for (std::uint32_t x = 0; x < k_sky.width; x += 8) {
            const float sky = luminance(texel(*lut, x, above));
            const float ground = luminance(texel(*lut, x, below));
            ASSERT_GT(sky, 0.0F) << elevation << " deg, column " << x;
            ASSERT_GT(ground, 0.0F) << elevation << " deg, column " << x;
            if (elevation <= 0.0F) continue; // checked against the reference below
            const float ratio = std::max(sky, ground) / std::min(sky, ground);
            EXPECT_LT(ratio, 2.5F) << "sun " << elevation << " deg, column " << x << " sky "
                                   << sky << " ground " << ground;
        }
    }
}

// The twilight half of the test above: with the sun at or below the
// horizon, the sky-view texels of the 200 m view's rows just above and just
// below the horizon (they meet at v = 0.5), and of a row ~3 deg down, at
// every 16th column (azimuths from the sun to anti-solar), equal the CPU
// reference within 3 %. Texel centres: between texels the LUT is bilinear,
// which cannot follow the Earth's shadow's edge sweeping along near-horizon
// rays at a 0 deg sun (5 % at 160 deg azimuth) — a resolution limit of the
// 192x108 LUT, not a seam.
TEST(GpuAtmosphereGround, TwilightHorizonMatchesTheReference) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::AtmospherePass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(pass);
    const r::AtmosphereView view{}; // the default medium at the 200 m reference height
    auto light = quat::test::read_light_field(*g, *pass);
    ASSERT_OK(light);
    const float r_view = view.camera_radius_km;
    const std::uint32_t above = k_sky.height / 2 - 1;
    const std::uint32_t below = k_sky.height / 2;
    // The first row at least 3 deg below the horizon.
    std::uint32_t down = below;
    while (quat::test::skyview_texel_direction(0, down, r_view).x <
           quat::test::horizon_zenith(r_view) + glm::radians(3.0F)) {
        ++down;
    }
    ASSERT_LT(quat::test::skyview_texel_direction(0, above, r_view).x,
              quat::test::horizon_zenith(r_view));
    ASSERT_GT(quat::test::skyview_texel_direction(0, below, r_view).x,
              quat::test::horizon_zenith(r_view));
    float worst = 0.0F;
    for (const float elevation : {-6.0F, -3.0F, 0.0F}) {
        const glm::vec3 sun = toward(elevation, 0.0F);
        ASSERT_OK(pass->ensure_skyview(sun, {}, view));
        auto lut = quat::test::read_skyview(*g, *pass);
        ASSERT_OK(lut);
        for (std::uint32_t x = 0; x < k_sky.width; x += 16) {
            for (const std::uint32_t y : {above, below, down}) {
                const glm::vec2 d = quat::test::skyview_texel_direction(x, y, r_view);
                const quat::test::SkyViewCheck k = quat::test::skyview_check(
                    lut->texel(x, y), *light, view.medium, r_view, sun, d.x, d.y);
                worst = std::max(worst, k.error);
                EXPECT_LT(k.error, 0.03F)
                    << "sun " << elevation << " deg, texel " << x << "," << y << " (azimuth "
                    << glm::degrees(d.y) << ", zenith " << glm::degrees(d.x) << "): got "
                    << k.got.r << "," << k.got.g << "," << k.got.b << " want " << k.want.r << ","
                    << k.want.g << "," << k.want.b;
            }
        }
    }
    std::printf("[skyview] worst twilight error at the 200 m horizon: %.4f\n", worst);
}

// #98: at a 2.5 deg sun the old ground was RGB ~(110, 40, 10): reddened
// direct sun only. Lit by the (blue) sky as well, the nearby ground keeps
// a neutral-to-cool balance.
TEST(GpuAtmosphereGround, LowSunGroundIsNotRust) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::AtmospherePass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(pass);
    auto lut = skyview(*g, *pass, toward(2.5F, 0.0F), {});
    ASSERT_OK(lut);
    // Straight down (last row): the ground 200 m below, little air between.
    glm::vec3 down(0.0F);
    for (std::uint32_t x = 0; x < k_sky.width; ++x) down += texel(*lut, x, k_sky.height - 1);
    EXPECT_GT(down.b / down.r, 0.5F) << "ground " << down.r << " " << down.g << " " << down.b;
}

// Moon at 45 deg, sun far below: the ground straight down is the albedo
// over pi times the moon's transmitted irradiance plus its skylight and the
// night floor. The direct term dominates; allow 35 % for the skylight and
// the little air between.
TEST(GpuAtmosphereGround, MoonlitGroundHasTheMoonsIlluminance) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::AtmospherePass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(pass);
    namespace ph = r::photometry;
    constexpr float k_moon_lux = 0.27F; // a full moon above the atmosphere
    r::SkyLights lights;
    lights.moon_direction = toward(45.0F, 120.0F);
    lights.moon_irradiance = k_moon_lux / ph::k_sun_reference_lux;
    lights.night_irradiance = ph::k_night_sky_floor_lux / ph::k_sun_reference_lux;
    auto lut = skyview(*g, *pass, toward(-40.0F, 0.0F), lights);
    ASSERT_OK(lut);
    glm::vec3 down(0.0F);
    for (std::uint32_t x = 0; x < k_sky.width; ++x) down += texel(*lut, x, k_sky.height - 1);
    down /= static_cast<float>(k_sky.width);
    const float nits = luminance(down) * ph::k_sun_reference_lux; // per unit sun -> cd/m²
    // Clear-sky transmittance at 45 deg is ~0.8 (luminance-weighted).
    const float direct = k_moon_lux * 0.8F * std::sin(glm::radians(45.0F));
    const float expected = luminance(k_albedo) / 3.14159265F * (direct + ph::k_night_sky_floor_lux);
    EXPECT_NEAR(nits, expected, expected * 0.35F);
}

// A moonless night is not black: the sky dome carries the night-sky floor
// as the uniform luminance that lights the ground with it, E / pi (about
// 3e-4 cd/m², a dark site's zenith of ~21.7 mag/arcsec²).
TEST(GpuAtmosphereGround, MoonlessNightSkyHasTheDarkSiteLuminance) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::AtmospherePass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(pass);
    namespace ph = r::photometry;
    r::SkyLights lights;
    lights.night_irradiance = ph::k_night_sky_floor_lux / ph::k_sun_reference_lux;
    auto lut = skyview(*g, *pass, toward(-57.0F, 0.0F), lights);
    ASSERT_OK(lut);
    const float expected = ph::k_night_sky_floor_lux / 3.14159265F;
    // The zenith row (v = 0) and the row just above the horizon.
    for (const std::uint32_t row : {0U, k_sky.height / 2 - 1}) {
        glm::vec3 sky(0.0F);
        for (std::uint32_t x = 0; x < k_sky.width; ++x) sky += texel(*lut, x, row);
        sky /= static_cast<float>(k_sky.width);
        const float nits = luminance(sky) * ph::k_sun_reference_lux;
        EXPECT_NEAR(nits, expected, expected * 0.1F) << "row " << row;
    }
}
