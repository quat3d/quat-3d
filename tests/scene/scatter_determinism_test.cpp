// Bit-exact determinism of the R9.5 scatter domains: the same input must give
// the same placements, bit for bit, on Linux, Windows and macOS (CI runs this
// on all three), as engine_spline's own determinism test does. The domains
// use only + - * / sqrt and their own sine / cosine, without floating-point
// contraction; these hashes pin what games regenerate from saved data
// (curve scatters, surfaces, brush layers).
//
// Inputs are literals, and the ground functions here multiply only by
// powers of two (exact), so a compiler that contracts this file's a * b + c
// into a fused multiply-add (gcc does by default, even across statements)
// cannot change their bits.
//
// A hash changes only with an intended algorithm change: then update the
// reference in the same commit and say why.

#include <cstdint>
#include <cstring>
#include <optional>
#include <vector>

#include <gtest/gtest.h>

#include "engine/scene/scatter_domains.hpp"
#include "engine/spline/curve.hpp"

namespace quat::test {
namespace {

namespace s = engine::scene;
namespace sp = engine::spline;

struct Hasher {
    std::uint64_t h = 1469598103934665603ULL;
    void f(float v) {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &v, sizeof bits);
        h = (h ^ bits) * 1099511628211ULL;
    }
    void u(std::uint64_t v) { h = (h ^ v) * 1099511628211ULL; }
    void placements(const std::vector<s::ScatterPlacement>& ps) {
        EXPECT_FALSE(ps.empty()); // a hash of nothing pins nothing
        u(ps.size());
        for (const s::ScatterPlacement& p : ps) {
            f(p.position.x);
            f(p.position.y);
            f(p.position.z);
            f(p.rotation.w);
            f(p.rotation.x);
            f(p.rotation.y);
            f(p.rotation.z);
            f(p.scale);
            u(p.mirrored ? 1U : 0U);
        }
    }
};

#define EXPECT_HASH(hasher, reference) \
    EXPECT_EQ((hasher).h, reference##ULL) << "reference hash (update only for an intended change): " << (hasher).h

// A tilted, creased ground (exact products only).
[[nodiscard]] s::ScatterGround rolling_ground() {
    s::ScatterGround g;
    g.sample = [](float x, float z) -> std::optional<s::GroundSample> {
        const float a = x * 0.0625F;
        const float b = z * 0.03125F;
        const float height = (x > 4.0F ? a : b) + 3.0F;
        const float nx = x > 4.0F ? -0.0625F : 0.0F;
        const float nz = x > 4.0F ? 0.0F : -0.03125F;
        return s::GroundSample{height, glm::vec3(nx, 1.0F, nz)};
    };
    g.paint = [](std::uint32_t channel, float x, float) -> std::optional<float> {
        if (channel != 1) return 0.0F;
        return x > 6.0F ? 1.0F : 0.0F;
    };
    return g;
}

[[nodiscard]] sp::Curve curve_of(sp::SplineKind kind, std::vector<glm::vec3> pts, bool closed, std::uint32_t gate_at) {
    sp::Spline spl;
    spl.kind = kind;
    spl.closed = closed;
    float w = 2.0F;
    for (std::size_t i = 0; i < pts.size(); ++i) {
        spl.points.push_back({pts[i], w, 0.0F, i == gate_at ? 1U : 0U});
        w += 0.5F;
    }
    auto c = sp::Curve::build(spl);
    EXPECT_TRUE(c.has_value());
    return c ? *c : sp::Curve{};
}

[[nodiscard]] s::ScatterStyle varied() {
    s::ScatterStyle st;
    st.scale_range = {0.7F, 1.3F};
    st.align_to_normal = 0.6F;
    st.base_offset = 0.25F;
    st.mirror = 0.5F;
    st.slope_deg = {0.0F, 60.0F};
    return st;
}

TEST(ScatterDeterminism, CurveDomains) {
    const sp::Curve path = curve_of(sp::SplineKind::centripetal_catmull_rom,
                                    {{0, 0, 0}, {6, 0.5F, 3}, {12, 1, 1}, {18, 0, 6}, {24, 2, 4}}, false, 2);
    const sp::Curve loop = curve_of(sp::SplineKind::cubic_bezier,
                                    {{0, 0, 0}, {4, 0, -3}, {9, 1, -2}, {10, 0, 3}, {11, 0, 8}, {3, 2, 9}}, true, 99);
    const s::ScatterGround ground = rolling_ground();
    s::ScatterMask keep_out;
    keep_out.kind = s::ScatterMaskKind::sphere;
    keep_out.centre = {12, 1, 1};
    keep_out.radius = 1.5F;
    s::ScatterMask gravel;
    gravel.kind = s::ScatterMaskKind::paint;
    gravel.mode = s::ScatterMaskMode::exclude;
    gravel.channel = 1;
    gravel.range = {0.5F, 1.0F};
    s::ScatterMaskSet masks;
    masks.entries.push_back({&keep_out, {}});

    Hasher h;
    for (const s::ScatterAlign align : {s::ScatterAlign::up, s::ScatterAlign::tangent, s::ScatterAlign::frame}) {
        for (const s::ScatterCurvePattern pattern : {s::ScatterCurvePattern::regular, s::ScatterCurvePattern::poisson}) {
            s::ScatterCurve c;
            c.pattern = pattern;
            c.align = align;
            c.spacing = 0.9F;
            c.min_spacing = 0.5F;
            c.jitter = 0.4F;
            c.phase = 0.3F;
            c.yaw_jitter_deg = 12.5F;
            c.skip_tags = 1;
            c.start_margin = 0.6F;
            c.bands = {{.across = {-0.5F, 0.5F}, .relative = true},
                       {.across = {1.25F, 1.75F}, .spacing_scale = 1.5F, .phase = 0.45F}};
            const s::ScatterCurveRange ranges[] = {
                {.curve = &path, .t0 = 0.0F, .t1 = path.max_param(), .key = 3, .drape = true},
                {.curve = &loop, .t0 = 0.0F, .t1 = loop.max_param(), .key = 4, .drape = false},
                {.curve = &loop, .t0 = 1.5F, .t1 = 2.5F, .key = 5, .node_a = 1, .node_b = 2, .drape = true}, // over the seam
            };
            h.placements(s::curve_placements(c, ranges, varied(), 77, ground, masks, 5000));
            c.fit_to_ends = true;
            c.start_margin = 0.0F;
            h.placements(s::curve_placements(c, ranges, varied(), 78, ground, {}, 5000));
        }
    }
    masks.entries.push_back({&gravel, {}});
    s::ScatterCurve c;
    c.spacing = 0.5F;
    const s::ScatterCurveRange whole{.curve = &path, .t0 = 0.0F, .t1 = path.max_param(), .key = 9};
    h.placements(s::curve_placements(c, std::span(&whole, 1), varied(), 79, ground, masks, 5000));
    EXPECT_HASH(h, 9125293623810614906);
}

TEST(ScatterDeterminism, SurfaceDomain) {
    s::SurfaceMesh m;
    // A tilted, irregular fan of triangles.
    m.positions = {{0, 0, 0}, {3, 0.5F, 0.25F}, {2.5F, 1, 2}, {0.5F, 2, 3}, {-2, 1.5F, 1}, {-1.5F, -1, -2}};
    m.indices = {0, 1, 2, 0, 2, 3, 0, 3, 4, 0, 4, 5, 0, 5, 1};
    glm::mat4 to_world(1.0F);
    to_world[0] = glm::vec4(0.8F, 0.0F, -0.6F, 0.0F);
    to_world[2] = glm::vec4(0.6F, 0.0F, 0.8F, 0.0F);
    to_world[3] = glm::vec4(-40.5F, 2.25F, 17.75F, 1.0F);
    Hasher h;
    for (const float spacing : {0.0F, 0.2F}) {
        s::ScatterSurface surf;
        surf.density = 25.0F;
        surf.min_spacing = spacing;
        surf.normal_deg = {spacing > 0.0F ? 100.0F : 0.0F, 180.0F}; // the fan faces down
        h.placements(s::surface_placements(surf, m, to_world, varied(), 5, {}, {}, 5000));
    }
    EXPECT_HASH(h, 12717693586904013226);
}

TEST(ScatterDeterminism, BrushLayer) {
    const s::ScatterGround ground = rolling_ground();
    using enum s::ScatterStrokeOp;
    const std::vector<s::ScatterStroke> strokes = {
        {.op = add, .centre = {0, 0}, .radius = 5.0F, .density = 1.2F, .seed = 1},
        {.op = add, .centre = {3.5F, -1.25F}, .radius = 3.0F, .density = 2.0F, .seed = 2},
        {.op = erase, .centre = {1, 1}, .radius = 2.0F, .strength = 0.6F, .seed = 3},
        {.op = add, .centre = {-4, 2.5F}, .radius = 2.5F, .density = 3.0F, .seed = 4},
    };
    std::vector<s::ScatterPlacement> layer;
    for (const s::ScatterStroke& st : strokes) {
        s::apply_stroke(layer, st, varied(), 0.4F, glm::vec3(10.5F, 0.0F, -3.25F), ground, {}, 10000);
    }
    Hasher h;
    h.placements(layer);
    EXPECT_HASH(h, 16106835234919413072);
}

} // namespace
} // namespace quat::test
