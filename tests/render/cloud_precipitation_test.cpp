// Rain falls from cloud (#246): with precipitation and no cloud cover set,
// the frame's clouds (scene::frame_clouds) still close the sky, so the sun
// reaching the ground through them (the cloud shadow map the lighting pass
// multiplies the sun with: its diffuse, its specular and the shadows it
// casts) is a fraction of the clear-sky sun. Dry weather keeps the clear sky.
// Seen from below, that deck is grey: the air between the camera and its
// base lies in its shadow, so the air light in front of it is dimmed with
// the sun (lib/clouds.slang CloudRay::air_sun).

#include <cstdint>
#include <cstdio>
#include <cstring>

#include <glm/glm.hpp>
#include <glm/gtc/packing.hpp>
#include <gtest/gtest.h>

#include "engine/renderer/cloud_noise_pass.hpp"
#include "engine/renderer/cloud_reference.hpp"
#include "engine/renderer/cloud_settings.hpp"
#include "engine/renderer/cloud_shadow_pass.hpp"
#include "engine/rhi/render_graph.hpp"
#include "engine/scene/weather_frame.hpp"
#include "engine/weather/weather_state.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/render_readback.hpp"
#include "support/volumetrics_harness.hpp"

namespace {

namespace r = engine::renderer;
namespace rhi = engine::rhi;

// The mean sun transmittance of the cloud shadow map around the camera for
// a weather with `cover` and `precipitation`.
[[nodiscard]] float mean_sun_transmittance(quat::test::GpuContext& g, float cover,
                                           float precipitation) {
    auto pass = r::CloudShadowPass::create(g.device, g.allocator, g.cache, g.shader_dir);
    EXPECT_TRUE(pass.has_value());
    auto noise = r::CloudNoisePass::create(g.device, g.allocator, g.cache, g.shader_dir);
    EXPECT_TRUE(noise.has_value());
    if (!pass || !noise) return -1.0F;
    engine::weather::WeatherState w;
    w.cloud_cover = cover;
    w.precipitation = precipitation;
    const glm::vec3 sun = glm::normalize(glm::vec3(0.3F, 0.8F, -0.4F)); // ~55 degrees up
    const glm::vec3 camera(250.0F, 20.0F, -700.0F);
    const r::CloudSettings c =
        engine::scene::frame_clouds(r::CloudSettings{}, 0.0F, &w, glm::vec2(3.1F, -1.7F), camera);
    const r::CloudLayerGpu layer =
        r::make_cloud_layer(c, true, camera, r::CloudLights{.sun_to = sun});
    rhi::TransientImagePool pool(g.device, g.allocator);
    rhi::RenderGraph graph(pool);
    auto map = pass->add_to_graph(graph, sun, camera, layer, *noise);
    EXPECT_TRUE(map.has_value());
    if (!map) return -1.0F;
    constexpr VkExtent2D extent{r::cloud_shadow_resolution, r::cloud_shadow_resolution};
    auto px = quat::test::render_to_host(g, graph, map->texture, extent, 2);
    EXPECT_TRUE(px.has_value());
    if (!px) return -1.0F;
    double sum = 0.0;
    std::uint32_t n = 0;
    for (std::uint32_t y = 0; y < extent.height; y += 4) {
        for (std::uint32_t x = 0; x < extent.width; x += 4) {
            std::uint16_t h = 0;
            std::memcpy(&h, px->at(x, y), sizeof(h));
            sum += glm::unpackHalf1x16(h);
            ++n;
        }
    }
    return static_cast<float>(sum / n);
}

TEST(GpuCloudPrecipitation, RainDimsTheSunThroughTheDeck) {
    QUAT_REQUIRE_GPU(g);
    const float clear = mean_sun_transmittance(*g, 0.0F, 0.0F);
    const float shower = mean_sun_transmittance(*g, 0.0F, 0.15F);
    const float rain = mean_sun_transmittance(*g, 0.0F, 0.7F);
    std::printf("[cloud precipitation] mean sun transmittance: dry %.3f, light showers %.3f, "
                "rain %.3f\n",
                static_cast<double>(clear), static_cast<double>(shower),
                static_cast<double>(rain));
    EXPECT_EQ(clear, 1.0F) << "dry weather without cover must keep the clear sky";
    EXPECT_LT(shower, 0.9F) << "showers fall from a broken sky";
    EXPECT_GT(shower, rain);
    // Steady rain falls from an overcast deck: no full-strength sun (and no
    // hard sun shadows) under it.
    EXPECT_LT(rain, 0.15F);
}

// The mean radiance of the cloud texels (transmittance < 0.5) in the upper
// half of the view of a camera on the ground looking 20 degrees up under a
// raining sky with no cover set, and their share of that half (the lower
// half reaches below the horizon).
struct DeckView {
    glm::dvec3 lum{0.0};
    double     cloudy = 0.0;
};

[[nodiscard]] DeckView rain_deck_view(quat::test::GpuContext& g, float precipitation) {
    engine::weather::WeatherState w;
    w.cloud_cover = 0.0F;
    w.precipitation = precipitation;
    quat::test::VolumetricsScene s;
    s.camera = {0.0F, 2.0F, 0.0F};
    s.target = s.camera + glm::vec3(0.0F, 3.64F, -10.0F);
    s.sun_to = glm::normalize(glm::vec3(0.5F, 0.6F, 0.4F));
    s.clouds = engine::scene::frame_clouds(r::CloudSettings{}, 0.0F, &w, glm::vec2(0.0F), s.camera);
    s.clouds.cirrus_coverage = 0.0F;
    auto h = quat::test::VolumetricsHarness::create(g);
    EXPECT_TRUE(h.has_value());
    if (!h) return {};
    quat::test::HostImage last;
    for (std::uint64_t f = 0; f < 8; ++f) {
        auto out = (*h)->render(s, f, 0.0F);
        EXPECT_TRUE(out.has_value());
        if (!out) return {};
        last = out->clouds;
    }
    DeckView v;
    std::size_t n = 0;
    const std::uint32_t rows = last.extent.height / 2;
    for (std::uint32_t y = 0; y < rows; ++y) {
        for (std::uint32_t x = 0; x < last.extent.width; ++x) {
            const glm::vec4 c = last.rgba16f(x, y);
            if (c.a >= 0.5F) continue;
            v.lum += glm::dvec3(c);
            ++n;
        }
    }
    if (n > 0) v.lum /= static_cast<double>(n);
    v.cloudy = static_cast<double>(n) / (static_cast<double>(last.extent.width) * rows);
    return v;
}

TEST(GpuCloudPrecipitation, TheRainDeckIsGreyFromBelow) {
    QUAT_REQUIRE_GPU(g);
    const DeckView rain = rain_deck_view(*g, 0.7F);
    std::printf("[cloud precipitation] rain deck from below: rgb %.5f %.5f %.5f, cloudy %.2f\n",
                rain.lum.r, rain.lum.g, rain.lum.b, rain.cloudy);
    EXPECT_GT(rain.cloudy, 0.95) << "the deck closes the sky";
    EXPECT_GT(rain.lum.r, 0.0) << "the base is lit, not black";
    // The base's own light is near-neutral: the sun diffused through the deck
    // (#341). Lit as clear air, the air in front of it painted it sky blue
    // (blue / red ~4.4 before #246's fix; 2.8 with sky light diffused into
    // the deck without the sun's).
    EXPECT_LT(rain.lum.b, 1.5 * rain.lum.r) << "the deck reads as clear blue sky";
}

} // namespace

