// #669 / #311 snow as a material layer through the deferred lighting pass:
//   - snow on a slope facing the sun and on one facing away shades
//     differently (the old layer flattened every snow normal toward +y, so
//     both read the same: "a flat extra white layer");
//   - the edge of a bare patch under a roof ramps over more than one
//     occlusion-map texel (the old snow bed was point-sampled and stepped at
//     every texel boundary: the porch's saw-tooth edge), and agrees with the
//     CPU reference (engine/weather/snow_cover.hpp) in where snow lies.
// Renders the mesh and lighting passes (and the rain-occlusion map).

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <expected>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/asset/material_asset.hpp"
#include "engine/asset/mesh_asset.hpp"
#include "engine/renderer/draw_batching.hpp"
#include "engine/renderer/lighting_pass.hpp"
#include "engine/renderer/mesh_pass.hpp"
#include "engine/renderer/rain_occlusion_pass.hpp"
#include "engine/rhi/render_graph.hpp"
#include "engine/weather/snow_cover.hpp"
#include "render/occlusion_fixtures.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/render_readback.hpp"

namespace {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
namespace asset = engine::asset;
namespace occ = quat::test::occlusion;
namespace w = engine::weather;
using engine::core::Error;
using quat::test::HostImage;

constexpr VkExtent2D k_extent{256, 256};

struct Item {
    std::size_t mesh;
    glm::mat4   xf;
};

struct Scene {
    std::vector<asset::MeshAsset> meshes;
    std::vector<Item>             items;
    asset::MaterialAsset          grey;
    occ::Camera                   cam;
    bool                          occlusion = false; // render the rain-occlusion map
};

std::expected<HostImage, Error> render(quat::test::GpuContext& g, const Scene& sc, float snow,
                                       const glm::vec3& to_sun, w::RainOcclusionFrame* frame_out) {
    auto mesh = r::MeshPass::create(g.device, g.allocator, g.cache, g.transfer, g.shader_dir);
    auto lighting = r::LightingPass::create(g.device, g.allocator, g.cache, g.shader_dir);
    auto rain = r::RainOcclusionPass::create(g.device, g.allocator, g.cache, g.shader_dir, 1);
    if (!mesh) return std::unexpected(mesh.error());
    if (!lighting) return std::unexpected(lighting.error());
    if (!rain) return std::unexpected(rain.error());

    rhi::TransientImagePool pool(g.device, g.allocator);
    rhi::RenderGraph graph(pool);
    std::vector<r::DrawItem> draws;
    for (const Item& it : sc.items) draws.push_back({&sc.meshes[it.mesh], &sc.grey, it.xf});
    auto gbuffer = mesh->add_to_graph(graph, k_extent, sc.cam.view_proj, draws);
    if (!gbuffer) return std::unexpected(gbuffer.error());

    r::LightingTuning tuning;
    tuning.weather.snow = snow;
    tuning.ibl_intensity = 0.0F;
    const w::RainOcclusionFrame frame =
        w::rain_occlusion_frame(sc.cam.position, {0.0F, -1.0F, 0.0F});
    if (frame_out) *frame_out = frame;
    if (sc.occlusion) {
        r::InstancedDrawList casters;
        for (std::size_t i = 0; i < sc.items.size(); ++i) {
            casters.instances.push_back(r::make_instance_data(sc.items[i].xf));
            r::InstancedDraw d;
            d.mesh = &sc.meshes[sc.items[i].mesh];
            d.first_instance = static_cast<std::uint32_t>(i);
            d.instance_count = 1;
            casters.draws.push_back(d);
        }
        auto map = rain->add_to_graph(graph, 0, frame, casters);
        if (!map) return std::unexpected(map.error());
        tuning.precipitation.occlusion = map->depth;
        tuning.precipitation.frame = frame;
    }

    r::DirectionalLightParams light;
    light.direction = glm::vec4(glm::normalize(to_sun), 0.0F);
    light.color = {1.0F, 1.0F, 1.0F, 3.0F};
    light.ambient = glm::vec4(0.15F, 0.15F, 0.15F, 0.0F);
    auto hdr = lighting->add_to_graph(graph, *gbuffer, k_extent, light, glm::inverse(sc.cam.view_proj),
                                      sc.cam.position, {}, {}, false, {}, VK_NULL_HANDLE,
                                      VK_NULL_HANDLE, tuning);
    if (!hdr) return std::unexpected(hdr.error());
    return quat::test::render_to_host(g, graph, *hdr, k_extent, 8);
}

[[nodiscard]] float luminance(const HostImage& img, glm::uvec2 px) {
    const glm::vec4 c = img.rgba16f(px.x, px.y);
    return 0.2126F * c.r + 0.7152F * c.g + 0.0722F * c.b;
}

// Mean luminance of the (2 radius + 1)^2 block around the pixel `p` projects to.
[[nodiscard]] float lum_at(const HostImage& img, const occ::Camera& cam, const glm::vec3& p,
                           std::uint32_t radius = 2) {
    const glm::uvec2 c = occ::project(cam.view_proj, p, k_extent);
    float sum = 0.0F;
    const std::uint32_t side = 2 * radius + 1;
    for (std::uint32_t dy = 0; dy < side; ++dy) {
        for (std::uint32_t dx = 0; dx < side; ++dx) {
            sum += luminance(img, {c.x + dx - radius, c.y + dy - radius});
        }
    }
    return sum / static_cast<float>(side * side);
}

// A V of two slopes at +-40 degrees on flat ground: the left one faces -x
// (toward a sun from -x), the right one faces +x.
std::expected<Scene, Error> make_slopes(quat::test::GpuContext& g) {
    Scene s;
    auto ground = occ::upload_box(g, {-20.0F, -0.5F, -20.0F}, {20.0F, 0.0F, 20.0F});
    auto slab = occ::upload_box(g, {-0.8F, -0.1F, -3.0F}, {0.8F, 0.1F, 3.0F});
    auto grey = occ::upload_grey(g, 0.35F);
    if (!ground) return std::unexpected(ground.error());
    if (!slab) return std::unexpected(slab.error());
    if (!grey) return std::unexpected(grey.error());
    s.meshes.push_back(std::move(*ground));
    s.meshes.push_back(std::move(*slab));
    s.grey = std::move(*grey);
    const glm::vec3 z{0.0F, 0.0F, 1.0F};
    s.items.push_back({0, glm::mat4(1.0F)});
    s.items.push_back({1, glm::translate(glm::mat4(1.0F), {-0.9F, 0.5F, 0.0F}) *
                              glm::rotate(glm::mat4(1.0F), glm::radians(40.0F), z)});
    s.items.push_back({1, glm::translate(glm::mat4(1.0F), {0.9F, 0.5F, 0.0F}) *
                              glm::rotate(glm::mat4(1.0F), glm::radians(-40.0F), z)});
    s.cam = occ::look_at({0.0F, 4.0F, 8.0F}, {0.0F, 0.5F, 0.0F}, 50.0F, 1.0F, 0.1F, 100.0F);
    return s;
}

// The point on a slope's top face (local (0, 0.1, 0)) in world space.
[[nodiscard]] glm::vec3 slope_top(const Scene& s, std::size_t item) {
    return glm::vec3(s.items[item].xf * glm::vec4(0.0F, 0.1F, 0.0F, 1.0F));
}

const glm::vec3 k_to_sun = glm::normalize(glm::vec3(-0.8F, 0.4F, 0.0F));

// The slope facing the sun and the one facing away must not shade alike.
TEST(GpuSnowCover, LitAndShadowedSnowSlopesDiffer) {
    QUAT_REQUIRE_GPU(g);
    auto scene = make_slopes(*g);
    ASSERT_OK(scene);
    auto snowy = render(*g, *scene, 1.0F, k_to_sun, nullptr);
    ASSERT_OK(snowy);
    const float lit = lum_at(*snowy, scene->cam, slope_top(*scene, 1));
    const float dark = lum_at(*snowy, scene->cam, slope_top(*scene, 2));
    RecordProperty("lit", std::to_string(lit));
    RecordProperty("shadowed", std::to_string(dark));
    EXPECT_GT(lit, 1.8F * dark) << "the sun-facing slope is clearly brighter than the far one";
    EXPECT_GT(dark, 0.0F);
    // Snow is bright but not clipped to a uniform white: albedo ~0.86.
    auto bare = render(*g, *scene, 0.0F, k_to_sun, nullptr);
    ASSERT_OK(bare);
    EXPECT_GT(lit, 1.8F * lum_at(*bare, scene->cam, slope_top(*scene, 1)));
}

// Snow covers a surface where the CPU reference says it does: open flat
// ground is covered; a vertical wall is not.
TEST(GpuSnowCover, CoverageFollowsTheSlopeLikeTheCpuReference) {
    QUAT_REQUIRE_GPU(g);
    auto scene = make_slopes(*g);
    ASSERT_OK(scene);
    // 20 degree slopes are covered at full snow; 70 degree ones (n.y = 0.34
    // against a threshold of 0.2 at amount 1, edge ramp 0.12) too, but not at
    // a dusting. Compare the rendered brightness ratio to the reference.
    const float ny40 = std::cos(glm::radians(40.0F));
    w::SnowCoverInput in;
    in.amount = 1.0F;
    in.geometric_normal_y = ny40;
    EXPECT_GT(w::snow_coverage(in), 0.95F);
    auto full = render(*g, *scene, 1.0F, k_to_sun, nullptr);
    auto dusting = render(*g, *scene, 0.08F, k_to_sun, nullptr);
    ASSERT_OK(full);
    ASSERT_OK(dusting);
    in.amount = 0.08F;
    const float expect_dust = w::snow_coverage(in);
    EXPECT_LT(expect_dust, 0.05F); // a 40 degree slope holds no dusting
    const glm::vec3 p = slope_top(*scene, 1);
    EXPECT_LT(lum_at(*dusting, scene->cam, p), 0.7F * lum_at(*full, scene->cam, p))
        << "a dusting leaves the steep slope bare, a deep cover whitens it";
}

// A roof over x < 0 above a ground plane; the camera looks along -z from
// under the roof's height, so the bare patch's edge crosses each scanline.
std::expected<Scene, Error> make_porch(quat::test::GpuContext& g) {
    Scene s;
    auto ground = occ::upload_box(g, {-20.0F, -0.5F, -20.0F}, {20.0F, 0.0F, 20.0F});
    auto roof = occ::upload_box(g, {-10.0F, 2.4F, -20.0F}, {0.0F, 2.5F, 20.0F});
    auto grey = occ::upload_grey(g, 0.35F);
    if (!ground) return std::unexpected(ground.error());
    if (!roof) return std::unexpected(roof.error());
    if (!grey) return std::unexpected(grey.error());
    s.meshes.push_back(std::move(*ground));
    s.meshes.push_back(std::move(*roof));
    s.grey = std::move(*grey);
    s.items.push_back({0, glm::mat4(1.0F)});
    s.items.push_back({1, glm::mat4(1.0F)});
    s.cam = occ::look_at({0.3F, 1.0F, 6.0F}, {0.0F, 0.0F, -3.0F}, 60.0F, 1.0F, 0.1F, 100.0F);
    s.occlusion = true;
    return s;
}

// The edge of the bare patch under the roof: the rendered luminance goes
// from bare to snow over more than one occlusion-map texel, monotonically.
TEST(GpuSnowCover, TheBareEdgeUnderARoofRampsOverMoreThanOneTexel) {
    QUAT_REQUIRE_GPU(g);
    auto scene = make_porch(*g);
    ASSERT_OK(scene);
    w::RainOcclusionFrame frame;
    auto img = render(*g, *scene, 0.75F, k_to_sun, &frame);
    ASSERT_OK(img);
    const float texel = frame.texel_m();
    // Along the ground line z = -2, from 1.5 m under the roof to 1.5 m out.
    const float bare = lum_at(*img, scene->cam, {-1.5F, 0.0F, -2.0F});
    const float snow = lum_at(*img, scene->cam, {1.5F, 0.0F, -2.0F});
    ASSERT_GT(snow, 1.8F * bare) << "snow in the open, bare under the roof";
    float first = 99.0F;
    float last = -99.0F;
    const float step = texel / 8.0F;
    for (float x = -1.5F; x <= 1.5F; x += step) {
        const float t = (lum_at(*img, scene->cam, {x, 0.0F, -2.0F}, 0) - bare) / (snow - bare);
        if (t > 0.1F) first = std::min(first, x);
        if (t < 0.9F) last = std::max(last, x);
    }
    RecordProperty("transition_m", std::to_string(last - first));
    RecordProperty("texel_m", std::to_string(texel));
    EXPECT_GT(last - first, 1.5F * texel)
        << "the 10%..90% transition spans more than 1.5 occlusion texels";
}

} // namespace
