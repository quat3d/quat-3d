// scatter_system with the R9.5 domains: curve scatters reading splines (own,
// by id, and a curve network), surface scatters on primitives and resolved
// meshes, ScatterMasks, ScatterBrush undo, regeneration keys, and the codec
// round trip of scatter (curve / surface), scatter_masks and scatter_brush.

#include <cmath>
#include <memory>
#include <string>

#include <entt/entity/registry.hpp>
#include <glm/glm.hpp>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "engine/scene/component_json.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/scatter.hpp"
#include "engine/scene/spline.hpp"
#include "support/expect_ok.hpp"

namespace quat::test {
namespace {

namespace s = engine::scene;
using nlohmann::json;

entt::entity make(entt::registry& r, const glm::vec3& at = glm::vec3(0.0F)) {
    const entt::entity e = r.create();
    s::Transform t;
    t.local = glm::mat4(1.0F);
    t.local[3] = glm::vec4(at, 1.0F);
    t.world = t.local;
    r.emplace<s::Transform>(e, t);
    return e;
}

s::Spline line(const glm::vec3& a, const glm::vec3& b, std::uint32_t network = 0, std::uint32_t id = 0) {
    s::Spline sp;
    sp.kind = s::SplineKind::polyline;
    sp.follow_ground = false;
    sp.network = network;
    sp.id = id;
    sp.points = {{a, 2.0F, 0.0F, 0}, {b, 2.0F, 0.0F, 0}};
    return sp;
}

std::size_t count(const entt::registry& r, entt::entity e) {
    const auto* m = r.try_get<s::InstancedMesh>(e);
    return m != nullptr ? m->instances.size() : 0U;
}

TEST(ScatterSystemR95, CurveScatterAlongItsOwnSpline) {
    entt::registry r;
    const entt::entity e = make(r, {5, 0, 0});
    r.emplace<s::Spline>(e, line({0, 0, 0}, {20, 0, 0}));
    s::Scatter sc;
    sc.area = s::ScatterArea::curve;
    sc.curve.spacing = 2.0F;
    sc.random_yaw = false;
    sc.scale_range = {1.0F, 1.0F};
    r.emplace<s::Scatter>(e, sc);
    EXPECT_EQ(s::scatter_system(r, {}), 1U);
    ASSERT_EQ(count(r, e), 11U);
    // Instances are relative to the entity: world x = 5 + local.
    EXPECT_NEAR(r.get<s::InstancedMesh>(e).instances[0].position.x, 0.0F, 1e-5F);
    // Unchanged inputs: no regeneration; a spline edit regenerates.
    EXPECT_EQ(s::scatter_system(r, {}), 0U);
    r.get<s::Spline>(e).points[1].position.x = 30.0F;
    EXPECT_EQ(s::scatter_system(r, {}), 1U);
    EXPECT_EQ(count(r, e), 16U);
}

TEST(ScatterSystemR95, CurveScatterReadsOtherSplinesAndNetworks) {
    entt::registry r;
    const entt::entity path = make(r);
    r.emplace<s::Spline>(path, line({0, 0, 0}, {10, 0, 0}, 4, 1));
    const entt::entity spur = make(r);
    r.emplace<s::Spline>(spur, line({10, 0, 0}, {10, 0, 10}, 4, 2));
    const entt::entity fence = make(r);
    s::Scatter sc;
    sc.area = s::ScatterArea::curve;
    sc.curve.spacing = 2.5F;
    sc.curve.fit_to_ends = true;
    sc.curve.source = {.network = 4, .spline = 0};
    r.emplace<s::Scatter>(fence, sc);
    s::scatter_system(r, {});
    EXPECT_EQ(count(r, fence), 9U); // two edges of 5 posts, one shared corner
    // Only spline 2 of the network.
    r.get<s::Scatter>(fence).curve.source.spline = 2;
    s::scatter_system(r, {});
    EXPECT_EQ(count(r, fence), 5U);
    // By id, outside a network.
    r.get<s::Scatter>(fence).curve.source = {.network = 0, .spline = 1};
    s::scatter_system(r, {});
    EXPECT_EQ(count(r, fence), 5U);
    // Moving a referenced spline regenerates the scatter.
    r.get<s::Transform>(path).world[3].z = 3.0F;
    EXPECT_EQ(s::scatter_system(r, {}), 1U);
    // No match: nothing, with a warning.
    r.get<s::Scatter>(fence).curve.source = {.network = 0, .spline = 99};
    s::scatter_system(r, {});
    EXPECT_EQ(count(r, fence), 0U);
    EXPECT_NE(r.get<s::ScatterStatus>(fence).warning.find("no spline matches"), std::string::npos);
}

TEST(ScatterSystemR95, SurfaceScatterOnPrimitivesAndResolvedMeshes) {
    entt::registry r;
    const entt::entity e = make(r);
    s::Scatter sc;
    sc.area = s::ScatterArea::surface;
    sc.surface.mesh = "primitive:cube";
    sc.surface.density = 10.0F;
    sc.surface.normal_deg = {0.0F, 30.0F};
    r.emplace<s::Scatter>(e, sc);
    s::scatter_system(r, {});
    EXPECT_EQ(count(r, e), 10U); // the unit cube's top
    EXPECT_EQ(s::scatter_system(r, {}), 0U); // the built-in mesh is stable

    r.get<s::Scatter>(e).surface.mesh = "garden_wall";
    s::scatter_system(r, {});
    EXPECT_EQ(count(r, e), 0U);
    EXPECT_NE(r.get<s::ScatterStatus>(e).warning.find("unknown mesh"), std::string::npos);

    auto wall = std::make_shared<s::SurfaceMesh>();
    wall->positions = {{0, 0, 0}, {4, 0, 0}, {4, 2, 0}, {0, 2, 0}}; // faces +Z
    wall->indices = {0, 1, 2, 0, 2, 3};
    wall->revision = 1;
    s::ScatterSources sources;
    sources.mesh = [&](std::string_view id) -> std::shared_ptr<const s::SurfaceMesh> {
        return id == "garden_wall" ? wall : nullptr;
    };
    r.get<s::Scatter>(e).surface.normal_deg = {80.0F, 100.0F};
    s::scatter_system(r, {}, sources);
    EXPECT_EQ(count(r, e), 80U);
    EXPECT_EQ(s::scatter_system(r, {}, sources), 0U);
    wall->revision = 2; // the mesh changed
    EXPECT_EQ(s::scatter_system(r, {}, sources), 1U);
}

TEST(ScatterSystemR95, MasksAndBrushUndo) {
    entt::registry r;
    const entt::entity e = make(r, {0, 0, 0});
    s::ScatterBrush brush;
    brush.min_spacing = 0.5F;
    brush.strokes.push_back({.op = s::ScatterStrokeOp::add, .centre = {0, 0}, .radius = 5.0F, .density = 1.0F, .seed = 1});
    r.emplace<s::ScatterBrush>(e, brush);
    s::scatter_system(r, {});
    const auto first = r.get<s::InstancedMesh>(e).instances;
    ASSERT_GT(first.size(), 40U);

    r.get<s::ScatterBrush>(e).strokes.push_back(
        {.op = s::ScatterStrokeOp::erase, .centre = {0, 0}, .radius = 2.0F, .strength = 1.0F, .seed = 2});
    s::scatter_system(r, {});
    EXPECT_LT(count(r, e), first.size());
    // Undo = pop: exactly the first state again.
    r.get<s::ScatterBrush>(e).strokes.pop_back();
    s::scatter_system(r, {});
    const auto& again = r.get<s::InstancedMesh>(e).instances;
    ASSERT_EQ(again.size(), first.size());
    for (std::size_t i = 0; i < first.size(); ++i) {
        EXPECT_EQ(again[i].position, first[i].position);
        EXPECT_EQ(again[i].rotation, first[i].rotation);
        EXPECT_EQ(again[i].scale, first[i].scale);
    }

    // A path mask keeps the brush off a strip.
    const entt::entity path = make(r);
    r.emplace<s::Spline>(path, line({-10, 0, 0}, {10, 0, 0}, 0, 7));
    s::ScatterMasks masks;
    s::ScatterMask m;
    m.kind = s::ScatterMaskKind::curve;
    m.curve = {.network = 0, .spline = 7};
    m.distance = 1.0F;
    masks.masks.push_back(m);
    r.emplace<s::ScatterMasks>(e, masks);
    s::scatter_system(r, {});
    for (const auto& t : r.get<s::InstancedMesh>(e).instances) EXPECT_GT(std::abs(t.position.z), 1.0F);
    EXPECT_EQ(s::next_stroke_seed(r.get<s::ScatterBrush>(e)), s::next_stroke_seed(r.get<s::ScatterBrush>(e)));
    EXPECT_NE(s::next_stroke_seed(r.get<s::ScatterBrush>(e)), 0U);
}

// Removing one generator of an entity with both regenerates the other
// without it; removing the last one bakes. Both orders.
TEST(ScatterSystemR95, RemovingOneGeneratorRegeneratesTheOther) {
    const auto setup = [](entt::registry& r) {
        const entt::entity e = make(r);
        r.emplace<s::Spline>(e, line({0, 0, 0}, {20, 0, 0}));
        s::Scatter sc;
        sc.area = s::ScatterArea::curve;
        sc.curve.spacing = 2.0F; // 11 along the line
        r.emplace<s::Scatter>(e, sc);
        s::ScatterBrush b;
        b.min_spacing = 0.5F;
        b.strokes.push_back({.op = s::ScatterStrokeOp::add, .centre = {10, 8}, .radius = 2.0F, .density = 2.0F, .seed = 3});
        r.emplace<s::ScatterBrush>(e, b);
        s::scatter_system(r, {});
        return e;
    };
    {
        entt::registry r;
        const entt::entity e = setup(r);
        const std::size_t both = count(r, e);
        ASSERT_GT(both, 11U + 10U);
        ASSERT_TRUE(s::remove_component(r, e, "scatter_brush"));
        EXPECT_EQ(s::scatter_system(r, {}), 1U);
        EXPECT_EQ(count(r, e), 11U); // the scatter alone
        ASSERT_TRUE(s::remove_component(r, e, "scatter"));
        EXPECT_EQ(s::scatter_system(r, {}), 0U);
        EXPECT_EQ(count(r, e), 11U); // baked
    }
    {
        entt::registry r;
        const entt::entity e = setup(r);
        const std::size_t both = count(r, e);
        ASSERT_TRUE(s::remove_component(r, e, "scatter"));
        EXPECT_EQ(s::scatter_system(r, {}), 1U);
        EXPECT_EQ(count(r, e), both - 11U); // the strokes alone
        ASSERT_TRUE(s::remove_component(r, e, "scatter_brush"));
        EXPECT_EQ(s::scatter_system(r, {}), 0U);
        EXPECT_EQ(count(r, e), both - 11U); // baked
    }
}

TEST(ScatterSystemR95, CodecRoundTrip) {
    entt::registry r;
    const entt::entity e = make(r);
    const json in = {
        {"scatter",
         {{"area", "curve"},
          {"seed", 9},
          {"curve",
           {{"network", 3},
            {"spline", 2},
            {"pattern", "poisson"},
            {"spacing", 1.5},
            {"min_spacing", 1.0},
            {"jitter", 0.25},
            {"phase", 0.5},
            {"fit_to_ends", true},
            {"start_margin", 1.0},
            {"end_margin", 2.0},
            {"bands", {{{"across", {-1.0, 1.0}}, {"relative", true}, {"spacing_scale", 0.5}, {"phase", 0.25}}}},
            {"align", "frame"},
            {"yaw_jitter", 15.0},
            {"skip_tags", 4}}}}},
        {"scatter_masks",
         {{"masks",
           {{{"kind", "curve"}, {"mode", "exclude"}, {"network", 0}, {"spline", 7}, {"distance", 1.5}, {"width_factor", 1.0}},
            {{"kind", "polygon"}, {"mode", "include"}, {"polygon", {{0, 0}, {10, 0}, {10, 10}}}, {"distance", 0.5}},
            {{"kind", "box"}, {"mode", "exclude"}, {"centre", {1, 2, 3}}, {"half_extents", {2, 3, 4}}, {"yaw", 30.0}},
            {{"kind", "sphere"}, {"mode", "exclude"}, {"centre", {0, 0, 0}}, {"radius", 3.0}},
            {{"kind", "paint"}, {"mode", "include"}, {"channel", "soil"}, {"range", {0.25, 1.0}}}}}}},
        {"scatter_brush",
         {{"strokes",
           {{{"op", "add"}, {"centre", {1, 2}}, {"radius", 3.0}, {"density", 0.75}, {"seed", 11}},
            {{"op", "erase"}, {"centre", {0, 0}}, {"radius", 1.0}, {"strength", 0.5}, {"seed", 12}}}},
          {"min_spacing", 0.5},
          {"scale", {0.5, 1.5}}}}};
    for (const auto& [name, value] : in.items()) ASSERT_OK(s::apply_component(r, e, name, value, true));
    const s::Scatter& sc = r.get<s::Scatter>(e);
    EXPECT_EQ(sc.curve.source.network, 3U);
    EXPECT_EQ(sc.curve.align, s::ScatterAlign::frame);
    ASSERT_EQ(sc.curve.bands.size(), 1U);
    EXPECT_TRUE(sc.curve.bands[0].relative);
    EXPECT_EQ(r.get<s::ScatterMasks>(e).masks.size(), 5U);
    EXPECT_EQ(r.get<s::ScatterMasks>(e).masks[4].channel, 2U);
    EXPECT_EQ(r.get<s::ScatterBrush>(e).strokes[1].op, s::ScatterStrokeOp::erase);

    // encode -> decode on a fresh entity -> the same components.
    const json out = s::encode_components(r, e);
    entt::registry r2;
    const entt::entity e2 = make(r2);
    for (const char* name : {"scatter", "scatter_masks", "scatter_brush"}) {
        ASSERT_TRUE(out.contains(name)) << name;
        ASSERT_OK(s::apply_component(r2, e2, name, out[name], true));
    }
    EXPECT_EQ(r2.get<s::Scatter>(e2).curve, sc.curve);
    EXPECT_EQ(r2.get<s::ScatterMasks>(e2).masks, r.get<s::ScatterMasks>(e).masks);
    EXPECT_EQ(r2.get<s::ScatterBrush>(e2).strokes, r.get<s::ScatterBrush>(e).strokes);
    EXPECT_EQ(s::encode_components(r2, e2)["scatter_masks"], out["scatter_masks"]);

    // Surface form.
    ASSERT_OK(s::apply_component(r, e, "scatter",
                                 {{"area", "surface"}, {"surface", {{"mesh", "primitive:sphere"}, {"normal", {0, 45}}}}},
                                 true));
    EXPECT_EQ(s::encode_components(r, e)["scatter"]["surface"]["mesh"], "primitive:sphere");
}

TEST(ScatterSystemR95, CodecRejectsBadInput) {
    entt::registry r;
    const entt::entity e = make(r);
    const auto msg = [&](const char* name, const json& v) {
        auto res = s::apply_component(r, e, name, v, true);
        return res ? std::string("ok") : res.error().message;
    };
    EXPECT_EQ(msg("scatter", {{"curve", {{"spacing", 0}}}}), "scatter.curve.spacing: expected a number in [0.01, 10000]");
    EXPECT_EQ(msg("scatter", {{"curve", {{"bands", {{{"across", {1, -1}}}}}}}}),
              "scatter.curve.bands[0].across: expected [min, max] with min <= max");
    EXPECT_EQ(msg("scatter", {{"curve", {{"align", "sideways"}}}}),
              "scatter.curve.align: expected one of \"up\", \"tangent\", \"frame\"");
    EXPECT_EQ(msg("scatter", {{"curve", {{"spacing", 1}, {"min_spacing", 2}}}}),
              "scatter.curve.min_spacing: must not exceed spacing");
    EXPECT_EQ(msg("scatter_masks", {{"masks", {{{"kind", "polygon"}, {"polygon", {{0, 0}, {1, 1}}}}}}}),
              "scatter_masks.masks[0].polygon: needs at least 3 points");
    EXPECT_EQ(msg("scatter_masks", {{"masks", {{{"kind", "paint"}, {"channel", "lava"}}}}}),
              "scatter_masks.masks[0].channel: expected one of \"dirt\", \"gravel\", \"soil\", \"grass\"");
    EXPECT_EQ(msg("scatter_brush", {{"strokes", {{{"radius", -1}}}}}),
              "scatter_brush.strokes[0].radius: expected a number in [0.001, 1000]");
    EXPECT_EQ(msg("scatter_brush", {{"strokes", {{{"centre", {1}}}}}}),
              "scatter_brush.strokes[0].centre: expected [x, z] (finite, within 1000000)");
    EXPECT_FALSE(r.all_of<s::ScatterMasks>(e)); // nothing half-applied
}

} // namespace
} // namespace quat::test
