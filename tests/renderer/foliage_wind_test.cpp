// Foliage wind bending (R14.2), CPU side: the reference bend
// (engine/renderer/foliage_wind.hpp) and how the frame builds its records.
// The GPU twin is compared in tests/render/foliage_wind_gpu_test.cpp.

#include <algorithm>
#include <array>
#include <cmath>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include "engine/asset/mesh_asset.hpp"
#include "engine/renderer/draw_batching.hpp"
#include "engine/renderer/foliage_wind.hpp"
#include "engine/renderer/foliage_wind_pass.hpp"
#include "engine/weather/wind_field.hpp"

namespace {

namespace r = engine::renderer;

r::FoliageWindSettings tree_settings() {
    r::FoliageWindSettings s;
    s.bend = 0.05F;
    s.branch = 0.1F;
    s.sway = 0.4F;
    s.frequency_hz = 0.35F;
    s.flutter = 0.04F;
    s.flutter_hz = 1.6F;
    return s;
}

// A 10 m tree with a 3 m crown rooted at the origin, up +Y.
r::FoliageWindDraw tree(const r::FoliageWindSettings& s = tree_settings()) {
    return r::make_foliage_wind_draw(s, glm::vec3(0.0F), glm::vec3(0.0F, 1.0F, 0.0F), 10.0F, 3.0F);
}

r::InstanceWindSample wind_x(float speed, float t) { return {speed, 0.0F, 1.0F, t}; }

} // namespace

TEST(FoliageWind, BendShapeIsACantilever) {
    EXPECT_FLOAT_EQ(r::foliage_bend_shape(0.0F), 0.0F);
    EXPECT_FLOAT_EQ(r::foliage_bend_shape(1.0F), 1.0F);
    // Zero slope at the root, rising monotonically.
    EXPECT_LT(r::foliage_bend_shape(0.01F), 1e-3F);
    float last = 0.0F;
    for (int i = 1; i <= 20; ++i) {
        const float v = r::foliage_bend_shape(static_cast<float>(i) / 20.0F);
        EXPECT_GT(v, last);
        last = v;
    }
}

TEST(FoliageWind, SmoothWaveStaysInRangeAndIsPeriodic) {
    for (int i = 0; i < 100; ++i) {
        const float x = static_cast<float>(i) * 0.0731F - 2.0F;
        const float w = r::foliage_smooth_wave(x);
        EXPECT_GE(w, -1.0F);
        EXPECT_LE(w, 1.0F);
        EXPECT_NEAR(w, r::foliage_smooth_wave(x + 1.0F), 1e-4F);
    }
}

TEST(FoliageWind, StillWithoutWindOrSettings) {
    const glm::mat4 model = glm::translate(glm::mat4(1.0F), glm::vec3(5.0F, 2.0F, -3.0F));
    const glm::vec3 p(1.0F, 7.0F, 0.5F);
    const glm::vec3 placed(model * glm::vec4(p, 1.0F));
    EXPECT_EQ(r::foliage_wind_position(tree(), model, p, wind_x(0.0F, 3.0F)), placed);
    EXPECT_EQ(r::foliage_wind_position(r::FoliageWindDraw{}, model, p, wind_x(12.0F, 3.0F)),
              placed);
    EXPECT_FALSE(r::FoliageWindDraw{}.moves());
}

TEST(FoliageWind, RootAndGroundStayPut) {
    const r::FoliageWindDraw d = tree();
    for (float t : {0.0F, 1.3F, 7.9F}) {
        const glm::vec3 root = r::foliage_wind_position(d, glm::mat4(1.0F), glm::vec3(0.0F),
                                                        wind_x(20.0F, t));
        EXPECT_NEAR(glm::length(root), 0.0F, 1e-6F);
        // The sunk trunk below the root does not move either.
        const glm::vec3 sunk(0.1F, -0.4F, 0.0F);
        EXPECT_NEAR(glm::length(r::foliage_wind_position(d, glm::mat4(1.0F), sunk,
                                                         wind_x(20.0F, t)) -
                                sunk),
                    0.0F, 1e-6F);
    }
}

// The main bend alone (no sway, no detail) keeps every vertex's distance
// from the root and moves the crown downwind, by drag ~ speed^2.
TEST(FoliageWind, MainBendPreservesLengthAndGrowsWithDrag) {
    r::FoliageWindSettings s;
    s.bend = 0.05F;
    const r::FoliageWindDraw d = tree(s);
    const glm::vec3 tip(0.0F, 10.0F, 0.0F);
    const glm::vec3 slow = r::foliage_wind_position(d, glm::mat4(1.0F), tip, wind_x(5.0F, 0.0F));
    const glm::vec3 fast = r::foliage_wind_position(d, glm::mat4(1.0F), tip, wind_x(10.0F, 0.0F));
    EXPECT_NEAR(glm::length(slow), 10.0F, 1e-4F);
    EXPECT_NEAR(glm::length(fast), 10.0F, 1e-4F);
    EXPECT_GT(slow.x, 0.0F); // downwind
    EXPECT_NEAR(slow.z, 0.0F, 1e-5F);
    EXPECT_LT(fast.y, slow.y); // bent further, the crown drops
    // Drag: twice the speed bends ~4x (softly saturated, so a bit less).
    EXPECT_GT(fast.x / slow.x, 3.0F);
    EXPECT_LT(fast.x / slow.x, 4.0F);
    // A storm saturates: the tip never deflects past the cap.
    const glm::vec3 storm =
        r::foliage_wind_position(d, glm::mat4(1.0F), tip, wind_x(200.0F, 0.0F));
    EXPECT_LE(storm.x, 10.0F * r::k_foliage_max_deflection + 1e-3F);
}

// Every part of a plant bends about the plant's root: a vertex of a part
// placed with a local transform lands where the same world point of a part
// without one lands.
TEST(FoliageWind, PartsWithLocalTransformsBendTogether) {
    const r::FoliageWindSettings s = tree_settings();
    const engine::asset::Aabb box{{-3.0F, -0.5F, -3.0F}, {3.0F, 10.0F, 3.0F}};
    const glm::mat4 local = glm::rotate(glm::translate(glm::mat4(1.0F), glm::vec3(0.5F, 4.0F, 0.2F)),
                                        0.7F, glm::vec3(0.0F, 1.0F, 0.0F)) *
                            glm::scale(glm::mat4(1.0F), glm::vec3(1.3F));
    const r::FoliageWindDraw whole = r::make_foliage_wind_part(s, box, glm::mat4(1.0F));
    const r::FoliageWindDraw part = r::make_foliage_wind_part(s, box, local);
    ASSERT_TRUE(part.moves());
    const glm::mat4 placement = glm::rotate(glm::translate(glm::mat4(1.0F), {40.0F, 2.0F, -7.0F}),
                                            1.1F, glm::vec3(0.0F, 1.0F, 0.0F)) *
                                glm::scale(glm::mat4(1.0F), glm::vec3(1.2F));
    for (const glm::vec3 p : {glm::vec3(0.3F, 0.2F, -0.4F), glm::vec3(-1.0F, 1.5F, 0.8F)}) {
        const glm::vec3 model_point(local * glm::vec4(p, 1.0F));
        for (float t : {0.0F, 2.5F, 11.0F}) {
            const r::InstanceWindSample w = wind_x(14.0F, t);
            const glm::vec3 a = r::foliage_wind_position(part, placement * local, p, w);
            const glm::vec3 b = r::foliage_wind_position(whole, placement, model_point, w);
            // Main bend, branches and flutter alike: the phases live in the
            // plant's frame, not the part's.
            EXPECT_NEAR(glm::length(a - b), 0.0F, 5e-4F);
            EXPECT_GT(glm::length(a - glm::vec3(placement * glm::vec4(model_point, 1.0F))), 0.05F);
        }
    }
}

// The reach bounds every vertex's motion (culling pads by it).
TEST(FoliageWind, ReachBoundsTheMotion) {
    const r::FoliageWindDraw d = tree();
    const float reach = r::foliage_wind_reach(d);
    float worst = 0.0F;
    for (int i = 0; i < 400; ++i) {
        const float a = static_cast<float>(i) * 0.37F;
        const glm::vec3 p(3.0F * std::cos(a) * std::fmod(a, 1.0F), std::fmod(a * 3.1F, 10.0F),
                          3.0F * std::sin(a) * std::fmod(a, 1.0F));
        for (float speed : {3.0F, 12.0F, 40.0F, 90.0F}) {
            const glm::vec3 q = r::foliage_wind_position(d, glm::mat4(1.0F), p,
                                                         wind_x(speed, a * 0.71F));
            worst = std::max(worst, glm::length(q - p));
        }
    }
    EXPECT_GT(worst, 0.5F);
    EXPECT_LE(worst, reach);
    const engine::asset::Aabb grown =
        r::foliage_wind_bounds({{-1.0F, 0.0F, -1.0F}, {1.0F, 10.0F, 1.0F}}, d);
    EXPECT_NEAR(grown.max.x, 1.0F + reach, 1e-4F);
}

TEST(FoliageWind, TuningScalesAndDisables) {
    const r::FoliageWindSettings s = tree_settings();
    r::FoliageWindTuning t;
    t.bend_scale = 2.0F;
    t.detail_scale = 0.5F;
    const r::FoliageWindSettings a = r::tuned(s, t, 1.5F);
    EXPECT_FLOAT_EQ(a.bend, s.bend * 3.0F);
    EXPECT_FLOAT_EQ(a.branch, s.branch * 0.75F);
    EXPECT_FLOAT_EQ(a.flutter, s.flutter * 0.75F);
    t.enabled = false;
    EXPECT_FALSE(r::tuned(s, t).moves());
    EXPECT_FALSE(r::tuned(s, r::FoliageWindTuning{}, 0.0F).moves());
}

// Detail motion ships off (#584: per-vertex phases shear leaf cards): the
// default tuning keeps the main bend and sway and zeroes branch and flutter,
// and detail_scale turns them back on.
TEST(FoliageWind, DetailMotionIsOffByDefault) {
    const r::FoliageWindSettings s = tree_settings();
    ASSERT_GT(s.branch, 0.0F);
    ASSERT_GT(s.flutter, 0.0F);
    const r::FoliageWindSettings shipped = r::tuned(s, r::FoliageWindTuning{});
    EXPECT_FLOAT_EQ(shipped.bend, s.bend);
    EXPECT_FLOAT_EQ(shipped.sway, s.sway);
    EXPECT_FLOAT_EQ(shipped.branch, 0.0F);
    EXPECT_FLOAT_EQ(shipped.flutter, 0.0F);
    EXPECT_TRUE(shipped.moves());
    r::FoliageWindTuning on;
    on.detail_scale = 1.0F;
    const r::FoliageWindSettings detailed = r::tuned(s, on);
    EXPECT_FLOAT_EQ(detailed.branch, s.branch);
    EXPECT_FLOAT_EQ(detailed.flutter, s.flutter);
}

// Last frame's time stays continuous with this frame's across the wrap.
TEST(FoliageWind, WindTimeWrapsContinuously) {
    const engine::weather::WindFieldParams p;
    const double period = r::k_foliage_wind_period_s;
    const r::FoliageWindInput in = r::make_foliage_wind_input(p, p, period + 0.01, period - 0.02);
    EXPECT_NEAR(in.frame.time.x, 0.01F, 1e-4F);
    EXPECT_NEAR(in.frame.time.y, -0.02F, 1e-4F);
    EXPECT_TRUE(in.enabled);
}

// Only bending draws get records; equal records are shared, and the work
// list holds exactly the bending draws' instances. A draw that would pass
// the budget stays still, whole.
TEST(FoliageWind, LayoutListsBendingInstancesWithinTheBudget) {
    r::InstancedDrawList list;
    list.instances.resize(7);
    const r::FoliageWindDraw a = tree();
    r::FoliageWindSettings other = tree_settings();
    other.bend = 0.1F;
    const r::FoliageWindDraw b = tree(other);
    list.draws.push_back(r::InstancedDraw{.first_instance = 0, .instance_count = 2});
    list.draws.back().wind = a;
    list.draws.push_back(r::InstancedDraw{.first_instance = 2, .instance_count = 2});
    list.draws.push_back(r::InstancedDraw{.first_instance = 4, .instance_count = 1});
    list.draws.back().wind = b;
    list.draws.push_back(r::InstancedDraw{.first_instance = 5, .instance_count = 2});
    list.draws.back().wind = a;
    const r::FoliageWindLayout l = r::foliage_wind_layout(list);
    ASSERT_EQ(l.draws.size(), 2U);
    EXPECT_EQ(l.draw_index, (std::vector<std::uint32_t>{0, r::foliage_wind_none, 1, 0}));
    EXPECT_EQ(l.work, (std::vector<r::FoliageWindWork>{{0, 0}, {1, 0}, {4, 1}, {5, 0}, {6, 0}}));
    EXPECT_EQ(l.skipped, 0U);

    const r::FoliageWindLayout tight = r::foliage_wind_layout(list, 3);
    EXPECT_EQ(tight.draw_index,
              (std::vector<std::uint32_t>{0, r::foliage_wind_none, 1, r::foliage_wind_none}));
    EXPECT_EQ(tight.work.size(), 3U);
    EXPECT_EQ(tight.skipped, 2U);
}

// Draws that bend differently never batch together.
TEST(FoliageWind, BatchingKeepsDifferentWindApart) {
    const engine::asset::MeshAsset mesh;
    std::array<r::DrawItem, 3> items{};
    for (auto& it : items) it.mesh = &mesh;
    items[1].wind = tree();
    items[2].wind = tree();
    const r::InstancedDrawList list = r::batch_draws(items);
    ASSERT_EQ(list.draws.size(), 2U);
    EXPECT_EQ(list.draws[0].instance_count, 1U);
    EXPECT_FALSE(list.draws[0].wind.moves());
    EXPECT_EQ(list.draws[1].instance_count, 2U);
    EXPECT_TRUE(list.draws[1].wind.moves());
}
