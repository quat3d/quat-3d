// R13.2 snow depth through the whole deferred path: a 3 cm step (a path's
// edge) buried under 22 cm of snow must not show along its edge. The GBuffer
// still holds the step, so every term the lighting derives from the GBuffer
// geometry rather than from the shaded surface (GTAO's visibility and bent
// normal) would draw it as a dark line, as the snowfall screenshot did.
// Renders the mesh, Hi-Z, GTAO, rain-occlusion and lighting passes, looking
// along the step, and compares the snow over its edge with open snow.

#include <algorithm>
#include <cstdint>
#include <expected>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/asset/material_asset.hpp"
#include "engine/asset/mesh_asset.hpp"
#include "engine/renderer/draw_batching.hpp"
#include "engine/renderer/gtao_pass.hpp"
#include "engine/renderer/hiz_pass.hpp"
#include "engine/renderer/lighting_pass.hpp"
#include "engine/renderer/mesh_pass.hpp"
#include "engine/renderer/rain_occlusion_pass.hpp"
#include "engine/rhi/render_graph.hpp"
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

// Ground (top at y = 0) and a box along z whose -x face stands at x = 0:
// a path with a 3 cm riser, or a wall; the camera looks along it from its -x
// side.
struct StepScene {
    asset::MeshAsset     ground;
    asset::MeshAsset     path;
    asset::MaterialAsset grey;
    occ::Camera          cam;
};

std::expected<StepScene, Error> make_step(quat::test::GpuContext& g, float height = 0.03F) {
    StepScene s;
    auto ground = occ::upload_box(g, {-20.0F, -0.5F, -20.0F}, {20.0F, 0.0F, 20.0F});
    if (!ground) return std::unexpected(ground.error());
    s.ground = std::move(*ground);
    auto path = occ::upload_box(g, {0.0F, 0.0F, -20.0F}, {1.2F, height, 20.0F});
    if (!path) return std::unexpected(path.error());
    s.path = std::move(*path);
    auto grey = occ::upload_grey(g, 0.35F);
    if (!grey) return std::unexpected(grey.error());
    s.grey = std::move(*grey);
    s.cam = occ::look_at({-1.8F, 2.2F, 4.5F}, {0.4F, 0.0F, -1.5F}, 60.0F, 1.0F, 0.1F, 100.0F);
    return s;
}

struct Variant {
    float snow = 0.75F; // the snowfall scene: 0.225 m deep
    bool  gtao = true;
};

std::expected<HostImage, Error> render(quat::test::GpuContext& g, const StepScene& sc,
                                       const Variant& v) {
    auto mesh = r::MeshPass::create(g.device, g.allocator, g.cache, g.transfer, g.shader_dir);
    auto hiz = r::HiZPass::create(g.device, g.allocator, g.cache, g.shader_dir);
    auto gtao = r::GtaoPass::create(g.device, g.allocator, g.cache, g.shader_dir);
    auto lighting = r::LightingPass::create(g.device, g.allocator, g.cache, g.shader_dir);
    auto rain = r::RainOcclusionPass::create(g.device, g.allocator, g.cache, g.shader_dir, 1);
    if (!mesh) return std::unexpected(mesh.error());
    if (!hiz) return std::unexpected(hiz.error());
    if (!gtao) return std::unexpected(gtao.error());
    if (!lighting) return std::unexpected(lighting.error());
    if (!rain) return std::unexpected(rain.error());

    rhi::TransientImagePool pool(g.device, g.allocator);
    rhi::RenderGraph graph(pool);
    const std::vector<r::DrawItem> draws{{&sc.ground, &sc.grey, glm::mat4(1.0F)},
                                         {&sc.path, &sc.grey, glm::mat4(1.0F)}};
    auto gbuffer = mesh->add_to_graph(graph, k_extent, sc.cam.view_proj, draws);
    if (!gbuffer) return std::unexpected(gbuffer.error());

    // The rain-occlusion map: snow falling straight down onto both boxes.
    const w::RainOcclusionFrame frame = w::rain_occlusion_frame(sc.cam.position, {0.0F, -1.0F, 0.0F});
    r::InstancedDrawList casters;
    casters.instances.push_back(r::make_instance_data(glm::mat4(1.0F)));
    for (const asset::MeshAsset* m : {&sc.ground, &sc.path}) {
        r::InstancedDraw d;
        d.mesh = m;
        d.instance_count = 1;
        casters.draws.push_back(d);
    }
    auto map = rain->add_to_graph(graph, 0, frame, casters);
    if (!map) return std::unexpected(map.error());

    r::GtaoSettings settings;
    r::LightingOcclusion occlusion;
    occlusion.gtao = settings;
    occlusion.projection = sc.cam.proj;
    if (v.gtao) {
        auto pyramid = hiz->add_to_graph(graph, gbuffer->depth, k_extent);
        if (!pyramid) return std::unexpected(pyramid.error());
        const r::GtaoSnowCover snow{map->depth, frame, v.snow};
        auto ao = gtao->add_to_graph(graph, *pyramid, gbuffer->normal, k_extent, sc.cam.view,
                                     sc.cam.proj, settings, 0, snow);
        if (!ao) return std::unexpected(ao.error());
        occlusion.ao = *ao;
    }

    r::DirectionalLightParams light;
    // A low sun from -x lights the riser's face; a flat sky ambient shows the
    // ambient occlusion.
    light.direction = glm::vec4(glm::normalize(glm::vec3(-0.6F, 0.8F, 0.2F)), 0.0F);
    light.color = {1.0F, 1.0F, 1.0F, 0.6F};
    light.ambient = {1.0F, 1.0F, 1.0F, 0.0F};
    r::LightingTuning tuning;
    tuning.weather.snow = v.snow;
    tuning.ibl_intensity = 0.0F;
    tuning.precipitation.occlusion = map->depth;
    tuning.precipitation.frame = frame;

    auto hdr = lighting->add_to_graph(graph, *gbuffer, k_extent, light, glm::inverse(sc.cam.view_proj),
                                      sc.cam.position, occlusion, {}, false, {}, VK_NULL_HANDLE,
                                      VK_NULL_HANDLE, r::CloudSettings{}, tuning);
    if (!hdr) return std::unexpected(hdr.error());
    return quat::test::render_to_host(g, graph, *hdr, k_extent, 8);
}

[[nodiscard]] float luminance(const HostImage& img, glm::uvec2 px) {
    const glm::vec4 c = img.rgba16f(px.x, px.y);
    return 0.2126F * c.r + 0.7152F * c.g + 0.0722F * c.b;
}

// Along the step, at each depth z: the darkest pixel across the edge (from
// 15 cm of ground in front of the riser to the path's top just behind it),
// over the open snow 1.5 m in front at the same z.
[[nodiscard]] float worst_edge_ratio(const HostImage& img, const occ::Camera& cam) {
    float worst = 1.0F;
    for (float z = 1.5F; z >= -4.0F; z -= 0.25F) {
        const glm::uvec2 a = occ::project(cam.view_proj, {-0.15F, 0.0F, z}, k_extent);
        const glm::uvec2 b = occ::project(cam.view_proj, {0.05F, 0.03F, z}, k_extent);
        const float open = luminance(img, occ::project(cam.view_proj, {-1.5F, 0.0F, z}, k_extent));
        const std::uint32_t y = (a.y + b.y) / 2;
        for (std::uint32_t x = std::min(a.x, b.x); x <= std::max(a.x, b.x); ++x) {
            worst = std::min(worst, luminance(img, {x, y}) / open);
        }
    }
    return worst;
}

TEST(GpuSnowBurial, ABuriedStepLeavesNoLine) {
    QUAT_REQUIRE_GPU(g);
    auto scene = make_step(*g);
    ASSERT_OK(scene);
    auto snowy = render(*g, *scene, Variant{});
    ASSERT_OK(snowy);
    const float ratio = worst_edge_ratio(*snowy, scene->cam);
    EXPECT_GT(ratio, 0.97F) << "the snow over the buried step's edge is as bright as open snow";
    RecordProperty("worst_edge_ratio", std::to_string(ratio));
}

// The control: without snow the step is real, and GTAO darkens its corner.
TEST(GpuSnowBurial, AnUnburiedStepIsStillOccluded) {
    QUAT_REQUIRE_GPU(g);
    auto scene = make_step(*g);
    ASSERT_OK(scene);
    auto bare = render(*g, *scene, Variant{.snow = 0.0F});
    ASSERT_OK(bare);
    EXPECT_LT(worst_edge_ratio(*bare, scene->cam), 0.95F) << "the step's corner is occluded";
}

// Snow buries only what is lower than its surface: a 1.5 m wall rising out
// of 22 cm of snow still occludes the snow at its foot.
TEST(GpuSnowBurial, AWallRisingOutOfTheSnowStillOccludes) {
    QUAT_REQUIRE_GPU(g);
    auto scene = make_step(*g, 1.5F);
    ASSERT_OK(scene);
    auto snowy = render(*g, *scene, Variant{});
    ASSERT_OK(snowy);
    EXPECT_LT(worst_edge_ratio(*snowy, scene->cam), 0.95F) << "the wall's foot is occluded";
}

// The same snow without GTAO: the rest of the lighting already shades the
// buried step as snow, so any line is GTAO's.
TEST(GpuSnowBurial, WithoutGtaoTheBuriedStepLeavesNoLine) {
    QUAT_REQUIRE_GPU(g);
    auto scene = make_step(*g);
    ASSERT_OK(scene);
    auto snowy = render(*g, *scene, Variant{.gtao = false});
    ASSERT_OK(snowy);
    EXPECT_GT(worst_edge_ratio(*snowy, scene->cam), 0.97F);
}

} // namespace
