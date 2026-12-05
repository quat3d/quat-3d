// #442: automatic probe spacing. The free height around the camera is
// measured over a neighbourhood (a table or a doorway under the camera does
// not move it), mapped onto a ladder of spacings with hysteresis, switched
// only after several agreeing measurements, and frozen for reproducible
// runs. CPU-only (meshes with bounds, no GPU).

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/asset/mesh_asset.hpp"
#include "engine/renderer/draw_batching.hpp"
#include "engine/renderer/gi_auto_spacing.hpp"

namespace {

namespace r = engine::renderer;
namespace a = engine::asset;

// A room `height` m high, 10 x 10 m, floor top at y 0, with a roof over all
// of it; or with a skylight (the roof in two halves, a gap between).
struct Room {
    a::MeshAsset floor;
    a::MeshAsset roof;
    a::MeshAsset roof_left;
    a::MeshAsset roof_right;
    explicit Room(float height) {
        floor.bounds = {{-5.0F, -0.5F, -5.0F}, {5.0F, 0.0F, 5.0F}};
        roof.bounds = {{-5.0F, height, -5.0F}, {5.0F, height + 0.3F, 5.0F}};
        roof_left.bounds = {{-5.0F, height, -5.0F}, {-1.0F, height + 0.3F, 5.0F}};
        roof_right.bounds = {{1.0F, height, -5.0F}, {5.0F, height + 0.3F, 5.0F}};
    }
    [[nodiscard]] std::vector<r::DrawItem> items() const {
        return {{&floor, nullptr, glm::mat4(1.0F)}, {&roof, nullptr, glm::mat4(1.0F)}};
    }
    [[nodiscard]] std::vector<r::DrawItem> items_with_skylight() const {
        return {{&floor, nullptr, glm::mat4(1.0F)},
                {&roof_left, nullptr, glm::mat4(1.0F)},
                {&roof_right, nullptr, glm::mat4(1.0F)}};
    }
};

const glm::vec3 k_camera{0.0F, 1.6F, 0.0F};

TEST(GiAutoSpacing, TheLadderFollowsTheFreeHeight) {
    // 5 rows: 4 m gets 0.75 m (5.3 rows), 2.5 m gets 0.5, 6 m gets 1.0, 8 m the default.
    EXPECT_EQ(r::pick_gi_spacing_rung(2.5F), 0);
    EXPECT_EQ(r::pick_gi_spacing_rung(1.0F), 0); // a closet: the finest rung
    EXPECT_EQ(r::pick_gi_spacing_rung(3.75F), 1);
    EXPECT_EQ(r::pick_gi_spacing_rung(4.0F), 1);
    EXPECT_EQ(r::pick_gi_spacing_rung(5.0F), 2);
    EXPECT_EQ(r::pick_gi_spacing_rung(6.0F), 2);
    EXPECT_EQ(r::pick_gi_spacing_rung(7.5F), 3);
    EXPECT_EQ(r::pick_gi_spacing_rung(40.0F), 3);
}

TEST(GiAutoSpacing, HysteresisKeepsTheRungNearABoundary) {
    // 3.75 m is the boundary between 0.5 and 0.75 (target 0.75).
    EXPECT_EQ(r::pick_gi_spacing_rung(3.7F, 0), 0);   // below it: 0.5 anyway
    EXPECT_EQ(r::pick_gi_spacing_rung(3.8F, 0), 0);   // just above: stays at 0.5
    EXPECT_EQ(r::pick_gi_spacing_rung(4.5F, 0), 1);   // clearly above (target 0.9 / 1.15 >= 0.75): moves
    EXPECT_EQ(r::pick_gi_spacing_rung(8.0F, 1), 2);   // 8 m from 0.75: one rung up (1.6 / 1.15 = 1.39 >= 1)
    EXPECT_EQ(r::pick_gi_spacing_rung(9.0F, 1), 3);   // 9 m: the default
    EXPECT_EQ(r::pick_gi_spacing_rung(3.7F, 1), 1);   // just below 0.75's threshold: stays at 0.75
    EXPECT_EQ(r::pick_gi_spacing_rung(3.2F, 1), 0);   // clearly below (0.64 < 0.75 * 0.9): moves
}

TEST(GiAutoSpacing, MeasuresTheMedianFreeHeightOverAnArea) {
    const Room room(4.0F);
    const r::GiFreeHeight h = r::measure_gi_free_height(room.items(), k_camera);
    ASSERT_TRUE(h.measured);
    EXPECT_FLOAT_EQ(h.height_m, 4.0F);
    EXPECT_EQ(h.columns, 25);
}

// A table under the camera (a box a metre across, 0.8 m tall) raises the
// floor under it for a column or four; the median stays the room's height.
TEST(GiAutoSpacing, ATableUnderTheCameraDoesNotMoveIt) {
    const Room room(4.0F);
    a::MeshAsset table;
    table.bounds = {{-0.5F, 0.0F, -0.5F}, {0.5F, 0.8F, 0.5F}};
    std::vector<r::DrawItem> items = room.items();
    items.push_back({&table, nullptr, glm::mat4(1.0F)});
    const r::GiFreeHeight h = r::measure_gi_free_height(items, k_camera);
    ASSERT_TRUE(h.measured);
    EXPECT_FLOAT_EQ(h.height_m, 4.0F);
}

// A skylight over the camera's own column: the column's height is the
// roof's far side, none; the neighbours keep the room.
TEST(GiAutoSpacing, ASkylightOverTheCameraDoesNotUnmeasureIt) {
    const Room room(4.0F);
    const r::GiFreeHeight h = r::measure_gi_free_height(room.items_with_skylight(), k_camera);
    ASSERT_TRUE(h.measured);
    EXPECT_FLOAT_EQ(h.height_m, 4.0F);
    EXPECT_LT(h.columns, 25); // the skylight's columns have no ceiling
}

TEST(GiAutoSpacing, OpenAirIsUnmeasured) {
    Room room(4.0F);
    std::vector<r::DrawItem> floor_only{{&room.floor, nullptr, glm::mat4(1.0F)}};
    EXPECT_FALSE(r::measure_gi_free_height(floor_only, k_camera).measured);
    EXPECT_FALSE(r::measure_gi_free_height({}, k_camera).measured);
}

TEST(GiAutoSpacing, AWideBoxIsNeededNotALamp) {
    Room room(4.0F);
    a::MeshAsset lamp;
    lamp.bounds = {{-0.1F, 2.0F, -0.1F}, {0.1F, 2.2F, 0.1F}};
    std::vector<r::DrawItem> items{{&room.floor, nullptr, glm::mat4(1.0F)},
                                   {&lamp, nullptr, glm::mat4(1.0F)}};
    EXPECT_FALSE(r::measure_gi_free_height(items, k_camera).measured);
}

TEST(GiAutoSpacing, AFinerSpacingKeepsTheVolumeWideEnough) {
    r::GiSettings s; // 16 probes across at the default
    const r::GiSettings fine = r::gi_settings_with_spacing(s, 0.75F);
    EXPECT_FLOAT_EQ(fine.probe_spacing_m, 0.75F);
    EXPECT_EQ(fine.probes_xz, 24); // 18 m / 0.75 m
    EXPECT_EQ(fine.probes_y, 11);  // 8 m / 0.75 m
    const r::GiSettings finest = r::gi_settings_with_spacing(s, 0.5F);
    EXPECT_EQ(finest.probes_xz, r::GiSettings::k_probes_xz.max);
    EXPECT_EQ(finest.probes_y, r::GiSettings::k_probes_y.max);
    // The default spacing leaves the counts alone, and larger counts are kept.
    EXPECT_EQ(r::gi_settings_with_spacing(s, 1.5F).probes_xz, 16);
    EXPECT_EQ(r::gi_settings_with_spacing(s, 1.5F).probes_y, 8);
    s.probes_xz = 30;
    s.probes_y = 14;
    EXPECT_EQ(r::gi_settings_with_spacing(s, 0.75F).probes_xz, 30);
    EXPECT_EQ(r::gi_settings_with_spacing(s, 0.75F).probes_y, 14);
}

TEST(GiAutoSpacing, AManualSpacingIsUsedAsIs) {
    const Room room(4.0F);
    r::GiAutoSpacing auto_spacing;
    r::GiSettings s;
    s.probe_spacing_m = 1.5F;
    const r::GiSettings out = auto_spacing.resolve(s, room.items(), k_camera, false);
    EXPECT_FLOAT_EQ(out.probe_spacing_m, 1.5F);
    EXPECT_EQ(out.probes_xz, s.probes_xz);
    EXPECT_FALSE(auto_spacing.status().automatic);
    EXPECT_FLOAT_EQ(auto_spacing.status().spacing_m, 1.5F);
}

TEST(GiAutoSpacing, AutoPicksFromTheRoomOnTheFirstFrame) {
    const Room room(4.0F);
    r::GiAutoSpacing auto_spacing;
    const r::GiSettings out = auto_spacing.resolve(r::GiSettings{}, room.items(), k_camera, false);
    EXPECT_FLOAT_EQ(out.probe_spacing_m, 0.75F);
    EXPECT_EQ(out.probes_xz, 24);
    EXPECT_TRUE(auto_spacing.status().automatic);
    EXPECT_TRUE(auto_spacing.status().measured);
    EXPECT_FLOAT_EQ(auto_spacing.status().free_height_m, 4.0F);
    EXPECT_FALSE(auto_spacing.status().frozen);
}

TEST(GiAutoSpacing, WithoutDrawsOrACeilingItIsTheDefault) {
    r::GiAutoSpacing auto_spacing;
    EXPECT_FLOAT_EQ(auto_spacing.resolve(r::GiSettings{}, {}, k_camera, false).probe_spacing_m, 1.5F);
    Room room(4.0F);
    std::vector<r::DrawItem> floor_only{{&room.floor, nullptr, glm::mat4(1.0F)}};
    EXPECT_FLOAT_EQ(auto_spacing.resolve(r::GiSettings{}, floor_only, k_camera, false).probe_spacing_m,
                    1.5F);
}

// Walking from a 4 m room into a 9 m hall: the rung changes only after the
// new height has been measured k_debounce times in a row (one measurement
// every k_measure_frames frames, the first on the frame the draws change).
TEST(GiAutoSpacing, ASwitchWaitsForAgreeingMeasurements) {
    const Room low(4.0F);
    const Room high(9.0F);
    r::GiAutoSpacing auto_spacing;
    const r::GiSettings s;
    EXPECT_FLOAT_EQ(auto_spacing.resolve(s, low.items(), k_camera, false).probe_spacing_m, 0.75F);
    std::vector<r::DrawItem> hall = high.items();
    hall.push_back({&low.floor, nullptr, glm::mat4(1.0F)}); // a different draw count
    const unsigned switch_call = (r::GiAutoSpacing::k_debounce - 1) * r::GiAutoSpacing::k_measure_frames;
    for (unsigned n = 0; n < switch_call + r::GiAutoSpacing::k_measure_frames; ++n) {
        const float spacing = auto_spacing.resolve(s, hall, k_camera, false).probe_spacing_m;
        EXPECT_FLOAT_EQ(spacing, n < switch_call ? 0.75F : 1.5F) << "call " << n;
    }
}

// Runs `frames` frames of `items` and returns the last spacing.
float run_frames(r::GiAutoSpacing& chooser, const std::vector<r::DrawItem>& items, unsigned frames,
                 bool reproducible = true, glm::vec3 camera = k_camera) {
    float spacing = 0.0F;
    for (unsigned f = 0; f < frames; ++f) {
        spacing = chooser.resolve(r::GiSettings{}, items, camera, reproducible).probe_spacing_m;
    }
    return spacing;
}

// A reproducible run chooses once the scene has loaded, then never again,
// whatever the camera sees later.
TEST(GiAutoSpacing, AReproducibleRunChoosesOnceAndFreezes) {
    const Room low(4.0F);
    const Room high(8.0F);
    r::GiAutoSpacing auto_spacing;
    const r::GiSettings s;
    // The scene is still loading: nothing chosen, nothing frozen.
    EXPECT_FLOAT_EQ(auto_spacing.resolve(s, {}, k_camera, true).probe_spacing_m, 1.5F);
    EXPECT_FALSE(auto_spacing.status().frozen);
    // The first measurement picks, a second agreeing one freezes it.
    EXPECT_FLOAT_EQ(auto_spacing.resolve(s, low.items(), k_camera, true).probe_spacing_m, 0.75F);
    EXPECT_FALSE(auto_spacing.status().frozen);
    run_frames(auto_spacing, low.items(), r::GiAutoSpacing::k_measure_frames);
    EXPECT_TRUE(auto_spacing.status().frozen);
    for (unsigned f = 0; f < 10 * r::GiAutoSpacing::k_measure_frames; ++f) {
        EXPECT_FLOAT_EQ(auto_spacing.resolve(s, high.items(), {3.0F, 1.6F, 2.0F}, true).probe_spacing_m,
                        0.75F);
    }
}

// The first frames with draws can be a partial scene: only the floor has
// loaded. That must neither freeze at the default nor at the wrong rung.
TEST(GiAutoSpacing, AReproducibleRunDoesNotFreezeOnAPartialScene) {
    const Room room(4.0F);
    r::GiAutoSpacing auto_spacing;
    const std::vector<r::DrawItem> floor_only{{&room.floor, nullptr, glm::mat4(1.0F)}};
    // The floor alone, for a few measure periods (fewer than the open-air settle).
    EXPECT_FLOAT_EQ(run_frames(auto_spacing, floor_only, 3 * r::GiAutoSpacing::k_measure_frames), 1.5F);
    EXPECT_FALSE(auto_spacing.status().frozen);
    EXPECT_FALSE(auto_spacing.status().measured);
    // The roof arrives (a new draw count): measured, picked, not yet frozen ...
    EXPECT_FLOAT_EQ(run_frames(auto_spacing, room.items(), 1), 0.75F);
    EXPECT_TRUE(auto_spacing.status().measured);
    EXPECT_FALSE(auto_spacing.status().frozen);
    // ... frozen once the answer holds.
    EXPECT_FLOAT_EQ(run_frames(auto_spacing, room.items(), r::GiAutoSpacing::k_measure_frames), 0.75F);
    EXPECT_TRUE(auto_spacing.status().frozen);
}

// Draws that keep arriving keep it open; open air that stays put freezes at the default.
TEST(GiAutoSpacing, AReproducibleRunFreezesOpenAirOnceItHasSettled) {
    const Room room(4.0F);
    r::GiAutoSpacing auto_spacing;
    const std::vector<r::DrawItem> floor_only{{&room.floor, nullptr, glm::mat4(1.0F)}};
    run_frames(auto_spacing, floor_only,
               (r::GiAutoSpacing::k_unmeasured_settle - 1) * r::GiAutoSpacing::k_measure_frames);
    EXPECT_FALSE(auto_spacing.status().frozen);
    EXPECT_FLOAT_EQ(run_frames(auto_spacing, floor_only, 2 * r::GiAutoSpacing::k_measure_frames), 1.5F);
    EXPECT_TRUE(auto_spacing.status().frozen);
    EXPECT_FLOAT_EQ(run_frames(auto_spacing, room.items(), 5), 1.5F); // frozen: the roof changes nothing
}

// 0.5 m would need 32 x 16 x 32 probes a cascade: the budget keeps the room at 0.75 m.
TEST(GiAutoSpacing, TheProbeBudgetHoldsTheFinestRungBack) {
    const Room closet(2.5F); // 2.5 m wants 0.5 m
    r::GiAutoSpacing auto_spacing;
    const r::GiSettings out = auto_spacing.resolve(r::GiSettings{}, closet.items(), k_camera, false);
    EXPECT_FLOAT_EQ(out.probe_spacing_m, 0.75F);
    EXPECT_TRUE(auto_spacing.status().limited);
    EXPECT_FLOAT_EQ(auto_spacing.status().wanted_spacing_m, 0.5F);
    EXPECT_FLOAT_EQ(auto_spacing.status().spacing_m, 0.75F);
    EXPECT_LE(r::gi_cost(out).probes_per_cascade, r::k_gi_auto_max_probes);
    // A 4 m room is not limited.
    r::GiAutoSpacing other;
    const Room room(4.0F);
    EXPECT_FLOAT_EQ(other.resolve(r::GiSettings{}, room.items(), k_camera, false).probe_spacing_m, 0.75F);
    EXPECT_FALSE(other.status().limited);
}

// The cost of every rung the chooser can emit, for the docs and the budget.
TEST(GiAutoSpacing, EveryRungOnTheLadderFitsTheBudgetOrIsTheCoarsest) {
    std::uint64_t previous = 0;
    for (const float spacing : r::k_gi_spacing_ladder) {
        const r::GiCost cost = r::gi_cost(r::gi_settings_with_spacing(r::GiSettings{}, spacing));
        EXPECT_GT(cost.rays_per_frame, 0U);
        if (previous != 0) EXPECT_LE(cost.probes_per_cascade, previous) << spacing; // coarser: not more
        previous = cost.probes_per_cascade;
    }
    EXPECT_EQ(r::gi_cost(r::gi_settings_with_spacing(r::GiSettings{}, 0.5F)).probes_per_cascade, 16384U);
    EXPECT_EQ(r::gi_cost(r::gi_settings_with_spacing(r::GiSettings{}, 0.75F)).probes_per_cascade, 6336U);
}

// The same scene gives the same spacing and settings every time.
TEST(GiAutoSpacing, IsDeterministic) {
    const Room room(4.0F);
    r::GiAutoSpacing one;
    r::GiAutoSpacing two;
    const r::GiSettings s;
    const r::GiSettings a1 = one.resolve(s, room.items(), k_camera, true);
    const r::GiSettings a2 = two.resolve(s, room.items(), k_camera, true);
    EXPECT_FLOAT_EQ(a1.probe_spacing_m, a2.probe_spacing_m);
    EXPECT_EQ(a1.probes_xz, a2.probes_xz);
    EXPECT_EQ(one.status().rung, two.status().rung);
}

TEST(GiAutoSpacing, TheSettingsFallBackToTheDefaultWhereAutoIsNotResolved) {
    r::GiSettings s; // auto
    EXPECT_TRUE(s.auto_spacing());
    EXPECT_FLOAT_EQ(s.spacing_m(), 1.5F);
    EXPECT_FLOAT_EQ(s.sanitized().probe_spacing_m, 0.0F);
    s.probe_spacing_m = 0.1F; // below the range: clamped, still manual
    EXPECT_FALSE(s.auto_spacing());
    EXPECT_FLOAT_EQ(s.spacing_m(), r::GiSettings::k_spacing_m.min);
    s.probe_spacing_m = -2.0F; // nonsense: auto
    EXPECT_TRUE(s.auto_spacing());
}

} // namespace
