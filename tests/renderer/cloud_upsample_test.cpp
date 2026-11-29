// The depth classes of the quarter-resolution clouds (#157): the C++ twin of
// lib/cloud_upsample.slang cloud_class_weight, which the composite's upsample
// and the temporal pass's history rejection use.

#include <gtest/gtest.h>

#include <glm/glm.hpp>

#include "engine/renderer/cloud_reference.hpp"

namespace {

namespace cr = engine::renderer::cloud_reference;

} // namespace

TEST(CloudUpsample, SkyAndSurfacesAreSeparateClasses) {
    const float sky = cr::k_cloud_sky_limit_km;
    EXPECT_FLOAT_EQ(cr::class_weight(sky, sky), 1.0F);
    // A sky texel never stands for a surface pixel, nor the reverse,
    // whatever the distance.
    for (const float km : {0.001F, 0.3F, 5.0F, 200.0F, 0.49F * sky}) {
        EXPECT_FLOAT_EQ(cr::class_weight(sky, km), 0.0F) << km;
        EXPECT_FLOAT_EQ(cr::class_weight(km, sky), 0.0F) << km;
    }
}

TEST(CloudUpsample, SurfaceWeightFallsWithRelativeDistance) {
    EXPECT_FLOAT_EQ(cr::class_weight(3.0F, 3.0F), 1.0F);
    // Linear in the relative difference, 0 at k_cloud_class_range (25 %).
    EXPECT_NEAR(cr::class_weight(3.3F, 3.0F), 1.0F - 0.1F / cr::k_cloud_class_range, 1e-5F);
    EXPECT_NEAR(cr::class_weight(2.7F, 3.0F), 1.0F - 0.1F / cr::k_cloud_class_range, 1e-5F);
    EXPECT_FLOAT_EQ(cr::class_weight(3.75F, 3.0F), 0.0F);
    EXPECT_FLOAT_EQ(cr::class_weight(30.0F, 3.0F), 0.0F);
    // Scale-free: the same ratio weighs the same near and far.
    EXPECT_NEAR(cr::class_weight(0.33F, 0.3F), cr::class_weight(33.0F, 30.0F), 1e-5F);
}

// A lookup half a texel from a silhouette (f = 0.5 between a texel of the
// pixel's class and one of another) takes the matching texel alone: no
// share of the other class survives the renormalisation, as plain bilinear
// filtering would give it half.
TEST(CloudUpsample, TapWeightsDropTheOtherClass) {
    const float sky = cr::k_cloud_sky_limit_km;
    const glm::vec4 classes{0.3F, sky, 0.3F, sky}; // left column a wall, right the sky
    const glm::vec4 for_sky = cr::class_tap_weights({0.5F, 0.25F}, classes, sky);
    EXPECT_FLOAT_EQ(for_sky.x, 0.0F);
    EXPECT_FLOAT_EQ(for_sky.z, 0.0F);
    EXPECT_NEAR(for_sky.y, 0.75F, 1e-6F); // the right column's own bilinear split
    EXPECT_NEAR(for_sky.w, 0.25F, 1e-6F);
    const glm::vec4 for_wall = cr::class_tap_weights({0.5F, 0.25F}, classes, 0.3F);
    EXPECT_FLOAT_EQ(for_wall.y + for_wall.w, 0.0F);
    EXPECT_NEAR(for_wall.x + for_wall.z, 1.0F, 1e-6F);
    // Matching everywhere: plain bilinear weights.
    const glm::vec4 all_sky = cr::class_tap_weights({0.5F, 0.25F}, glm::vec4(sky), sky);
    EXPECT_NEAR(all_sky.x, 0.375F, 1e-6F);
    EXPECT_NEAR(all_sky.w, 0.125F, 1e-6F);
    // Nothing matches: all zero (the caller rejects the history or falls
    // back to the nearest texel of the class).
    EXPECT_EQ(cr::class_tap_weights({0.5F, 0.5F}, glm::vec4(0.3F), sky), glm::vec4(0.0F));
}

