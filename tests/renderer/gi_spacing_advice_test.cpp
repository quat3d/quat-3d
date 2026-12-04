// #442: the probe-spacing check. A room's free height at the camera is
// measured from the draws' world bounds; the warning fires when the probe
// spacing leaves fewer than four rows across it, once per spacing, and not
// where the rule holds, where there is no ceiling, or per frame.
// CPU-only (meshes with bounds, no GPU).

#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include "engine/asset/mesh_asset.hpp"
#include "engine/renderer/draw_batching.hpp"
#include "engine/renderer/gi_spacing_advice.hpp"

namespace {

namespace r = engine::renderer;
namespace a = engine::asset;

// gi-room's shell, as its box meshes: a floor top at y 0, a roof underside at
// 4 m (a 4 m high room), 8 x 8 m, and a thin wall.
struct Room {
    a::MeshAsset floor;
    a::MeshAsset roof;
    a::MeshAsset wall;
    Room() {
        floor.bounds = {{-8.0F, -0.5F, -8.0F}, {8.0F, 0.0F, 8.0F}};
        roof.bounds = {{-4.0F, 4.0F, -4.0F}, {4.0F, 4.4F, 4.0F}};
        wall.bounds = {{3.6F, 0.0F, -4.0F}, {4.0F, 4.0F, 4.0F}};
    }
    [[nodiscard]] std::vector<r::DrawItem> items(bool with_roof = true) const {
        std::vector<r::DrawItem> out;
        out.push_back({&floor, nullptr, glm::mat4(1.0F)});
        out.push_back({&wall, nullptr, glm::mat4(1.0F)});
        if (with_roof) out.push_back({&roof, nullptr, glm::mat4(1.0F)});
        return out;
    }
};

const glm::vec3 k_camera{0.0F, 1.5F, 0.0F};

TEST(GiSpacingAdvice, MeasuresTheFreeHeightAtTheCamera) {
    const Room room;
    const r::GiSpacingAdvice advice = r::gi_spacing_advice(room.items(), k_camera, 1.5F);
    ASSERT_TRUE(advice.measured);
    EXPECT_FLOAT_EQ(advice.free_height_m, 4.0F);
    EXPECT_NEAR(advice.rows, 4.0F / 1.5F, 1e-5F);
}

// The default 1.5 m in a 4 m room: 2.7 rows, too coarse; gi-room's 0.75 m: 5.3.
TEST(GiSpacingAdvice, FewerThanFourRowsIsTooCoarse) {
    const Room room;
    EXPECT_TRUE(r::gi_spacing_advice(room.items(), k_camera, 1.5F).too_coarse);
    EXPECT_FALSE(r::gi_spacing_advice(room.items(), k_camera, 0.75F).too_coarse);
    // Exactly four rows meets the rule.
    EXPECT_FALSE(r::gi_spacing_advice(room.items(), k_camera, 1.0F).too_coarse);
    EXPECT_TRUE(r::gi_spacing_advice(room.items(), k_camera, 1.01F).too_coarse);
}

TEST(GiSpacingAdvice, NoCeilingOrNoFloorMeansNothingToMeasure) {
    const Room room;
    // Open to the sky: no ceiling above the camera.
    EXPECT_FALSE(r::gi_spacing_advice(room.items(false), k_camera, 4.0F).measured);
    // Standing outside the footprint of every floor and roof.
    EXPECT_FALSE(r::gi_spacing_advice(room.items(), {20.0F, 1.5F, 0.0F}, 4.0F).measured);
    // A thin wall or a pillar is not a ceiling or a floor: narrower than a spacing.
    a::MeshAsset lamp;
    lamp.bounds = {{-0.1F, 2.0F, -0.1F}, {0.1F, 2.2F, 0.1F}};
    std::vector<r::DrawItem> items = room.items(false);
    items.push_back({&lamp, nullptr, glm::mat4(1.0F)});
    EXPECT_FALSE(r::gi_spacing_advice(items, k_camera, 1.5F).measured);
}

TEST(GiSpacingAdvice, UsesTheWorldBoundsOfTheInstance) {
    const Room room;
    // The same room raised 2 m by the roof's model matrix: 6 m of free height.
    std::vector<r::DrawItem> items = room.items();
    items.back().model = glm::translate(glm::mat4(1.0F), glm::vec3(0.0F, 2.0F, 0.0F));
    const r::GiSpacingAdvice advice = r::gi_spacing_advice(items, k_camera, 1.5F);
    ASSERT_TRUE(advice.measured);
    EXPECT_FLOAT_EQ(advice.free_height_m, 6.0F);
    EXPECT_FALSE(advice.too_coarse);
}

TEST(GiSpacingMonitor, WarnsOncePerSpacingAndNamesTheSetting) {
    const Room room;
    const std::vector<r::DrawItem> items = room.items();
    r::GiSpacingMonitor monitor;
    const auto first = monitor.check(items, k_camera, 1.5F);
    ASSERT_TRUE(first.has_value());
    EXPECT_NE(first->find("probe_spacing_m"), std::string::npos);
    EXPECT_NE(first->find("1.00 m"), std::string::npos) << *first; // 4 m / 4 rows
    // Not again: not on the next frames, nor at the periodic re-measure.
    for (unsigned frame = 0; frame < 3U * r::GiSpacingMonitor::k_recheck_frames; ++frame) {
        EXPECT_FALSE(monitor.check(items, k_camera, 1.5F).has_value()) << "frame " << frame;
    }
    // A fixed spacing is silent; changing to another too-coarse one warns again.
    EXPECT_FALSE(monitor.check(items, k_camera, 0.75F).has_value());
    EXPECT_TRUE(monitor.check(items, k_camera, 2.0F).has_value());
}

TEST(GiSpacingMonitor, DoesNotFireWhereTheRuleHolds) {
    const Room room;
    const std::vector<r::DrawItem> items = room.items();
    r::GiSpacingMonitor monitor;
    for (unsigned frame = 0; frame < 2U * r::GiSpacingMonitor::k_recheck_frames; ++frame) {
        EXPECT_FALSE(monitor.check(items, k_camera, 0.75F).has_value());
    }
}

// A scene loaded after the monitor started is measured at once (the number
// of draws changed), not at the next periodic re-measure.
TEST(GiSpacingMonitor, ASceneLoadIsMeasuredAtOnce) {
    const Room room;
    r::GiSpacingMonitor monitor;
    EXPECT_FALSE(monitor.check({}, k_camera, 1.5F).has_value()); // nothing loaded: nothing to measure
    const std::vector<r::DrawItem> items = room.items();
    EXPECT_TRUE(monitor.check(items, k_camera, 1.5F).has_value());
}

} // namespace
