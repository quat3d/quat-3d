// Precipitation CPU references (R13.2): the rain / snow / sleet split,
// microphysics, and the camera-anchored particle volume.

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/weather/precipitation.hpp"
#include "engine/weather/weather_state.hpp"

namespace {

namespace w = engine::weather;

TEST(PrecipitationMix, DaiSnowFrequencyCrossesHalfJustAboveFreezing) {
    EXPECT_NEAR(w::snow_frequency(1.1662F), 0.5F, 1e-4F);
    EXPECT_GT(w::snow_frequency(-2.0F), 0.95F);
    EXPECT_LT(w::snow_frequency(6.0F), 0.02F);
    for (float t = -10.0F; t < 10.0F; t += 0.5F) {
        EXPECT_GE(w::snow_frequency(t), w::snow_frequency(t + 0.5F)) << t;
    }
}

TEST(PrecipitationMix, TypeIsAuthoritativeAwayFromFreezing) {
    EXPECT_NEAR(w::snow_share(w::PrecipitationType::rain, 15.0F), 0.0F, 1e-3F);
    EXPECT_NEAR(w::snow_share(w::PrecipitationType::snow, -15.0F), 1.0F, 1e-3F);
    // Snow at the default 12 C still falls as snow (the type decides).
    EXPECT_NEAR(w::snow_share(w::PrecipitationType::snow, 12.0F), 1.0F, 1e-3F);
    EXPECT_NEAR(w::snow_share(w::PrecipitationType::rain, -12.0F), 0.0F, 1e-3F);
}

TEST(PrecipitationMix, SleetNearFreezing) {
    // At Dai's 50 % temperature the phases mix half and half from either type.
    EXPECT_NEAR(w::snow_share(w::PrecipitationType::rain, 1.1662F), 0.5F, 1e-3F);
    EXPECT_NEAR(w::snow_share(w::PrecipitationType::snow, 1.1662F), 0.5F, 1e-3F);
    // A degree either side: mostly the type, with the other phase mixed in.
    const float rain_cold = w::snow_share(w::PrecipitationType::rain, 0.0F);
    const float snow_warm = w::snow_share(w::PrecipitationType::snow, 2.5F);
    EXPECT_GT(rain_cold, 0.15F);
    EXPECT_LT(rain_cold, 0.5F);
    EXPECT_GT(snow_warm, 0.5F);
    EXPECT_LT(snow_warm, 0.9F);
    EXPECT_NEAR(w::sleet_mixing(1.1662F), 1.0F, 1e-3F);
    EXPECT_LT(w::sleet_mixing(10.0F), 0.05F);
}

TEST(PrecipitationPhysics, MarshallPalmerDropsGrowWithTheRainRate) {
    const float light = w::marshall_palmer_lambda(w::rain_rate_mm_h(0.2F));
    const float heavy = w::marshall_palmer_lambda(w::rain_rate_mm_h(1.0F));
    EXPECT_GT(light, heavy); // a steeper slope: smaller drops
    // Mean of the (untruncated) exponential distribution is 1 / lambda.
    EXPECT_NEAR(1.0F / w::marshall_palmer_lambda(1.0F), 1.0F / 4.1F, 1e-4F);
    // The inverse CDF stays in range and is monotone.
    float prev = 0.0F;
    for (float u = 0.0F; u < 1.0F; u += 0.05F) {
        const float d = w::sample_diameter(heavy, u, w::k_drop_min_mm, w::k_drop_max_mm);
        EXPECT_GE(d, w::k_drop_min_mm);
        EXPECT_LE(d, w::k_drop_max_mm);
        EXPECT_GE(d, prev);
        prev = d;
    }
}

TEST(PrecipitationPhysics, TerminalVelocities) {
    // Gunn & Kinzer's measurements: 1 mm ~ 4 m/s, 2 mm ~ 6.5 m/s, 5 mm ~ 9 m/s.
    EXPECT_NEAR(w::drop_terminal_velocity(1.0F), 4.0F, 0.4F);
    EXPECT_NEAR(w::drop_terminal_velocity(2.0F), 6.5F, 0.4F);
    EXPECT_NEAR(w::drop_terminal_velocity(5.0F), 9.1F, 0.4F);
    // Dry snow falls at about 1 m/s whatever its size; wet flakes faster.
    EXPECT_NEAR(w::flake_terminal_velocity(5.0F, 0.0F), 1.0F, 0.15F);
    EXPECT_GT(w::flake_terminal_velocity(5.0F, 1.0F), 2.0F);
    EXPECT_GT(w::mean_fall_speed(0.6F, 0.0F, 0.0F), 4.0F);
    EXPECT_LT(w::mean_fall_speed(0.6F, 1.0F, 0.0F), 1.3F);
}

TEST(PrecipitationVolume, WrapKeepsPointsInsideTheBox) {
    const glm::vec3 c(103.0F, 7.0F, -55.0F);
    const glm::vec3 h(14.0F, 9.0F, 14.0F);
    for (float x = -400.0F; x < 400.0F; x += 37.3F) {
        const glm::vec3 p = w::wrap_into_volume({x, 0.37F * x, -x}, c, h);
        EXPECT_GE(p.x, c.x - h.x);
        EXPECT_LT(p.x, c.x + h.x);
        EXPECT_GE(p.y, c.y - h.y);
        EXPECT_LT(p.y, c.y + h.y);
        EXPECT_GE(p.z, c.z - h.z);
        EXPECT_LT(p.z, c.z + h.z);
        // A point already inside does not move.
        EXPECT_NEAR(glm::length(w::wrap_into_volume(p, c, h) - p), 0.0F, 1e-4F);
    }
}

// Histogram of particle positions over the box's 4 x 4 XZ cells.
[[nodiscard]] std::array<int, 16> histogram(const std::vector<w::PrecipitationParticle>& ps,
                                            const glm::vec3& c, const glm::vec3& h) {
    std::array<int, 16> bins{};
    for (const auto& p : ps) {
        const int i = std::clamp(static_cast<int>((p.position.x - (c.x - h.x)) / (h.x * 0.5F)), 0, 3);
        const int j = std::clamp(static_cast<int>((p.position.z - (c.z - h.z)) / (h.z * 0.5F)), 0, 3);
        ++bins[static_cast<std::size_t>(j * 4 + i)];
    }
    return bins;
}

TEST(PrecipitationVolume, DensityStaysConstantAsTheCameraMoves) {
    // A third-person camera running, turning and climbing: the box follows
    // it. Every particle stays inside, none is lost, and the XZ density stays
    // uniform (wrapping is a translation on the torus).
    w::PrecipitationStepParams prm;
    prm.half_extents = w::k_near_layer.half_extents;
    prm.dt = 1.0F / 30.0F;
    prm.rain_lambda = w::marshall_palmer_lambda(10.0F);
    prm.snow_lambda = w::snow_size_lambda(2.0F);
    const std::uint32_t n = 8192;
    std::vector<w::PrecipitationParticle> ps(n);
    for (std::uint32_t i = 0; i < n; ++i) ps[i] = w::respawn_particle(prm, i, 0, /*initial=*/true);
    glm::vec3 camera(0.0F, 2.0F, 0.0F);
    const glm::vec3 wind(4.0F, 0.0F, 1.5F);
    for (int frame = 0; frame < 300; ++frame) {
        const float t = static_cast<float>(frame) * prm.dt;
        camera += glm::vec3(std::cos(t * 0.7F), 0.05F, std::sin(t * 0.7F)) * (9.0F * prm.dt);
        prm.centre = w::layer_centre(w::k_near_layer, camera, {std::cos(t), 0.0F, std::sin(t)});
        prm.time_s = t;
        for (std::uint32_t i = 0; i < n; ++i) w::precipitation_step(ps[i], i, prm, wind, nullptr);
    }
    const glm::vec3 c = prm.centre;
    const glm::vec3 h = prm.half_extents;
    for (const auto& p : ps) {
        // Inside the box (the final step's wrap ran against its centre).
        ASSERT_GE(p.position.x, c.x - h.x - 1e-3F);
        ASSERT_LE(p.position.x, c.x + h.x + 1e-3F);
        ASSERT_GE(p.position.z, c.z - h.z - 1e-3F);
        ASSERT_LE(p.position.z, c.z + h.z + 1e-3F);
        ASSERT_GE(p.position.y, c.y - h.y - 1e-3F);
        ASSERT_LE(p.position.y, c.y + h.y + 1e-3F);
    }
    const std::array<int, 16> bins = histogram(ps, c, h);
    const double expected = static_cast<double>(n) / 16.0;
    for (const int b : bins) {
        // Poisson spread: sigma = sqrt(512) ~ 23; allow ~4.5 sigma.
        EXPECT_NEAR(static_cast<double>(b), expected, 100.0);
    }
}

TEST(PrecipitationVolume, ActiveParticlesFollowIntensity) {
    EXPECT_EQ(w::active_particles(w::k_near_layer, 0.0F), 0U);
    EXPECT_EQ(w::active_particles(w::k_near_layer, 1.0F), w::k_near_layer.capacity);
    EXPECT_EQ(w::active_particles(w::k_near_layer, 2.0F), w::k_near_layer.capacity);
    EXPECT_EQ(w::active_particles(w::k_near_layer, 0.5F), w::k_near_layer.capacity / 2);
    EXPECT_EQ(w::active_particles(w::k_near_layer, std::nanf("")), 0U);
}

TEST(PrecipitationStep, NothingFallsUnderCover) {
    // A 6 x 6 m roof 3 m up over the box's centre: after the rain has run,
    // no particle is below it inside its footprint, and the rain outside is
    // as dense as ever.
    w::PrecipitationStepParams prm;
    prm.half_extents = {10.0F, 8.0F, 10.0F};
    prm.dt = 1.0F / 60.0F;
    prm.rain_lambda = w::marshall_palmer_lambda(10.0F);
    const auto under_roof = [](const glm::vec3& p) {
        return std::abs(p.x) < 3.0F && std::abs(p.z) < 3.0F && p.y < 3.0F;
    };
    const std::uint32_t n = 6000;
    std::vector<w::PrecipitationParticle> ps(n);
    for (std::uint32_t i = 0; i < n; ++i) ps[i] = w::respawn_particle(prm, i, 0, true);
    for (int frame = 0; frame < 240; ++frame) {
        for (std::uint32_t i = 0; i < n; ++i) {
            w::precipitation_step(ps[i], i, prm, glm::vec3(0.0F), under_roof);
        }
    }
    int below = 0;
    int outside = 0;
    for (const auto& p : ps) {
        if (under_roof(p.position)) ++below;
        if (std::abs(p.position.x) > 4.0F && p.position.y < 3.0F) ++outside;
    }
    EXPECT_EQ(below, 0);
    // Outside: (20 x 20 - 8 x 20) m^2 of the 400 below 3 m, a third of the
    // height: about 6000 * 0.6 * 11/16 ~ 2480 (respawns favour the top a
    // little).
    EXPECT_GT(outside, 1800);
}

TEST(PrecipitationStep, DropsReachTerminalSpeedAndFollowTheWind) {
    w::PrecipitationStepParams prm;
    prm.half_extents = {100.0F, 100.0F, 100.0F};
    prm.centre = {0.0F, 0.0F, 0.0F};
    prm.dt = 1.0F / 60.0F;
    prm.rain_lambda = w::marshall_palmer_lambda(10.0F);
    w::PrecipitationParticle p = w::respawn_particle(prm, 7, 0, true);
    p.position = {0.0F, 90.0F, 0.0F};
    p.state &= ~1U; // a drop
    const glm::vec3 wind(5.0F, 0.0F, 0.0F);
    for (int i = 0; i < 300; ++i) w::precipitation_step(p, 7, prm, wind, nullptr);
    EXPECT_NEAR(p.velocity.x, 5.0F, 0.05F);
    EXPECT_NEAR(-p.velocity.y, w::drop_terminal_velocity(p.diameter_mm), 0.05F);
}

TEST(PrecipitationStep, SnowShareSetsTheKindAtRespawn) {
    w::PrecipitationStepParams prm;
    prm.snow_share = 0.3F;
    int flakes = 0;
    for (std::uint32_t i = 0; i < 4000; ++i) flakes += w::is_flake(w::respawn_particle(prm, i, 3, true));
    EXPECT_NEAR(flakes / 4000.0, 0.3, 0.03);
    // Deterministic: the same index and generation is the same particle.
    const w::PrecipitationParticle a = w::respawn_particle(prm, 11, 5, false);
    const w::PrecipitationParticle b = w::respawn_particle(prm, 11, 5, false);
    EXPECT_EQ(a.position, b.position);
    EXPECT_EQ(a.state, b.state);
    EXPECT_EQ(w::generation(a), 5U);
}

} // namespace
