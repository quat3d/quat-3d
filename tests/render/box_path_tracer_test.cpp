// The GI tests' CPU ground truth (support/box_path_tracer.hpp) against
// closed-form cases: it must be right before the radiance cache is judged by
// it (#413).

#include <cmath>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "support/box_path_tracer.hpp"

namespace {

using quat::test::gi::TracedScene;
using quat::test::gi::reference_indirect;

constexpr float k_pi = 3.14159265358979F;

// A floor wide enough to stand for an infinite plane from 1 m above it.
TracedScene open_plane(const glm::vec3& albedo) {
    TracedScene s;
    s.boxes = {{{-1e4F, -1.0F, -1e4F}, {1e4F, 0.0F, 1e4F}, albedo}};
    s.sun_to = glm::normalize(glm::vec3(0.3F, 0.8F, 0.1F));
    s.sun_irradiance = glm::vec3(2.0F);
    s.sky = {0.3F, 0.4F, 0.6F};
    return s;
}

TEST(BoxPathTracer, AnUpFacingPointOnAPlaneSeesOnlyTheSky) {
    const TracedScene s = open_plane(glm::vec3(0.5F));
    const glm::vec3 e = reference_indirect(s, {0, 0, 0}, {0, 1, 0}, 4096);
    EXPECT_NEAR(e.x, 0.3F, 1e-4F);
    EXPECT_NEAR(e.y, 0.4F, 1e-4F);
    EXPECT_NEAR(e.z, 0.6F, 1e-4F);
}

TEST(BoxPathTracer, ADownFacingPointSeesThePlaneLitBySunAndSky) {
    // The plane's radiance is a / pi x (E_sun + pi x sky), everywhere the
    // point can see: E / pi at the point equals it.
    const glm::vec3 a(0.5F, 0.25F, 0.75F);
    const TracedScene s = open_plane(a);
    const glm::vec3 expected = a * (s.sun_irradiance * s.sun_to.y / k_pi + s.sky);
    const glm::vec3 e = reference_indirect(s, {0, 1, 0}, {0, -1, 0}, 20000);
    for (int c = 0; c < 3; ++c) EXPECT_NEAR(e[c], expected[c], 0.01F * expected[c]) << c;
}

TEST(BoxPathTracer, AClosedUnlitBoxIsDark) {
    TracedScene s;
    s.boxes = {{{-2, -1, -2}, {2, 0, 2}, glm::vec3(0.9F)},  {{-2, 3, -2}, {2, 4, 2}, glm::vec3(0.9F)},
               {{-3, -1, -3}, {-2, 4, 3}, glm::vec3(0.9F)}, {{2, -1, -3}, {3, 4, 3}, glm::vec3(0.9F)},
               {{-2, -1, -3}, {2, 4, -2}, glm::vec3(0.9F)}, {{-2, -1, 2}, {2, 4, 3}, glm::vec3(0.9F)}};
    s.sun_to = glm::vec3(0, 1, 0);
    s.sun_irradiance = glm::vec3(5.0F);
    s.sky = glm::vec3(1.0F);
    const glm::vec3 e = reference_indirect(s, {0, 0, 0}, {0, 1, 0}, 2048);
    EXPECT_EQ(e, glm::vec3(0.0F));
}

} // namespace
