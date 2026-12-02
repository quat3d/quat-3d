// The ground light under the clouds (R13.4): a cloud's base is lit by the
// sky above it through the cloud (darkened by the column) and by the sunlit
// ground below it (lib/clouds.slang cloud_ground_radiance / cloud_ambient).
// Over snow the bases are brighter and whiter than over a black ground, by
// the ground's reflected sunlight; the top-lit sky term is the same in both.

#include <cstdint>
#include <cstdio>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/renderer/cloud_reference.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/volumetrics_harness.hpp"

namespace {

namespace r = engine::renderer;
using quat::test::HostImage;
using quat::test::VolumetricsHarness;
using quat::test::VolumetricsScene;

// A broken cumulus field seen from the ground, looking steeply up at the
// bases, the sun high behind the viewer: the ground between the clouds is
// sunlit, as under fair-weather cumulus.
[[nodiscard]] VolumetricsScene deck_base(const glm::vec3& ground_albedo) {
    VolumetricsScene s;
    s.clouds.coverage = 0.8F;
    s.clouds.type = 0.6F;
    s.clouds.cirrus_coverage = 0.0F;
    s.camera = {0.0F, 2.0F, 0.0F};
    s.target = s.camera + glm::vec3(0.0F, 10.0F, -4.0F);
    s.sun_to = glm::normalize(glm::vec3(0.2F, 0.8F, 0.5F));
    s.ground_albedo = ground_albedo;
    return s;
}

struct Base {
    glm::vec3 lum{0.0F};  // mean radiance over the cloudy texels
    float     cloudy = 0; // their share of the image
};

[[nodiscard]] Base render_base(quat::test::GpuContext& g, const VolumetricsScene& s) {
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
    glm::dvec3 sum(0.0);
    std::size_t n = 0;
    for (std::uint32_t y = 0; y < last.extent.height; ++y) {
        for (std::uint32_t x = 0; x < last.extent.width; ++x) {
            const glm::vec4 c = last.rgba16f(x, y);
            if (c.a > 0.5F) continue; // the gaps between the clouds
            sum += glm::dvec3(c);
            ++n;
        }
    }
    const double total = static_cast<double>(last.extent.width) * last.extent.height;
    if (n == 0) return {};
    return {glm::vec3(sum / static_cast<double>(n)), static_cast<float>(n / total)};
}

} // namespace

TEST(GpuVolumetricCloudsGround, SnowLightsTheBase) {
    QUAT_REQUIRE_GPU(g);
    const Base black = render_base(*g, deck_base(glm::vec3(0.0F)));
    const Base snow = render_base(*g, deck_base(r::k_cloud_snow_albedo));
    // The same cloudy texels in both (only the light differs).
    ASSERT_GT(black.cloudy, 0.05F);
    EXPECT_NEAR(snow.cloudy, black.cloudy, 0.02F);
    const float y_black = glm::dot(black.lum, glm::vec3(0.2126F, 0.7152F, 0.0722F));
    const float y_snow = glm::dot(snow.lum, glm::vec3(0.2126F, 0.7152F, 0.0722F));
    ASSERT_GT(y_black, 0.0F);
    // The ground fills half the directions a base sample sees, so snow
    // (albedo ~0.86 against 0) lights the bases noticeably (measured: about
    // an eighth brighter here); 5 % is well clear of the TAA's noise.
    EXPECT_GT(y_snow, 1.05F * y_black);
    // What the snow adds is the light it reflects: blue sky and sun, by a
    // slightly blue albedo, so it is no redder than the base's own mostly
    // sunlit light. (Before #246 the air in front of the bases was lit as
    // clear sky, its blue swamped the base's colour and the black-ground
    // case read bluer instead.)
    const glm::vec3 added = snow.lum - black.lum;
    ASSERT_GT(added.r, 0.0F);
    EXPECT_GE(added.b / added.r, black.lum.b / black.lum.r);
}

namespace {

TEST(GpuVolumetricCloudsGround, BasesAreLitThroughTheCloud) {
    QUAT_REQUIRE_GPU(g);
    // Fair-weather cumulus seen from below over ordinary ground: the bases
    // are lit by the sun diffused through the cloud (#341), so they are grey,
    // not dark. Measured luminance in sky-view LUT units (sun irradiance 1).
    const Base base = render_base(*g, deck_base(r::k_cloud_ground_albedo));
    ASSERT_GT(base.cloudy, 0.05F);
    const float y = glm::dot(base.lum, glm::vec3(0.2126F, 0.7152F, 0.0722F));
    std::printf("[clouds ground] cumulus base luminance %.5f\n", static_cast<double>(y));
    // Measured: 0.084 with the two-stream diffusion; master 0.044 (octaves,
    // read bright through its single noisy ambient probe); 0.020 with the
    // octaves and a three-sample column. Not darker than master.
    EXPECT_GT(y, 0.0435F) << "cumulus bases darker than master's";
}

} // namespace

