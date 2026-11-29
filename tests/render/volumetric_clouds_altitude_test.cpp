// The cloud march from the camera's altitude (R13.4; #223): a camera below
// the layer sees it overhead only, one inside it is surrounded (cloud in
// every direction, up and down), and one above it looks down on the layer's
// top with clear sky overhead. Ground-level views start at the sky's 200 m
// view height, as before.

#include <cstdint>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/volumetrics_harness.hpp"

namespace {

using quat::test::HostImage;
using quat::test::VolumetricsHarness;
using quat::test::VolumetricsScene;

// A dense deck (coverage 1, four times the default extinction; default
// shell 1.5-4 km, stratiform at full coverage so its tops are at ~2.6 km)
// seen level, from `y_m`. The weather map still breaks the deck up near the
// camera (coverage vs carve, #212), so the bounds below leave room for the
// holes; the old march (always from 200 m) gave exactly 1 below the horizon.
[[nodiscard]] VolumetricsScene deck_from(float y_m) {
    VolumetricsScene s;
    s.clouds.coverage = 1.0F;
    s.clouds.type = 0.3F;
    s.clouds.density *= 4.0F;
    s.clouds.cirrus_coverage = 0.0F;
    s.camera = {0.0F, y_m, 0.0F};
    s.target = s.camera + glm::vec3(0.0F, 0.0F, -10.0F);
    return s;
}

// Mean transmittance of the rows [y0, y1) of the cloud image.
[[nodiscard]] float rows_transmittance(const HostImage& c, std::uint32_t y0, std::uint32_t y1) {
    double sum = 0.0;
    std::size_t n = 0;
    for (std::uint32_t y = y0; y < y1; ++y) {
        for (std::uint32_t x = 0; x < c.extent.width; ++x) {
            sum += c.rgba16f(x, y).a;
            ++n;
        }
    }
    return static_cast<float>(sum / static_cast<double>(n));
}

struct Halves {
    float upper = 1.0F; // the top quarter of the view (looking up)
    float lower = 1.0F; // the bottom quarter (looking down)
};

[[nodiscard]] Halves render_halves(quat::test::GpuContext& g, const VolumetricsScene& s) {
    auto h = VolumetricsHarness::create(g);
    EXPECT_TRUE(h.has_value());
    if (!h) return {};
    HostImage last;
    for (std::uint64_t f = 0; f < 8; ++f) {
        auto out = (*h)->render(s, f, 0.0F);
        EXPECT_TRUE(out.has_value());
        if (!out) return {};
        last = out->clouds;
    }
    const std::uint32_t q = last.extent.height / 4;
    return {rows_transmittance(last, 0, q), rows_transmittance(last, last.extent.height - q,
                                                               last.extent.height)};
}

} // namespace

TEST(GpuVolumetricCloudsAltitude, BelowTheLayerOnlyTheSkyIsCloudy) {
    QUAT_REQUIRE_GPU(g);
    const Halves v = render_halves(*g, deck_from(2.0F));
    EXPECT_LT(v.upper, 0.5F) << "the deck overhead";
    EXPECT_FLOAT_EQ(v.lower, 1.0F) << "no cloud below the horizon from the ground";
}

TEST(GpuVolumetricCloudsAltitude, InsideTheLayerCloudSurroundsTheCamera) {
    QUAT_REQUIRE_GPU(g);
    // At full coverage the deck is stratiform: its profile tops out at
    // ~45 % of the 2.5 km shell (lib/clouds.slang cloud_height_profile), so
    // 1.8 km (12 % up) is inside it.
    const Halves v = render_halves(*g, deck_from(1800.0F));
    EXPECT_LT(v.upper, 0.85F) << "cloud above";
    EXPECT_LT(v.lower, 0.85F) << "and below: the camera is inside the deck";
}

TEST(GpuVolumetricCloudsAltitude, AboveTheLayerItLiesBelow) {
    QUAT_REQUIRE_GPU(g);
    const Halves v = render_halves(*g, deck_from(5500.0F)); // 1.5 km over the top
    EXPECT_FLOAT_EQ(v.upper, 1.0F) << "clear sky above the deck";
    EXPECT_LT(v.lower, 0.5F) << "the deck's top below";
}

// The cirrus sheet (R27.4): met where the ray from the camera's own altitude
// crosses it, so a camera above it (an airliner at 11 km over 9 km cirrus)
// has clear sky overhead. Before R27.4 the sheet was placed from the sky's
// 200 m view height, so it hung overhead at any altitude.
[[nodiscard]] VolumetricsScene cirrus_from(float y_m) {
    VolumetricsScene s;
    s.clouds.coverage = 0.0F;
    s.clouds.cirrus_coverage = 1.0F;
    s.clouds.cirrus_opacity = 2.0F;
    s.camera = {0.0F, y_m, 0.0F};
    s.target = s.camera + glm::vec3(0.0F, 10.0F, -10.0F); // 45 degrees up
    return s;
}

TEST(GpuVolumetricCloudsAltitude, CirrusHangsOverheadOnlyBelowIt) {
    QUAT_REQUIRE_GPU(g);
    const Halves below = render_halves(*g, cirrus_from(2000.0F));
    EXPECT_LT(below.upper, 0.9F) << "the 9 km sheet overhead from 2 km";
    const Halves above = render_halves(*g, cirrus_from(11000.0F));
    EXPECT_FLOAT_EQ(above.upper, 1.0F) << "no sheet overhead from 11 km";
    EXPECT_FLOAT_EQ(above.lower, 1.0F) << "nor under the view's lower rows";
}
