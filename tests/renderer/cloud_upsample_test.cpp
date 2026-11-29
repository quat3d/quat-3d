// The depth classes of the quarter-resolution clouds (#157): the C++ twin of
// lib/cloud_upsample.slang cloud_class_weight, which the composite's upsample
// and the temporal pass's history rejection use.

#include <gtest/gtest.h>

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
