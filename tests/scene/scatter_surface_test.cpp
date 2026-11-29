// Surface-domain scatter (ROADMAP R9.5): area-weighted triangle sampling,
// checked with chi-square goodness-of-fit tests, plus the normal filter,
// density, transforms and minimum spacing.

#include <array>
#include <cmath>
#include <vector>

#include <gtest/gtest.h>
#include <glm/gtc/matrix_transform.hpp>

#include "engine/scene/scatter_domains.hpp"

namespace quat::test {
namespace {

namespace s = engine::scene;

// Chi-square critical values at p = 0.001 (the test fails by chance once in
// a thousand seeds; the seeds below are fixed, so the test is deterministic).
constexpr double k_chi2_df3 = 16.27;
constexpr double k_chi2_df7 = 24.32;

[[nodiscard]] double chi_square(const std::vector<double>& observed, const std::vector<double>& expected) {
    double x = 0.0;
    for (std::size_t i = 0; i < observed.size(); ++i) {
        const double d = observed[i] - expected[i];
        x += d * d / expected[i];
    }
    return x;
}

// Eight disjoint triangles in the XZ plane facing +Y, triangle k spanning
// x in [3k, 3k + 2] with base 2 and height (k + 1) * 0.5: areas 0.5 .. 4.
[[nodiscard]] s::SurfaceMesh strip() {
    s::SurfaceMesh m;
    for (std::uint32_t k = 0; k < 8; ++k) {
        const float x0 = 3.0F * static_cast<float>(k);
        const float h = 0.5F * static_cast<float>(k + 1);
        const auto base = static_cast<std::uint32_t>(m.positions.size());
        m.positions.push_back({x0, 0, 0});
        m.positions.push_back({x0 + 2.0F, 0, 0});
        m.positions.push_back({x0 + 1.0F, 0, -h}); // CCW from above: normal +Y
        m.indices.insert(m.indices.end(), {base, base + 1, base + 2});
    }
    m.revision = 1;
    return m;
}

// An axis-aligned unit cube (centred), outward normals.
[[nodiscard]] s::SurfaceMesh cube() {
    s::SurfaceMesh m;
    const glm::vec3 c[8] = {{-.5F, -.5F, -.5F}, {.5F, -.5F, -.5F}, {.5F, .5F, -.5F}, {-.5F, .5F, -.5F},
                            {-.5F, -.5F, .5F},  {.5F, -.5F, .5F},  {.5F, .5F, .5F},  {-.5F, .5F, .5F}};
    m.positions.assign(std::begin(c), std::end(c));
    m.indices = {0, 3, 2, 0, 2, 1, 4, 5, 6, 4, 6, 7, 0, 4, 7, 0, 7, 3,
                 1, 2, 6, 1, 6, 5, 3, 7, 6, 3, 6, 2, 0, 1, 5, 0, 5, 4};
    m.revision = 1;
    return m;
}

[[nodiscard]] s::ScatterStyle plain() {
    s::ScatterStyle st;
    st.scale_range = {1.0F, 1.0F};
    st.random_yaw = false;
    return st;
}

TEST(ScatterSurface, TrianglesAreChosenByArea) {
    const s::SurfaceMesh m = strip();
    s::ScatterSurface surf;
    surf.density = 1000.0F; // 18 m^2 -> 18000 samples
    const auto out = s::surface_placements(surf, m, glm::mat4(1.0F), plain(), 11, {}, {}, 100000);
    ASSERT_EQ(out.size(), 18000U);
    std::vector<double> obs(8, 0.0);
    std::vector<double> exp(8, 0.0);
    for (const auto& p : out) obs[static_cast<std::size_t>(p.position.x / 3.0F)] += 1.0;
    for (std::size_t k = 0; k < 8; ++k) {
        exp[k] = static_cast<double>(out.size()) * (0.5 * static_cast<double>(k + 1)) / 18.0;
    }
    EXPECT_LT(chi_square(obs, exp), k_chi2_df7);
}

TEST(ScatterSurface, PointsAreUniformInsideATriangle) {
    // One triangle split by its edge midpoints into four equal-area parts.
    s::SurfaceMesh m;
    m.positions = {{0, 0, 0}, {0, 0, -4}, {4, 0, 0}};
    m.indices = {0, 1, 2};
    s::ScatterSurface surf;
    surf.density = 2000.0F; // area 8
    const auto out = s::surface_placements(surf, m, glm::mat4(1.0F), plain(), 5, {}, {}, 100000);
    ASSERT_EQ(out.size(), 16000U);
    std::vector<double> obs(4, 0.0);
    for (const auto& p : out) {
        const float u = p.position.x / 4.0F;  // barycentric along +X
        const float v = -p.position.z / 4.0F; // along -Z
        const std::size_t part = u >= 0.5F ? 0 : (v >= 0.5F ? 1 : (u + v <= 0.5F ? 2 : 3));
        obs[part] += 1.0;
    }
    const std::vector<double> exp(4, static_cast<double>(out.size()) / 4.0);
    EXPECT_LT(chi_square(obs, exp), k_chi2_df3);
}

TEST(ScatterSurface, NormalFilterPicksFaces) {
    const s::SurfaceMesh m = cube();
    s::ScatterSurface surf;
    surf.density = 200.0F;
    surf.normal_deg = {0.0F, 30.0F}; // upward faces: the top
    const auto top = s::surface_placements(surf, m, glm::mat4(1.0F), plain(), 2, {}, {}, 100000);
    EXPECT_EQ(top.size(), 200U); // density over the faces that pass
    for (const auto& p : top) EXPECT_NEAR(p.position.y, 0.5F, 1e-5F);
    surf.normal_deg = {80.0F, 100.0F}; // walls
    const auto walls = s::surface_placements(surf, m, glm::mat4(1.0F), plain(), 2, {}, {}, 100000);
    EXPECT_EQ(walls.size(), 800U);
    for (const auto& p : walls) {
        const bool on_side = std::abs(std::abs(p.position.x) - 0.5F) < 1e-5F ||
                             std::abs(std::abs(p.position.z) - 0.5F) < 1e-5F;
        EXPECT_TRUE(on_side) << p.position.x << " " << p.position.y << " " << p.position.z;
    }
}

TEST(ScatterSurface, AlignsToTheFaceNormal) {
    s::ScatterSurface surf;
    surf.density = 20.0F;
    surf.normal_deg = {80.0F, 100.0F};
    s::ScatterStyle st = plain();
    st.align_to_normal = 1.0F;
    for (const auto& p : s::surface_placements(surf, cube(), glm::mat4(1.0F), st, 4, {}, {}, 1000)) {
        const glm::vec3 up = p.rotation * glm::vec3(0, 1, 0);
        EXPECT_NEAR(std::abs(up.y), 0.0F, 1e-5F); // horizontal: out of a wall
        EXPECT_NEAR(glm::length(up), 1.0F, 1e-5F);
    }
}

TEST(ScatterSurface, TransformScalesTheAreaAndMirrorsKeepNormals) {
    s::ScatterSurface surf;
    surf.density = 10.0F;
    surf.normal_deg = {0.0F, 30.0F};
    const glm::mat4 twice = glm::scale(glm::mat4(1.0F), glm::vec3(2.0F));
    EXPECT_EQ(s::surface_placements(surf, cube(), twice, plain(), 1, {}, {}, 10000).size(), 40U);
    // A mirrored transform flips the winding; the top must still face up.
    const glm::mat4 mirror = glm::scale(glm::mat4(1.0F), glm::vec3(-1.0F, 1.0F, 1.0F));
    const auto m = s::surface_placements(surf, cube(), mirror, plain(), 1, {}, {}, 10000);
    EXPECT_EQ(m.size(), 10U);
    for (const auto& p : m) EXPECT_NEAR(p.position.y, 0.5F, 1e-5F);
}

TEST(ScatterSurface, MinimumSpacingHolds) {
    s::ScatterSurface surf;
    surf.density = 400.0F;
    surf.min_spacing = 0.1F;
    const auto out = s::surface_placements(surf, cube(), glm::mat4(1.0F), plain(), 8, {}, {}, 100000);
    ASSERT_GT(out.size(), 100U);
    EXPECT_LT(out.size(), 2400U); // spacing rejected some
    for (std::size_t i = 0; i < out.size(); ++i) {
        for (std::size_t j = i + 1; j < out.size(); ++j) {
            ASSERT_GE(glm::distance(out[i].position, out[j].position), 0.1F - 1e-6F);
        }
    }
}

TEST(ScatterSurface, InvalidInputPlacesNothing) {
    s::ScatterSurface surf;
    s::SurfaceMesh m = cube();
    m.indices.push_back(99); // dangling: ignored with its triangle remainder
    EXPECT_EQ(s::surface_placements(surf, m, glm::mat4(1.0F), plain(), 1, {}, {}, 100).size(), 6U);
    EXPECT_TRUE(s::surface_placements(surf, m, glm::mat4(0.0F), plain(), 1, {}, {}, 100).empty());
    surf.density = std::nanf("");
    EXPECT_TRUE(s::surface_placements(surf, m, glm::mat4(1.0F), plain(), 1, {}, {}, 100).empty());
}

} // namespace
} // namespace quat::test
