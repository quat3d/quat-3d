// Rain falls from cloud (#246): with precipitation and no cloud cover set,
// the frame's clouds (scene::frame_clouds) still close the sky, so the sun
// reaching the ground through them (the cloud shadow map the lighting pass
// multiplies the sun with: its diffuse, its specular and the shadows it
// casts) is a fraction of the clear-sky sun. Dry weather keeps the clear sky.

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

} // namespace
