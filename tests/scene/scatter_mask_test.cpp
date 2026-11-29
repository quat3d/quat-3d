// Scatter masks (ROADMAP R9.5): curve distance (with widths), polygons with
// an outset, yawed boxes, spheres, terrain paint, and the include / exclude
// combination rule; and masks applied by a domain.

#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

#include <gtest/gtest.h>

#include "engine/scene/scatter_domains.hpp"
#include "engine/spline/curve.hpp"

namespace quat::test {
namespace {

namespace s = engine::scene;
namespace sp = engine::spline;

[[nodiscard]] s::ScatterMaskSet one(const s::ScatterMask& m, std::vector<sp::Curve> curves = {}) {
    s::ScatterMaskSet set;
    set.entries.push_back({&m, std::move(curves)});
    return set;
}

[[nodiscard]] bool inside(const s::ScatterMask& m, glm::vec3 p, std::vector<sp::Curve> curves = {},
                          const s::ScatterGround& ground = {}) {
    const s::ScatterMaskSet set = one(m, std::move(curves));
    return s::mask_contains(set.entries[0], p, ground);
}

[[nodiscard]] sp::Curve path(float width) {
    sp::Spline spl;
    spl.kind = sp::SplineKind::polyline;
    spl.points = {{{0, 0, 0}, width, 0, 0}, {{20, 0, 0}, width, 0, 0}};
    auto c = sp::Curve::build(spl);
    EXPECT_TRUE(c.has_value());
    return *c;
}

TEST(ScatterMask, CurveDistanceAddsHalfTheWidth) {
    s::ScatterMask m;
    m.kind = s::ScatterMaskKind::curve;
    m.distance = 0.5F;
    EXPECT_TRUE(inside(m, {10, 0, 0.49F}, {path(4.0F)}));
    EXPECT_FALSE(inside(m, {10, 0, 0.51F}, {path(4.0F)}));
    m.width_factor = 1.0F; // + half of 4 m
    EXPECT_TRUE(inside(m, {10, 0, 2.49F}, {path(4.0F)}));
    EXPECT_FALSE(inside(m, {10, 0, 2.51F}, {path(4.0F)}));
    EXPECT_TRUE(inside(m, {10, 40, 2.0F}, {path(4.0F)})); // XZ distance: height ignored
    EXPECT_FALSE(inside(m, {23, 0, 0}, {path(4.0F)}));     // past the end
}

TEST(ScatterMask, PolygonWithOutset) {
    s::ScatterMask m;
    m.kind = s::ScatterMaskKind::polygon;
    m.polygon = {{0, 0}, {10, 0}, {10, 10}, {0, 10}};
    m.distance = 0.0F;
    EXPECT_TRUE(inside(m, {5, 3, 5}));
    EXPECT_FALSE(inside(m, {10.5F, 0, 5}));
    m.distance = 1.0F;
    EXPECT_TRUE(inside(m, {10.9F, 0, 5}));
    EXPECT_FALSE(inside(m, {10.9F, 0, 10.9F})); // the corner is rounded: 1.27 m away
    // A concave (L-shaped) ring: the notch is outside.
    m.distance = 0.0F;
    m.polygon = {{0, 0}, {10, 0}, {10, 4}, {4, 4}, {4, 10}, {0, 10}};
    EXPECT_TRUE(inside(m, {2, 0, 8}));
    EXPECT_FALSE(inside(m, {8, 0, 8}));
}

TEST(ScatterMask, YawedBoxAndSphere) {
    s::ScatterMask box;
    box.kind = s::ScatterMaskKind::box;
    box.centre = {5, 0, 5};
    box.half_extents = {3.0F, 2.0F, 0.5F};
    EXPECT_TRUE(inside(box, {7.9F, 1.9F, 5}));
    EXPECT_FALSE(inside(box, {5, 0, 6}));
    EXPECT_FALSE(inside(box, {5, 2.1F, 5}));
    box.yaw_deg = 90.0F; // local +X now along world -Z
    EXPECT_TRUE(inside(box, {5, 0, 7.9F}));
    EXPECT_FALSE(inside(box, {7.9F, 0, 5}));
    s::ScatterMask ball;
    ball.kind = s::ScatterMaskKind::sphere;
    ball.centre = {0, 10, 0};
    ball.radius = 2.0F;
    EXPECT_TRUE(inside(ball, {0, 11.9F, 0}));
    EXPECT_FALSE(inside(ball, {0, 7.9F, 0})); // 3D
}

TEST(ScatterMask, PaintChannelRange) {
    s::ScatterGround ground;
    ground.paint = [](std::uint32_t channel, float x, float) -> std::optional<float> {
        if (channel != 2) return 0.0F;
        return std::clamp(x / 10.0F, 0.0F, 1.0F); // soil grows along +X
    };
    s::ScatterMask m;
    m.kind = s::ScatterMaskKind::paint;
    m.channel = 2;
    m.range = {0.5F, 1.0F};
    EXPECT_TRUE(inside(m, {7, 0, 0}, {}, ground));
    EXPECT_FALSE(inside(m, {3, 0, 0}, {}, ground));
    m.channel = 0;
    EXPECT_FALSE(inside(m, {7, 0, 0}, {}, ground));
    EXPECT_FALSE(inside(m, {7, 0, 0})); // no paint sampler: unpainted (0)
    m.range = {0.0F, 0.1F};
    EXPECT_TRUE(inside(m, {7, 0, 0})); // "where nothing is painted"
}

TEST(ScatterMask, IncludeAndExcludeCombine) {
    s::ScatterMask bed; // include: the flower bed
    bed.kind = s::ScatterMaskKind::sphere;
    bed.mode = s::ScatterMaskMode::include;
    bed.centre = {0, 0, 0};
    bed.radius = 10.0F;
    s::ScatterMask bed2 = bed; // a second bed
    bed2.centre = {30, 0, 0};
    s::ScatterMask hole; // exclude, inside the first bed
    hole.kind = s::ScatterMaskKind::sphere;
    hole.centre = {2, 0, 0};
    hole.radius = 1.0F;
    s::ScatterMaskSet set;
    set.entries.push_back({&bed, {}});
    set.entries.push_back({&bed2, {}});
    set.entries.push_back({&hole, {}});
    EXPECT_TRUE(s::masks_accept(set, {5, 0, 0}, {}));
    EXPECT_TRUE(s::masks_accept(set, {29, 0, 0}, {}));  // either include
    EXPECT_FALSE(s::masks_accept(set, {2.5F, 0, 0}, {})); // excluded wins
    EXPECT_FALSE(s::masks_accept(set, {15, 0, 0}, {}));   // in no include
    EXPECT_TRUE(s::masks_accept({}, {15, 0, 0}, {}));     // no masks: everything
}

TEST(ScatterMask, CurveDomainHonoursMasks) {
    const sp::Curve line = path(1.0F);
    s::ScatterCurve c;
    c.spacing = 1.0F;
    s::ScatterMask cut;
    cut.kind = s::ScatterMaskKind::box;
    cut.centre = {10, 0, 0};
    cut.half_extents = {2.5F, 5.0F, 5.0F};
    const s::ScatterMaskSet masks = one(cut);
    const s::ScatterCurveRange range{.curve = &line, .t0 = 0.0F, .t1 = 1.0F, .key = 1};
    const auto out = s::curve_placements(c, std::span(&range, 1), {}, 1, {}, masks, 1000);
    EXPECT_EQ(out.size(), 16U); // 21 minus x = 8..12
    for (const auto& p : out) EXPECT_GT(std::abs(p.position.x - 10.0F), 2.5F);
}

} // namespace
} // namespace quat::test
