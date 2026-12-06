// The precipitation frame's snow look (#669), CPU side: the haze extinction
// and the flake size packed for the draw pass.

#include <cmath>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/renderer/precipitation_pass.hpp"

namespace {

namespace r = engine::renderer;

TEST(PrecipitationFrame, HeavySnowHazeIsAboutFiveHundredMetres) {
    // Koschmieder: sigma = 3.912 / V. Heavy snow's V is ~493 m (it was 250 m,
    // k = 0.0156 /m, a milky veil over the frame).
    const float k = r::precipitation_extinction(1.0F, 1.0F);
    EXPECT_NEAR(3.912F / k, 493.0F, 5.0F);
    EXPECT_LT(k, 0.009F);
    EXPECT_GT(k, 0.006F);
}

TEST(PrecipitationFrame, RainHazeIsUnchangedAndSnowIsNeverDenserThanBefore) {
    EXPECT_NEAR(3.912F / r::precipitation_extinction(1.0F, 0.0F), 1000.0F, 20.0F); // 1 km in a downpour
    EXPECT_FLOAT_EQ(r::precipitation_extinction(0.0F, 1.0F), 0.0F);
    // Visibility falls with intensity, and snow is thicker than rain at the same intensity.
    float prev = 0.0F;
    for (float i = 0.1F; i <= 1.0F; i += 0.1F) {
        const float k = r::precipitation_extinction(i, 1.0F);
        EXPECT_GT(k, prev);
        EXPECT_GT(k, r::precipitation_extinction(i, 0.0F));
        EXPECT_LT(k, 0.0156F);
        prev = k;
    }
}

TEST(PrecipitationFrame, FlakesKeepTheirSizeMultiplierAndTheHazeIsPacked) {
    r::PrecipitationFrame f;
    f.camera = {0.0F, 1.7F, 0.0F};
    f.extent = {96, 64};
    f.intensity = 1.0F;
    f.snow_share = 1.0F;
    f.temperature_c = -5.0F;
    const r::PrecipitationFrameGpu g = r::pack_precipitation_frame(f, 0);
    EXPECT_FLOAT_EQ(g.look.y, 5.0F) << "flake size multiplier: true-size flakes vanish at third-person distances";
    EXPECT_FLOAT_EQ(g.far.x, r::precipitation_extinction(1.0F, 1.0F));
}

} // namespace
