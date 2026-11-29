// Curve-domain scatter (ROADMAP R9.5): spacing, jitter and Poisson bounds,
// fit-to-ends, margins, bands across the curve, alignment, tag skips, closed
// loops and shared network nodes. Pure functions of scatter_domains.hpp.

#include <algorithm>
#include <cmath>
#include <vector>

#include <gtest/gtest.h>
#include <glm/gtc/quaternion.hpp>

#include "engine/scene/scatter_domains.hpp"
#include "engine/spline/curve.hpp"

namespace quat::test {
namespace {

namespace s = engine::scene;
namespace sp = engine::spline;

[[nodiscard]] sp::Curve polyline(std::vector<glm::vec3> pts, bool closed = false, std::vector<std::uint32_t> tags = {},
                                 float width = 1.0F) {
    sp::Spline spl;
    spl.kind = sp::SplineKind::polyline;
    spl.closed = closed;
    for (std::size_t i = 0; i < pts.size(); ++i) {
        spl.points.push_back({pts[i], width, 0.0F, i < tags.size() ? tags[i] : 0U});
    }
    auto c = sp::Curve::build(spl);
    EXPECT_TRUE(c.has_value());
    return c ? *c : sp::Curve{};
}

[[nodiscard]] std::vector<s::ScatterPlacement> place(const s::ScatterCurve& c, const sp::Curve& curve,
                                                     const s::ScatterStyle& style = {}, std::uint32_t seed = 7) {
    const s::ScatterCurveRange range{.curve = &curve, .t0 = 0.0F, .t1 = curve.max_param(), .key = 1};
    return s::curve_placements(c, std::span(&range, 1), style, seed, {}, {}, 100000);
}

[[nodiscard]] s::ScatterStyle upright() {
    s::ScatterStyle st;
    st.scale_range = {1.0F, 1.0F};
    st.random_yaw = false;
    return st;
}

TEST(ScatterCurve, RegularSpacingLandsOnTheGrid) {
    const sp::Curve line = polyline({{0, 0, 0}, {20, 0, 0}});
    s::ScatterCurve c;
    c.spacing = 2.0F;
    const auto out = place(c, line, upright());
    ASSERT_EQ(out.size(), 11U);
    for (std::size_t i = 0; i < out.size(); ++i) {
        EXPECT_NEAR(out[i].position.x, 2.0F * static_cast<float>(i), 1e-4F);
        EXPECT_NEAR(out[i].position.z, 0.0F, 1e-6F);
    }
    c.phase = 0.5F;
    const auto shifted = place(c, line, upright());
    ASSERT_EQ(shifted.size(), 10U);
    EXPECT_NEAR(shifted.front().position.x, 0.5F, 1e-4F);
}

TEST(ScatterCurve, FitToEndsPutsPlacementsOnBothEnds) {
    const sp::Curve line = polyline({{0, 0, 0}, {10, 0, 0}});
    s::ScatterCurve c;
    c.spacing = 3.0F;
    c.fit_to_ends = true;
    const auto d = s::curve_distances(c, 0.0F, 10.0F, 3.0F, 0.0F, false, 1, 1000);
    ASSERT_EQ(d.size(), 4U); // round(10 / 3) = 3 gaps
    EXPECT_EQ(d.front(), 0.0F);
    EXPECT_EQ(d.back(), 10.0F);
    EXPECT_NEAR(d[1], 10.0F / 3.0F, 1e-5F);
    // Jitter never moves the end posts.
    c.jitter = 1.0F;
    const auto j = s::curve_distances(c, 0.0F, 10.0F, 3.0F, 0.0F, false, 1, 1000);
    EXPECT_EQ(j.front(), 0.0F);
    EXPECT_EQ(j.back(), 10.0F);
}

TEST(ScatterCurve, JitterStaysWithinHalfASpacing) {
    s::ScatterCurve c;
    c.spacing = 2.0F;
    c.jitter = 0.6F;
    const auto plain = s::curve_distances(s::ScatterCurve{.spacing = 2.0F}, 0.0F, 400.0F, 2.0F, 0.0F, false, 9, 10000);
    const auto d = s::curve_distances(c, 0.0F, 400.0F, 2.0F, 0.0F, false, 9, 10000);
    ASSERT_EQ(d.size(), plain.size());
    float moved = 0.0F;
    for (std::size_t i = 0; i < d.size(); ++i) {
        EXPECT_LE(std::abs(d[i] - plain[i]), 0.5F * c.jitter * c.spacing + 1e-4F) << i;
        moved = std::max(moved, std::abs(d[i] - plain[i]));
        if (i > 0) EXPECT_GE(d[i] - d[i - 1], c.spacing * (1.0F - c.jitter) - 1e-4F) << i;
    }
    EXPECT_GT(moved, 0.4F); // jitter actually spreads them
}

TEST(ScatterCurve, PoissonGapsAreBoundedAndAverageTheSpacing) {
    s::ScatterCurve c;
    c.pattern = s::ScatterCurvePattern::poisson;
    c.spacing = 2.0F;
    c.min_spacing = 1.25F;
    const auto d = s::curve_distances(c, 0.0F, 4000.0F, c.spacing, 0.0F, false, 3, 100000);
    ASSERT_GT(d.size(), 1500U);
    double sum = 0.0;
    for (std::size_t i = 1; i < d.size(); ++i) {
        const float g = d[i] - d[i - 1];
        EXPECT_GE(g, c.min_spacing - 1e-3F);
        EXPECT_LE(g, 2.0F * c.spacing - c.min_spacing + 1e-3F);
        sum += g;
    }
    EXPECT_NEAR(sum / static_cast<double>(d.size() - 1), 2.0, 0.05);
    // Fitted: both ends exact.
    c.fit_to_ends = true;
    const auto f = s::curve_distances(c, 5.0F, 25.0F, c.spacing, 0.0F, false, 3, 1000);
    EXPECT_EQ(f.front(), 5.0F);
    EXPECT_EQ(f.back(), 25.0F);
    EXPECT_EQ(f.size(), 11U);
}

TEST(ScatterCurve, MarginsKeepTheEndsClear) {
    const sp::Curve line = polyline({{0, 0, 0}, {20, 0, 0}});
    s::ScatterCurve c;
    c.spacing = 1.0F;
    c.start_margin = 3.0F;
    c.end_margin = 4.5F;
    const auto out = place(c, line, upright());
    ASSERT_FALSE(out.empty());
    for (const auto& p : out) {
        EXPECT_GE(p.position.x, 3.0F - 1e-4F);
        EXPECT_LE(p.position.x, 15.5F + 1e-4F);
    }
}

TEST(ScatterCurve, TagsSkipThePlacementsOfTaggedSegments) {
    // Segment 1 (x in [10, 20)) starts at a point tagged as a gate.
    const sp::Curve line = polyline({{0, 0, 0}, {10, 0, 0}, {20, 0, 0}, {30, 0, 0}}, false, {0, 0b10, 0, 0});
    s::ScatterCurve c;
    c.spacing = 1.0F;
    const auto all = place(c, line, upright());
    EXPECT_EQ(all.size(), 31U);
    c.skip_tags = 0b10;
    const auto gated = place(c, line, upright());
    EXPECT_EQ(gated.size(), 21U);
    for (const auto& p : gated) EXPECT_FALSE(p.position.x >= 10.0F + 1e-3F && p.position.x < 20.0F - 1e-3F) << p.position.x;
    c.skip_tags = 0b01; // another bit: nothing skipped
    EXPECT_EQ(place(c, line, upright()).size(), 31U);
}

TEST(ScatterCurve, BandsOffsetAcrossTheCurve) {
    const sp::Curve line = polyline({{0, 0, 0}, {50, 0, 0}}, false, {}, 4.0F);
    s::ScatterCurve c;
    c.spacing = 1.0F;
    c.bands = {{.across = {1.5F, 1.5F}}, {.across = {-1.0F, 1.0F}, .relative = true, .spacing_scale = 0.5F}};
    const auto out = place(c, line, upright());
    std::size_t hedge = 0;
    std::size_t flowers = 0;
    for (const auto& p : out) {
        // right = cross(tangent, up) = +Z for a curve along +X.
        if (std::abs(p.position.z - 1.5F) < 1e-5F) {
            ++hedge;
        } else {
            ++flowers;
            EXPECT_LE(std::abs(p.position.z), 2.0F + 1e-5F); // half of the 4 m width
        }
    }
    EXPECT_EQ(hedge, 51U);
    EXPECT_GE(flowers, 101U);
}

TEST(ScatterCurve, TangentAlignmentFollowsTheCurve) {
    const sp::Curve line = polyline({{0, 0, 0}, {0, 0, 10}, {10, 0, 10}});
    s::ScatterCurve c;
    c.spacing = 1.0F;
    c.align = s::ScatterAlign::tangent;
    for (const auto& p : place(c, line, upright())) {
        const glm::vec3 x = p.rotation * glm::vec3(1, 0, 0);
        const glm::vec3 y = p.rotation * glm::vec3(0, 1, 0);
        EXPECT_NEAR(y.y, 1.0F, 1e-5F);
        if (p.position.x < 1e-3F && p.position.z < 9.999F) {
            EXPECT_NEAR(x.z, 1.0F, 1e-5F) << p.position.z; // along +Z
        } else if (p.position.z > 10.0F - 1e-3F && p.position.x > 1e-3F) {
            EXPECT_NEAR(x.x, 1.0F, 1e-5F) << p.position.x; // along +X
        }
    }
    // Yaw jitter stays within its bound.
    c.yaw_jitter_deg = 10.0F;
    const glm::vec3 t(0, 0, 1);
    for (const auto& p : place(c, polyline({{0, 0, 0}, {0, 0, 30}}), upright())) {
        const float cosang = glm::dot(p.rotation * glm::vec3(1, 0, 0), t);
        EXPECT_GE(cosang, std::cos(glm::radians(10.0F)) - 1e-5F);
    }
}

TEST(ScatterCurve, FrameAlignmentUsesTheCurveFrame) {
    // A ramp: the rotation-minimising frame tilts with the slope.
    const sp::Curve ramp = polyline({{0, 0, 0}, {10, 10, 0}});
    s::ScatterCurve c;
    c.spacing = 2.0F;
    c.align = s::ScatterAlign::frame;
    const auto out = place(c, ramp, upright());
    ASSERT_FALSE(out.empty());
    for (const auto& p : out) {
        const glm::vec3 x = p.rotation * glm::vec3(1, 0, 0);
        EXPECT_NEAR(x.x, std::sqrt(0.5F), 1e-4F);
        EXPECT_NEAR(x.y, std::sqrt(0.5F), 1e-4F);
    }
}

TEST(ScatterCurve, ClosedLoopsHaveNoSeamDuplicate) {
    const sp::Curve square = polyline({{0, 0, 0}, {10, 0, 0}, {10, 0, 10}, {0, 0, 10}}, true);
    for (const bool fit : {false, true}) {
        s::ScatterCurve c;
        c.spacing = 2.0F;
        c.fit_to_ends = fit;
        const auto out = place(c, square, upright());
        EXPECT_EQ(out.size(), 20U) << fit;
        for (std::size_t i = 0; i < out.size(); ++i) {
            for (std::size_t j = i + 1; j < out.size(); ++j) {
                EXPECT_GT(glm::distance(out[i].position, out[j].position), 1.0F) << i << " " << j;
            }
        }
    }
}

TEST(ScatterCurve, SharedNetworkNodesGetOnePlacement) {
    // Two edges meeting at node 5 (x = 10), fitted posts at both ends.
    const sp::Curve a = polyline({{0, 0, 0}, {10, 0, 0}});
    const sp::Curve b = polyline({{10, 0, 0}, {10, 0, 10}});
    s::ScatterCurve c;
    c.spacing = 2.5F;
    c.fit_to_ends = true;
    const s::ScatterCurveRange ranges[] = {
        {.curve = &a, .t0 = 0.0F, .t1 = 1.0F, .key = 1, .node_a = 4, .node_b = 5},
        {.curve = &b, .t0 = 0.0F, .t1 = 1.0F, .key = 2, .node_a = 5, .node_b = 6},
    };
    const auto out = s::curve_placements(c, ranges, upright(), 3, {}, {}, 1000);
    EXPECT_EQ(out.size(), 9U); // 5 + 5 posts, the corner shared
    int at_corner = 0;
    for (const auto& p : out) at_corner += glm::distance(p.position, glm::vec3(10, 0, 0)) < 1e-4F ? 1 : 0;
    EXPECT_EQ(at_corner, 1);
}

TEST(ScatterCurve, SharedNodesStayDedupedUnderJitter) {
    // A T-junction: three edges leave node 5. Full jitter must not move the
    // node's sample off it (it would escape the de-dupe and stack posts).
    const sp::Curve a = polyline({{0, 0, 0}, {10, 0, 0}});
    const sp::Curve b = polyline({{10, 0, 0}, {20, 0, 0}});
    const sp::Curve c = polyline({{10, 0, 0}, {10, 0, 10}});
    for (std::uint32_t seed = 1; seed <= 16; ++seed) {
        s::ScatterCurve cv;
        cv.spacing = 2.5F;
        cv.jitter = 1.0F;
        const s::ScatterCurveRange ranges[] = {
            {.curve = &a, .t0 = 0.0F, .t1 = 1.0F, .key = 1, .node_a = 4, .node_b = 5},
            {.curve = &b, .t0 = 0.0F, .t1 = 1.0F, .key = 2, .node_a = 5, .node_b = 6},
            {.curve = &c, .t0 = 0.0F, .t1 = 1.0F, .key = 3, .node_a = 5, .node_b = 7},
        };
        const auto out = s::curve_placements(cv, ranges, upright(), seed, {}, {}, 1000);
        int near_node = 0;
        for (const auto& p : out) near_node += glm::distance(p.position, glm::vec3(10, 0, 0)) < 1.0F ? 1 : 0;
        EXPECT_EQ(near_node, 1) << "seed " << seed;
    }
}

TEST(ScatterCurve, DegenerateCurves) {
    s::ScatterCurve c;
    c.spacing = 1.0F;
    // Coincident control points: a valid curve of length 0 holds one
    // placement, with any pattern, fitted or not.
    const sp::Curve dot = polyline({{3, 0, 4}, {3, 0, 4}});
    ASSERT_EQ(dot.length(), 0.0F);
    for (const auto pattern : {s::ScatterCurvePattern::regular, s::ScatterCurvePattern::poisson}) {
        for (const bool fit : {false, true}) {
            c.pattern = pattern;
            c.fit_to_ends = fit;
            c.jitter = 0.5F;
            const auto out = place(c, dot, upright());
            ASSERT_EQ(out.size(), 1U) << static_cast<int>(pattern) << " " << fit;
            EXPECT_TRUE(std::isfinite(out[0].position.x) && std::isfinite(out[0].rotation.w));
            EXPECT_NEAR(out[0].position.x, 3.0F, 1e-6F);
        }
    }
    // A zero-length closed loop holds none.
    EXPECT_TRUE(s::curve_distances(c, 2.0F, 2.0F, 1.0F, 0.0F, true, 1, 100).empty());
    // Margins that add up to more than the length leave nothing.
    const sp::Curve line = polyline({{0, 0, 0}, {5, 0, 0}});
    c = s::ScatterCurve{};
    c.spacing = 1.0F;
    c.start_margin = 3.0F;
    c.end_margin = 3.0F;
    EXPECT_TRUE(place(c, line, upright()).empty());
    // A mask on a zero-length curve is a disc of `distance` around its point.
    s::ScatterMask m;
    m.kind = s::ScatterMaskKind::curve;
    m.distance = 1.0F;
    s::ScatterMaskSet set;
    set.entries.push_back({&m, {dot}});
    EXPECT_TRUE(s::mask_contains(set.entries[0], {3.5F, 0, 4}, {}));
    EXPECT_FALSE(s::mask_contains(set.entries[0], {4.5F, 0, 4}, {}));
    // An include mask whose curves all failed to build includes nothing.
    m.mode = s::ScatterMaskMode::include;
    s::ScatterMaskSet empty_curves;
    empty_curves.entries.push_back({&m, {}});
    EXPECT_FALSE(s::masks_accept(empty_curves, {3, 0, 4}, {}));
}

TEST(ScatterCurve, DrapesOnTheGroundAndRespectsTheSlope) {
    const sp::Curve line = polyline({{0, 5, 0}, {20, 5, 0}});
    s::ScatterGround ground;
    ground.sample = [](float x, float) -> std::optional<s::GroundSample> {
        if (x > 15.0F) return std::nullopt; // not loaded yet
        return s::GroundSample{x * 0.1F, x < 10.0F ? glm::vec3(0, 1, 0) : glm::normalize(glm::vec3(1, 1, 0))};
    };
    s::ScatterCurve c;
    c.spacing = 1.0F;
    s::ScatterStyle st = upright();
    st.slope_deg = {0.0F, 30.0F};
    const s::ScatterCurveRange range{.curve = &line, .t0 = 0.0F, .t1 = 1.0F, .key = 1};
    const auto out = s::curve_placements(c, std::span(&range, 1), st, 1, ground, {}, 1000);
    EXPECT_EQ(out.size(), 10U); // x = 0..9: flat; 10..15 too steep (45°); > 15 unloaded
    for (const auto& p : out) EXPECT_NEAR(p.position.y, p.position.x * 0.1F, 1e-5F);
}

TEST(ScatterCurve, SinCosIsAccurate) {
    for (int i = -400; i <= 400; ++i) {
        const float turns = static_cast<float>(i) * 0.0123F;
        const glm::vec2 sc = s::turn_sincos(turns);
        const double a = 2.0 * 3.14159265358979323846 * static_cast<double>(turns);
        EXPECT_NEAR(sc.x, std::sin(a), 4e-7) << turns;
        EXPECT_NEAR(sc.y, std::cos(a), 4e-7) << turns;
    }
}

} // namespace
} // namespace quat::test
