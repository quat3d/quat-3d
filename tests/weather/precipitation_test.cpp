// Precipitation CPU references (R13.2): the rain / snow / sleet split,
// microphysics, and the camera-anchored particle volume.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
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

// ---- Camera velocity for the streaks (review of #169) -----------------------

TEST(StreakCameraVelocity, FollowsTheCameraAtPlausibleSpeeds) {
    const glm::vec3 prev(0.0F, 1.7F, 0.0F);
    const glm::vec3 v = w::streak_camera_velocity(&prev, prev + glm::vec3(0.1F, 0.0F, 0.0F), 0.02F);
    EXPECT_NEAR(v.x, 5.0F, 1e-4F);
    EXPECT_NEAR(v.y, 0.0F, 1e-6F);
}

TEST(StreakCameraVelocity, ACutGivesNoVelocity) {
    // A 100 m teleport in one 16 ms frame (a respawn, a cinematic cut).
    const glm::vec3 prev(0.0F, 1.7F, 0.0F);
    const glm::vec3 v = w::streak_camera_velocity(&prev, prev + glm::vec3(100.0F, 0.0F, 0.0F), 0.016F);
    EXPECT_EQ(v, glm::vec3(0.0F));
    // Beyond the near box's half width even at a low frame rate.
    // (20 m in 0.5 s is under the speed bound, but past the 14 m half width.)
    const glm::vec3 slow = w::streak_camera_velocity(&prev, prev + glm::vec3(0.0F, 0.0F, 20.0F), 0.5F);
    EXPECT_EQ(slow, glm::vec3(0.0F));
}

TEST(StreakCameraVelocity, FastMovesAreClamped) {
    // 100 m/s: faster than the clamp, slower than a cut.
    const glm::vec3 prev(0.0F);
    const glm::vec3 v = w::streak_camera_velocity(&prev, glm::vec3(0.0F, 0.0F, 1.0F), 0.01F);
    EXPECT_NEAR(glm::length(v), w::k_streak_max_camera_speed_mps, 1e-3F);
    EXPECT_GT(v.z, 0.0F);
}

TEST(StreakCameraVelocity, NoHistoryOrNoTimeGivesNoVelocity) {
    const glm::vec3 prev(0.0F);
    EXPECT_EQ(w::streak_camera_velocity(nullptr, glm::vec3(1.0F), 0.016F), glm::vec3(0.0F));
    EXPECT_EQ(w::streak_camera_velocity(&prev, glm::vec3(0.1F), 0.0F), glm::vec3(0.0F));
}

// ---- The near / mid layer hand-over (review of #169) --------------------------

// Along the view axis from the camera to the mid box's fade, the two layers'
// opacities sum to 1 (no band without particles), and the mid layer's larger
// drops never show inside the near volume's fade band.
TEST(PrecipitationLayerFade, TheLayersHandOverWithoutAGap) {
    const glm::vec3 camera(3.0F, 1.7F, -2.0F);
    const glm::vec3 forward = glm::normalize(glm::vec3(0.3F, -0.1F, -1.0F));
    const glm::vec3 c0 = w::layer_centre(w::k_near_layer, camera, forward);
    const glm::vec3 c1 = w::layer_centre(w::k_mid_layer, camera, forward);
    const glm::vec3 h0 = w::k_near_layer.half_extents;
    const glm::vec3 h1 = w::k_mid_layer.half_extents;
    const glm::vec3 ahead = glm::normalize(glm::vec3(forward.x, 0.0F, forward.z));
    for (float d = 0.5F; d < 50.0F; d += 0.25F) {
        const glm::vec3 p = camera + ahead * d;
        const float near_fade = w::particle_layer_fade(0, p, c0, h0, c1, h1);
        const float mid_fade = w::particle_layer_fade(1, p, c0, h0, c1, h1);
        if (w::layer_edge(p, c1, h1) < w::k_layer_fade_start) {
            EXPECT_NEAR(near_fade + mid_fade, 1.0F, 1e-5F) << d << " m ahead";
        }
        if (w::layer_edge(p, c0, h0) < w::k_layer_fade_start) {
            EXPECT_EQ(mid_fade, 0.0F) << d << " m ahead: inside the near box";
        }
    }
    // Behind the camera too.
    const glm::vec3 behind = camera - ahead * 10.0F;
    EXPECT_NEAR(w::particle_layer_fade(0, behind, c0, h0, c1, h1) +
                    w::particle_layer_fade(1, behind, c0, h0, c1, h1),
                1.0F, 1e-5F);
}

// ---- The volume's edge never shows (#668) -----------------------------------

struct Rig {
    glm::vec3 camera{3.0F, 1.7F, -2.0F};
    glm::vec3 forward = glm::normalize(glm::vec3(0.3F, -0.4F, -1.0F));
    glm::vec3 c0 = w::layer_centre(w::k_near_layer, camera, forward);
    glm::vec3 c1 = w::layer_centre(w::k_mid_layer, camera, forward);
    glm::vec3 h0 = w::k_near_layer.half_extents;
    glm::vec3 h1 = w::k_mid_layer.half_extents;
    float beta = w::layer_coverage(w::k_mid_layer);
};

// Each layer's opacity reaches 0 strictly inside its box, in every direction
// and at every height: no particle is drawn on the box's faces, so no line
// shows where the streaks stop.
TEST(PrecipitationLayerFade, ReachesZeroBeforeTheVolumeEdge) {
    const Rig r;
    for (std::uint32_t layer = 0; layer < 2; ++layer) {
        const glm::vec3 c = layer == 0 ? r.c0 : r.c1;
        const glm::vec3 h = layer == 0 ? r.h0 : r.h1;
        for (int a = 0; a < 64; ++a) {
            const float ang = static_cast<float>(a) * 6.2831853F / 64.0F;
            const glm::vec2 dir(std::cos(ang), std::sin(ang));
            for (float y : {-0.6F, 0.0F, 0.6F}) {
                // Along the ray from the centre: the last distance with any
                // opacity is inside the fade band's end, short of the face.
                float last = 0.0F;
                for (float t = 0.0F; t <= 1.5F; t += 0.002F) {
                    const glm::vec3 p = c + glm::vec3(dir.x * t * h.x, y * h.y, dir.y * t * h.z);
                    if (w::particle_layer_fade(layer, p, r.c0, r.h0, r.c1, r.h1) > 0.0F) last = t;
                }
                EXPECT_LE(last, w::k_layer_fade_end + 0.002F) << "layer " << layer << " angle " << ang;
                EXPECT_LT(w::k_layer_fade_end, 1.0F);
            }
        }
        // Above and below: the vertical fade ends inside the box too.
        const glm::vec3 top = c + glm::vec3(0.0F, h.y * w::k_layer_fade_end, 0.0F);
        const glm::vec3 bottom = c - glm::vec3(0.0F, h.y * w::k_layer_fade_end, 0.0F);
        EXPECT_EQ(w::particle_layer_fade(layer, top, r.c0, r.h0, r.c1, r.h1), 0.0F);
        EXPECT_EQ(w::particle_layer_fade(layer, bottom, r.c0, r.h0, r.c1, r.h1), 0.0F);
    }
}

// The fade is round in plan: points as far from the near volume's axis
// along a face's normal and toward a corner fade alike (a box-shaped fade
// would draw a square on the ground).
TEST(PrecipitationLayerFade, IsRoundInPlan) {
    const Rig r;
    for (float d = 0.0F; d < 16.0F; d += 0.5F) {
        const float axis = w::particle_layer_fade(0, r.c0 + glm::vec3(d, 0.0F, 0.0F), r.c0, r.h0, r.c1, r.h1);
        const float diag = w::particle_layer_fade(
            0, r.c0 + glm::vec3(d * 0.70710678F, 0.0F, d * 0.70710678F), r.c0, r.h0, r.c1, r.h1);
        EXPECT_NEAR(axis, diag, 1e-4F) << d << " m from the axis";
    }
}

// Along any view ray, the drawn rain is the same at every distance: the
// near particles, the mid layer (at its coverage) and the far sheets sum to
// the near layer's coverage, with no step anywhere (the sheets take over
// where the particles leave off). Inside the near volume's opaque core no
// sheet is drawn.
TEST(FarSheets, TakeOverContinuouslyWhereTheParticlesLeaveOff) {
    const Rig r;
    ASSERT_GT(r.beta, 0.0F);
    ASSERT_LT(r.beta, 0.2F); // the mid layer is far sparser than the near one
    for (int a = 0; a < 32; ++a) {
        const float ang = static_cast<float>(a) * 6.2831853F / 32.0F;
        for (float down : {0.0F, 0.15F, 0.4F}) {
            const glm::vec3 dir = glm::normalize(glm::vec3(std::cos(ang), -down, std::sin(ang)));
            float previous = -1.0F;
            for (float t = 0.0F; t < 30.0F; t += 0.05F) {
                const glm::vec3 q = r.camera + dir * t;
                const float n = w::particle_layer_fade(0, q, r.c0, r.h0, r.c1, r.h1);
                const float m = w::particle_layer_fade(1, q, r.c0, r.h0, r.c1, r.h1);
                const float sheet = w::far_sheet_weight(q, r.c0, r.h0, r.c1, r.h1, r.beta);
                if (w::layer_edge(q, r.c1, r.h1) < w::k_layer_fade_start) {
                    EXPECT_NEAR(n + r.beta * m + sheet, 1.0F, 1e-5F) << t << " m, angle " << ang;
                }
                if (w::layer_edge(q, r.c0, r.h0) < w::k_layer_fade_start) {
                    EXPECT_EQ(sheet, 0.0F) << t << " m: inside the near volume";
                }
                if (previous >= 0.0F) {
                    EXPECT_LT(std::abs(sheet - previous), 0.03F) << "sheet weight jumps at " << t << " m";
                }
                previous = sheet;
            }
        }
    }
}

[[nodiscard]] float haze_numeric(float d, float k, float start, float end) {
    double sum = 0.0;
    const int steps = 20000;
    for (int i = 0; i < steps; ++i) {
        const double s = (static_cast<double>(i) + 0.5) * d / steps;
        const double u = std::clamp((s - start) / (end - start), 0.0, 1.0);
        sum += u * u * (3.0 - 2.0 * u) * d / steps;
    }
    return static_cast<float>(k * sum);
}

// The haze's optical depth is the integral of its ramp (checked against a
// numeric one), 0 before the ramp, and its slope (the haze's growth per
// metre) has no step at either end of the ramp: no ring on flat ground.
TEST(FarHaze, RampsInWithoutAKink) {
    const glm::vec2 ramp = w::haze_ramp(w::k_near_layer);
    const float k = 0.004F;
    EXPECT_EQ(w::haze_optical_depth(ramp.x * 0.5F, k, ramp.x, ramp.y), 0.0F);
    for (float d : {ramp.x + 0.5F, 0.5F * (ramp.x + ramp.y), ramp.y - 0.1F, ramp.y + 3.0F, 200.0F}) {
        EXPECT_NEAR(w::haze_optical_depth(d, k, ramp.x, ramp.y), haze_numeric(d, k, ramp.x, ramp.y), 1e-5F) << d;
    }
    const float e = 1e-2F;
    for (float edge : {ramp.x, ramp.y}) {
        const float before = (w::haze_optical_depth(edge - e, k, ramp.x, ramp.y) -
                              w::haze_optical_depth(edge - 2.0F * e, k, ramp.x, ramp.y)) / e;
        const float after = (w::haze_optical_depth(edge + 2.0F * e, k, ramp.x, ramp.y) -
                             w::haze_optical_depth(edge + e, k, ramp.x, ramp.y)) / e;
        EXPECT_NEAR(before, after, k * 0.02F) << "slope step at " << edge << " m";
    }
}

// The ramp spans the near layer's fade band in every view direction: the
// haze takes over where the particles fade, whichever way the camera looks.
TEST(FarHaze, RampSpansTheNearFadeInEveryDirection) {
    const Rig r;
    const glm::vec2 ramp = w::haze_ramp(w::k_near_layer);
    for (int a = 0; a < 64; ++a) {
        const float ang = static_cast<float>(a) * 6.2831853F / 64.0F;
        const glm::vec3 dir(std::cos(ang), 0.0F, std::sin(ang));
        float first = -1.0F;
        float last = -1.0F;
        for (float t = 0.0F; t < 30.0F; t += 0.01F) {
            const float n = w::particle_layer_fade(0, r.camera + dir * t, r.c0, r.h0, r.c1, r.h1);
            if (n < 1.0F && first < 0.0F) first = t;
            if (n > 0.0F) last = t;
        }
        EXPECT_GE(first, ramp.x - 0.02F) << ang;
        EXPECT_LE(last, ramp.y + 0.02F) << ang;
    }
}

} // namespace
