// Global wind field CPU reference (R13.1).

#include <algorithm>
#include <cmath>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/weather/weather_state.hpp"
#include "engine/weather/wind_field.hpp"

namespace {

namespace w = engine::weather;

[[nodiscard]] w::WeatherState breeze(float speed, float gustiness, float turbulence) {
    w::WeatherState s;
    s.wind_dir_deg = 30.0F;
    s.wind_speed = speed;
    s.gustiness = gustiness;
    s.turbulence = turbulence;
    return s;
}

TEST(WindField, CalmWeatherIsTheMeanWindEverywhere) {
    const w::WeatherState s = breeze(7.0F, 0.0F, 0.0F);
    const glm::vec2 dir(std::cos(glm::radians(30.0F)), std::sin(glm::radians(30.0F)));
    for (float x = -500.0F; x <= 500.0F; x += 97.0F) {
        const glm::vec3 v = w::wind_at(s, {x, 3.0F, -0.7F * x}, 123.0);
        EXPECT_NEAR(v.x, 7.0F * dir.x, 1e-5F);
        EXPECT_NEAR(v.y, 0.0F, 1e-6F);
        EXPECT_NEAR(v.z, 7.0F * dir.y, 1e-5F);
    }
    EXPECT_EQ(w::wind_at(breeze(0.0F, 1.0F, 1.0F), {10.0F, 0.0F, 3.0F}, 5.0), glm::vec3(0.0F));
}

TEST(WindField, GustsAndTurbulenceKeepTheMeanFlow) {
    const w::WeatherState s = breeze(10.0F, 0.6F, 0.5F);
    const glm::vec2 dir(std::cos(glm::radians(30.0F)), std::sin(glm::radians(30.0F)));
    glm::dvec3 sum(0.0);
    float lo = 1e9F;
    float hi = 0.0F;
    int n = 0;
    for (int i = 0; i < 120; ++i) {
        for (int j = 0; j < 120; ++j) {
            const glm::vec3 v = w::wind_at(s, {i * 7.3F, 0.0F, j * 6.1F}, 40.0);
            sum += glm::dvec3(v);
            const float h = glm::length(glm::vec2(v.x, v.z));
            lo = std::min(lo, h);
            hi = std::max(hi, h);
            ++n;
        }
    }
    const glm::dvec3 mean = sum / static_cast<double>(n);
    const glm::vec2 mean_h(static_cast<float>(mean.x), static_cast<float>(mean.z));
    // Blows along the heading at roughly the set speed...
    EXPECT_GT(glm::dot(glm::normalize(mean_h), dir), 0.99F);
    EXPECT_NEAR(glm::length(mean_h), 10.0F, 1.5F);
    EXPECT_NEAR(mean.y, 0.0, 0.2);
    // ...with gusts well above and lulls well below it.
    EXPECT_GT(hi, 13.0F);
    EXPECT_LT(lo, 8.0F);
}

TEST(WindField, GustFrontsTravelDownwindWithTheMeanWind) {
    // Without turbulence the field is a pure translation of the gust layer.
    const w::WeatherState s = breeze(12.0F, 0.8F, 0.0F);
    const glm::vec2 dir(std::cos(glm::radians(30.0F)), std::sin(glm::radians(30.0F)));
    const double t = 17.5;
    for (float x = 0.0F; x < 300.0F; x += 31.0F) {
        const glm::vec3 p(x, 0.0F, 0.4F * x - 50.0F);
        const glm::vec3 later =
            p + glm::vec3(dir.x, 0.0F, dir.y) * (12.0F * static_cast<float>(t));
        const glm::vec3 a = w::wind_at(s, p, 0.0);
        const glm::vec3 b = w::wind_at(s, later, t);
        EXPECT_NEAR(glm::length(a - b), 0.0F, 2e-3F) << x;
    }
}

TEST(WindField, AdvectionWrapIsSeamless) {
    // The lattices are periodic: displacing the air by whole lattice periods
    // of every layer leaves the field unchanged. Along the X axis with the
    // wind blowing along +X, the gust lattice's along period and the swirl's
    // period are both multiples of their cell sizes.
    w::WeatherState s = breeze(9.0F, 0.7F, 0.8F);
    s.wind_dir_deg = 0.0F;
    const double period_m =
        static_cast<double>(w::k_wind_lattice_period) * w::k_gust_along_m * w::k_turbulence_m;
    w::WindAdvection a;
    a.advance(s, 0.0F);
    a.displacement_m = {1234.5, -321.25};
    w::WindAdvection b = a;
    b.displacement_m.x += period_m;
    const w::WindFieldParams pa = w::wind_field_params(s, a);
    const w::WindFieldParams pb = w::wind_field_params(s, b);
    for (float x = -200.0F; x < 200.0F; x += 23.0F) {
        const w::WindSample sa = w::sample_wind(pa, {x, 2.0F * x});
        const w::WindSample sb = w::sample_wind(pb, {x, 2.0F * x});
        EXPECT_NEAR(glm::length(sa.velocity - sb.velocity), 0.0F, 1e-3F);
    }
}

TEST(WindField, AdvanceIntegratesTheWindVector) {
    w::WeatherState s = breeze(10.0F, 0.0F, 0.0F);
    w::WindAdvection clock;
    s.wind_dir_deg = 0.0F;
    clock.advance(s, 2.0F);
    s.wind_dir_deg = 90.0F;
    clock.advance(s, 3.0F);
    EXPECT_NEAR(clock.displacement_m.x, 20.0, 1e-4);
    EXPECT_NEAR(clock.displacement_m.y, 30.0, 1e-4);
    EXPECT_NEAR(clock.time_s, 5.0, 1e-9);
}

// ROADMAP R13.2: a heading change must not sweep the gust fronts sideways far
// from the origin. Before the fix the lattice rotated about the world origin,
// so 3 km away a 5 degree turn moved the fronts by ~260 m within one frame.
TEST(WindField, HeadingChangeDoesNotSweepFarFronts) {
    w::WeatherState s = breeze(8.0F, 1.0F, 0.0F);
    s.wind_dir_deg = 10.0F;
    w::WindAdvection clock;
    for (int i = 0; i < 600; ++i) clock.advance(s, 1.0F / 60.0F);
    const w::WindFieldParams before = w::wind_field_params(s, clock);
    s.wind_dir_deg = 15.0F; // within the reorientation threshold: same lattice
    clock.advance(s, 1.0F / 60.0F);
    const w::WindFieldParams after = w::wind_field_params(s, clock);
    float worst = 0.0F;
    for (float x = 2900.0F; x < 3100.0F; x += 7.0F) {
        const glm::vec2 p(x, -0.8F * x);
        worst = std::max(worst, std::abs(w::sample_wind(before, p).gust -
                                         w::sample_wind(after, p).gust));
    }
    // One frame of advection (8 m/s / 60) moves the 48 m fronts very little.
    EXPECT_LT(worst, 0.06F);
}

TEST(WindField, LargeTurnCrossFadesToANewLattice) {
    w::WeatherState s = breeze(8.0F, 1.0F, 0.0F);
    s.wind_dir_deg = 0.0F;
    w::WindAdvection clock;
    clock.advance(s, 1.0F);
    s.wind_dir_deg = 60.0F;
    clock.advance(s, 1.0F / 60.0F);
    EXPECT_LT(clock.blend, 0.01F) << "a new lattice starts fading in";
    EXPECT_NEAR(glm::dot(clock.lattice_b, glm::vec2(0.5F, 0.8660254F)), 1.0F, 1e-5F);
    // The field is continuous through the fade: every frame changes it a little.
    w::WindFieldParams prev = w::wind_field_params(s, clock);
    float worst = 0.0F;
    for (int i = 0; i < static_cast<int>(w::k_lattice_fade_s * 60.0F) + 10; ++i) {
        clock.advance(s, 1.0F / 60.0F);
        const w::WindFieldParams now = w::wind_field_params(s, clock);
        for (float x = -500.0F; x < 500.0F; x += 41.0F) {
            const glm::vec2 p(x, 0.3F * x + 2000.0F);
            worst = std::max(worst,
                             std::abs(w::sample_wind(prev, p).gust - w::sample_wind(now, p).gust));
        }
        prev = now;
    }
    EXPECT_LT(worst, 0.08F);
    EXPECT_EQ(clock.blend, 1.0F) << "the fade completes";
    // Settled on the new heading: fronts lie across the new wind.
    EXPECT_NEAR(prev.lattice_blend, 1.0F, 0.0F);
}

TEST(WindField, BlendKeepsTheGustContrast) {
    // Mid-fade, a plain average of two lattices would halve the gusts'
    // spread; the variance-preserving blend keeps it.
    w::WeatherState s = breeze(8.0F, 1.0F, 0.0F);
    w::WindAdvection settled;
    settled.advance(s, 1.0F);
    w::WindAdvection fading = settled;
    fading.lattice_a = {0.0F, 1.0F};
    fading.blend = 0.5F;
    const auto spread = [&](const w::WindAdvection& c) {
        const w::WindFieldParams p = w::wind_field_params(s, c);
        double sum = 0.0;
        double sq = 0.0;
        int n = 0;
        for (int i = 0; i < 150; ++i) {
            for (int j = 0; j < 150; ++j) {
                const double g = w::sample_wind(p, {i * 9.7F, j * 13.1F}).gust;
                sum += g;
                sq += g * g;
                ++n;
            }
        }
        const double mean = sum / n;
        return std::sqrt(sq / n - mean * mean);
    };
    EXPECT_GT(spread(fading), 0.75 * spread(settled));
}

TEST(WindField, IsContinuousInSpace) {
    const w::WeatherState s = breeze(15.0F, 1.0F, 1.0F);
    for (float x = -100.0F; x < 100.0F; x += 3.7F) {
        const glm::vec3 a = w::wind_at(s, {x, 0.0F, 11.0F}, 3.0);
        const glm::vec3 b = w::wind_at(s, {x + 0.01F, 0.0F, 11.0F}, 3.0);
        EXPECT_LT(glm::length(a - b), 0.05F) << x;
    }
}

TEST(WindField, LogProfileScalesWithHeight) {
    EXPECT_NEAR(w::wind_profile(w::k_wind_reference_height_m), 1.0F, 1e-6F);
    EXPECT_LT(w::wind_profile(0.5F), 0.6F);
    EXPECT_GT(w::wind_profile(0.5F), 0.4F);
    EXPECT_GT(w::wind_profile(100.0F), 1.3F);
    // The log law stops at the top of the surface layer.
    EXPECT_EQ(w::wind_profile(2000.0F), w::wind_profile(w::k_surface_layer_top_m));
    EXPECT_LT(w::wind_profile(w::k_surface_layer_top_m), w::k_geostrophic_factor);
    EXPECT_GT(w::wind_profile(0.0F), 0.0F); // clamped, never zero or negative
    EXPECT_LT(w::wind_profile(2.0F), w::wind_profile(4.0F));
}

} // namespace
