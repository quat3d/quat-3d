// #598: the boxes the frame gives the radiance cache for what the voxel scene
// does not hold. More boxes than the cache takes keep the ones nearest the
// camera (#588 kept the first 128 in draw order, which for back-to-front
// transparents are the farthest); the ocean's surface band and the
// precipitation volume get boxes of their own. CPU-only.

#include <algorithm>
#include <cstddef>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/renderer/gi_lit_boxes.hpp"
#include "engine/renderer/precipitation_pass.hpp"

namespace {

namespace r = engine::renderer;

r::GiLitBox unit_box_at(float x) { return {{x, 0.0F, 0.0F}, {x + 1.0F, 1.0F, 1.0F}}; }

TEST(GiLitBoxes, DistanceIsZeroInsideAndEuclideanOutside) {
    const r::GiLitBox box{{0.0F, 0.0F, 0.0F}, {2.0F, 2.0F, 2.0F}};
    EXPECT_FLOAT_EQ(r::lit_box_distance(box, {1.0F, 1.0F, 1.0F}), 0.0F);
    EXPECT_FLOAT_EQ(r::lit_box_distance(box, {5.0F, 1.0F, 1.0F}), 3.0F);
    EXPECT_FLOAT_EQ(r::lit_box_distance(box, {5.0F, 6.0F, 1.0F}), 5.0F); // 3 along x, 4 along y
}

TEST(GiLitBoxes, WithinTheCapEveryBoxIsKeptInOrder) {
    std::vector<r::GiLitBox> boxes{unit_box_at(10.0F), unit_box_at(0.0F), unit_box_at(5.0F)};
    bool truncated = true;
    const auto kept = r::nearest_lit_boxes(boxes, {0.0F, 0.0F, 0.0F}, 3, &truncated);
    EXPECT_FALSE(truncated);
    ASSERT_EQ(kept.size(), 3U);
    EXPECT_FLOAT_EQ(kept[0].min.x, 10.0F);
    EXPECT_FLOAT_EQ(kept[1].min.x, 0.0F);
    EXPECT_FLOAT_EQ(kept[2].min.x, 5.0F);
}

// Boxes in the back-to-front order the transparents come in: the farthest
// first. The cap must drop the far ones, not the near ones.
TEST(GiLitBoxes, PastTheCapTheNearestToTheCameraSurvive) {
    std::vector<r::GiLitBox> boxes;
    for (int i = 0; i < 300; ++i) boxes.push_back(unit_box_at(300.0F - static_cast<float>(i)));
    bool truncated = false;
    const auto kept = r::nearest_lit_boxes(boxes, {0.0F, 0.5F, 0.5F}, r::gi_max_lit_boxes, &truncated);
    EXPECT_TRUE(truncated);
    ASSERT_EQ(kept.size(), r::gi_max_lit_boxes);
    float farthest = 0.0F;
    for (const r::GiLitBox& b : kept) farthest = std::max(farthest, b.min.x);
    // The 128 nearest of boxes at x = 1 .. 300 are those at x = 1 .. 128.
    EXPECT_LE(farthest, 128.0F);
    const auto nearest = std::count_if(kept.begin(), kept.end(),
                                       [](const r::GiLitBox& b) { return b.min.x <= 1.0F; });
    EXPECT_EQ(nearest, 1);
}

TEST(GiLitBoxes, TheOceanBandSpansTheWavesOverTheVolume) {
    const r::GiLitBox b = r::ocean_lit_box(2.0F, 3.0F, {-50.0F, -8.0F, -40.0F}, {50.0F, 30.0F, 40.0F});
    EXPECT_FLOAT_EQ(b.min.x, -50.0F);
    EXPECT_FLOAT_EQ(b.max.x, 50.0F);
    EXPECT_FLOAT_EQ(b.min.z, -40.0F);
    EXPECT_FLOAT_EQ(b.max.z, 40.0F);
    EXPECT_FLOAT_EQ(b.min.y, -1.0F);
    EXPECT_FLOAT_EQ(b.max.y, 5.0F);
    // A negative extent (bad input) still gives a band.
    const r::GiLitBox flat = r::ocean_lit_box(2.0F, -1.0F, {0.0F, 0.0F, 0.0F}, {1.0F, 1.0F, 1.0F});
    EXPECT_FLOAT_EQ(flat.min.y, 2.0F);
    EXPECT_FLOAT_EQ(flat.max.y, 2.0F);
}

TEST(GiLitBoxes, PrecipitationGivesTheTwoLayerBoxesOnlyWhileItFalls) {
    r::PrecipitationFrame f;
    f.camera = {10.0F, 2.0F, -5.0F};
    f.camera_forward = {0.0F, 0.0F, -1.0F};
    f.intensity = 0.0F;
    EXPECT_TRUE(r::precipitation_lit_boxes(f).empty());
    f.intensity = 0.6F;
    const auto boxes = r::precipitation_lit_boxes(f);
    ASSERT_EQ(boxes.size(), 2U);
    for (const r::GiLitBox& b : boxes) {
        EXPECT_GT(b.max.x, b.min.x);
        EXPECT_GT(b.max.y, b.min.y);
        EXPECT_GT(b.max.z, b.min.z);
        // Both are centred a third of their half width ahead of the camera:
        // the camera is inside.
        EXPECT_FLOAT_EQ(r::lit_box_distance(b, f.camera), 0.0F);
    }
    // The mid layer's box is the larger.
    EXPECT_GT(boxes[1].max.x - boxes[1].min.x, boxes[0].max.x - boxes[0].min.x);
}

} // namespace
