// Terrain as a sun-shadow caster (R12): a flat terrain tile raised 3 m above
// a mesh floor acts as a roof; with the terrain's ShadowCaster the floor
// beneath it is shadowed, and without it the floor stays lit. Another depth
// pass collecting the terrain's casters in the same frame (R13.2's
// rain-occlusion map, with its own frustum) must not change what the CSM's
// caster draws.

#include <array>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/renderer/lighting_pass.hpp"
#include "engine/renderer/mesh_pass.hpp"
#include "engine/renderer/shadow_pass.hpp"
#include "engine/renderer/terrain_pass.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/render_graph.hpp"
#include "engine/terrain/heightmap.hpp"
#include "render/occlusion_fixtures.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/render_readback.hpp"

namespace {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
namespace occ = quat::test::occlusion;
using engine::core::Error;

constexpr VkExtent2D k_extent{128, 128};
const glm::vec3      k_anchor(0.0F, 3.0F, 0.0F); // the tile's surface height
const glm::vec3      k_to_light = glm::normalize(glm::vec3(0.1F, 1.0F, 0.1F));
const glm::vec3      k_under_roof(0.0F, 0.0F, 6.0F);
const glm::vec3      k_open_sky(0.0F, 0.0F, 22.0F);

occ::Camera camera() {
    return occ::look_at({0.0F, 1.2F, 32.0F}, {0.0F, 0.0F, 6.0F}, 60.0F, 1.0F, 0.1F, 200.0F);
}

struct Pair {
    quat::test::HostImage with_terrain;
    quat::test::HostImage without_terrain;
};

// One terrain tile, an optional mesh floor, a sun and a camera.
struct ShadowScene {
    engine::terrain::Heightmap map;
    glm::vec3                  anchor{0.0F};
    glm::vec3                  to_light{0.0F, 1.0F, 0.0F};
    occ::Camera                cam;
    float                      max_distance = 60.0F;
    float                      caster_distance = -1.0F; // < 0: the default
    bool                       floor = false;
    // Before the terrain casters, in every cascade: a mesh caster (the floor,
    // 5 m under the terrain, so the mesh shadow pipeline is bound) and an
    // indirect draw the GPU culler emptied, in the form this device's culler
    // records (a count draw with count 0 where drawIndirectCount is offered,
    // else a plain indirect draw of 0 commands).
    bool                       emptied_draw_first = false;
    // After the CSM's casters are collected and before the graph runs, the
    // terrain's casters are collected again for a frustum far from the
    // shadowing terrain, as the rain-occlusion map does around the camera.
    bool                       second_caller = false;
};

// Renders the setup lit by the sun, with and without the terrain's casters.
std::expected<Pair, Error> render(quat::test::GpuContext& g, const ShadowScene& setup) {
    auto floor = occ::upload_box(g, {-40.0F, -0.5F, -40.0F}, {40.0F, 0.0F, 40.0F});
    auto grey = occ::upload_grey(g);
    if (!floor) return std::unexpected(floor.error());
    if (!grey) return std::unexpected(grey.error());
    auto mesh = r::MeshPass::create(g.device, g.allocator, g.cache, g.transfer, g.shader_dir);
    auto terrain = r::TerrainPass::create(g.device, g.allocator, g.cache, g.transfer, g.shader_dir);
    auto shadow = r::ShadowPass::create(g.device, g.allocator, g.cache, g.shader_dir);
    auto lighting = r::LightingPass::create(g.device, g.allocator, g.cache, g.shader_dir);
    if (!mesh) return std::unexpected(mesh.error());
    if (!terrain) return std::unexpected(terrain.error());
    if (!shadow) return std::unexpected(shadow.error());
    if (!lighting) return std::unexpected(lighting.error());
    if (auto set = terrain->set_tile({0, 0}, setup.map, g.transfer); !set) {
        return std::unexpected(set.error());
    }
    terrain->tick(1.0F / 60.0F);

    const occ::Camera& cam = setup.cam;
    std::vector<r::DrawItem> draws;
    if (setup.floor) draws.push_back({&*floor, &*grey, glm::mat4(1.0F)});
    if (setup.emptied_draw_first) {
        draws.push_back({&*floor, &*grey,
                         glm::translate(glm::mat4(1.0F), glm::vec3(0.0F, -5.0F, 0.0F))});
    }
    // Buffers for the empty count draw: zero commands, a zero count, and
    // index / vertex buffers so the bound shadow pipeline's inputs are set.
    const std::array<std::uint32_t, 16> zeros{};
    auto count_buf = rhi::upload_device_buffer(g.allocator, g.transfer, zeros.data(), sizeof(zeros),
                                               VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT |
                                                   VK_BUFFER_USAGE_INDEX_BUFFER_BIT |
                                                   VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    if (!count_buf) return std::unexpected(count_buf.error());
    const VkBuffer empty = count_buf->handle();
    r::CsmSettings csm;
    csm.gpu_depth_bounds = false;
    csm.max_distance = setup.max_distance;
    if (setup.caster_distance >= 0.0F) csm.caster_distance = setup.caster_distance;
    const r::CsmView view{cam.view, cam.proj, setup.to_light};
    Pair out;
    for (int with = 1; with >= 0; --with) {
        rhi::TransientImagePool pool(g.device, g.allocator);
        rhi::RenderGraph graph(pool);
        auto gbuffer = mesh->add_to_graph(graph, k_extent, cam.view_proj, draws);
        if (!gbuffer) return std::unexpected(gbuffer.error());
        // R27.2: the terrain selects its casters with the frame's selection,
        // so the caster volume goes to add_to_graph.
        const glm::mat4 cull = r::caster_cull_view_proj(view, csm, r::shadow_map_size);
        terrain->add_to_graph(graph, *gbuffer, k_extent, cam.view_proj, cam.position,
                              setup.anchor, 1000.0F, glm::radians(60.0F), &cull);
        std::vector<r::ShadowCaster> extra;
        if (with == 1 && setup.emptied_draw_first) {
            r::ShadowCaster first;
            const bool count = g.device.indirect_caps().count;
            first.record = [empty, count](VkCommandBuffer cmd, std::uint32_t, VkDeviceAddress) {
                const VkDeviceSize offset = 0;
                vkCmdBindVertexBuffers(cmd, 0, 1, &empty, &offset);
                vkCmdBindIndexBuffer(cmd, empty, 0, VK_INDEX_TYPE_UINT32);
                if (count) {
                    vkCmdDrawIndexedIndirectCount(cmd, empty, 0, empty, 0, 1, 20);
                } else {
                    vkCmdDrawIndexedIndirect(cmd, empty, 0, 0, 20);
                }
            };
            extra.push_back(std::move(first));
        }
        if (with == 1) {
            extra.push_back(terrain->shadow_casters(cull, cam.position, setup.anchor));
            if (!extra.back()) return std::unexpected(Error{"terrain produced no casters"});
        }
        r::ShadowCaster other; // held until the graph has run, like the rain map's
        if (with == 1 && setup.second_caller) {
            // An orthographic box of +-48 m (the rain map's extent) 500 m
            // north of the camera: none of the ridge lies in it.
            const glm::vec3 c = cam.position + glm::vec3(0.0F, 0.0F, 500.0F);
            const glm::mat4 away =
                glm::ortho(-48.0F, 48.0F, -48.0F, 48.0F, 0.0F, 200.0F) *
                glm::lookAt(c + glm::vec3(0.0F, 100.0F, 0.0F), c, glm::vec3(0.0F, 0.0F, -1.0F));
            other = terrain->shadow_casters(away, cam.position, setup.anchor);
        }
        auto shadows = shadow->add_to_graph(graph, view, csm, nullptr, r::batch_draws(draws),
                                            extra);
        if (!shadows) return std::unexpected(shadows.error());
        r::DirectionalLightParams sun;
        sun.direction = glm::vec4(setup.to_light, 0.0F);
        sun.color = {1.0F, 1.0F, 1.0F, 3.0F};
        sun.ambient = {0.02F, 0.02F, 0.02F, 0.0F};
        r::LightingOcclusion occlusion;
        occlusion.shadows = *shadows;
        occlusion.csm = csm;
        occlusion.projection = cam.proj;
        auto hdr = lighting->add_to_graph(graph, *gbuffer, k_extent, sun,
                                          glm::inverse(cam.view_proj), cam.position, occlusion);
        if (!hdr) return std::unexpected(hdr.error());
        auto img = quat::test::render_to_host(g, graph, *hdr, k_extent, 8);
        if (!img) return std::unexpected(img.error());
        (with == 1 ? out.with_terrain : out.without_terrain) = std::move(*img);
    }
    return out;
}

float red_at(const quat::test::HostImage& hdr, const occ::Camera& cam, const glm::vec3& p) {
    const glm::uvec2 px = occ::project(cam.view_proj, p, k_extent);
    return hdr.rgba16f(px.x, px.y).r;
}

// The sunlit ground at `p` (beyond the shadow) against the same point
// rendered without the terrain's casters: the unshadowed reference, with the
// same albedo and light. The shadow assertions are ratios to it, so they hold
// whatever the terrain material's albedo is (R26 layers, KTX textures or
// their tinted fallback), unlike a floor on absolute luminance.
::testing::AssertionResult lit_like_reference(const Pair& images, const occ::Camera& cam,
                                              const glm::vec3& p) {
    const float ref = red_at(images.without_terrain, cam, p);
    const float lit = red_at(images.with_terrain, cam, p);
    if (!(ref > 0.0F)) return ::testing::AssertionFailure() << "the unshadowed reference is black";
    if (lit < 0.7F * ref) {
        return ::testing::AssertionFailure()
               << "the sunlit ground reads " << lit << ", under 0.7 of the reference " << ref;
    }
    return ::testing::AssertionSuccess();
}

// The roof: a flat 32 m tile 3 m above a mesh floor, sun nearly overhead.
ShadowScene roof() {
    ShadowScene s;
    s.map.resolution = 65;
    s.map.tile_size_m = 32.0F;
    s.map.heights.assign(static_cast<std::size_t>(65) * 65, 0.0F);
    s.anchor = k_anchor;
    s.to_light = k_to_light;
    s.cam = camera();
    s.floor = true;
    return s;
}

// A 20 m ridge along the west edge of a flat 128 m tile, behind a camera
// looking east, under a low western sun (17 degrees up): the ridge is outside
// the camera's frustum and shadows the ground ~65 m east of it.
ShadowScene ridge() {
    ShadowScene s;
    constexpr std::uint32_t res = 129;
    s.map.resolution = res;
    s.map.tile_size_m = 128.0F;
    s.map.heights.assign(static_cast<std::size_t>(res) * res, 0.0F);
    for (std::uint32_t z = 0; z < res; ++z) {
        for (std::uint32_t x = 0; x < 16; ++x) s.map.heights[z * res + x] = 20.0F; // x < -48
    }
    s.map.min_height = 0.0F;
    s.map.max_height = 20.0F;
    s.to_light = glm::normalize(glm::vec3(-1.0F, 0.3F, 0.0F));
    s.cam = occ::look_at({-40.0F, 2.0F, 0.0F}, {20.0F, 0.0F, 0.0F}, 60.0F, 1.0F, 0.1F, 300.0F);
    s.max_distance = 100.0F;
    return s;
}

} // namespace

TEST(GpuTerrainShadow, TerrainRoofShadowsTheFloorBeneath) {
    QUAT_REQUIRE_GPU(g);
    const ShadowScene setup = roof();
    const auto images = render(*g, setup);
    ASSERT_OK(images);
    const float open = red_at(images->with_terrain, setup.cam, k_open_sky);
    EXPECT_GT(open, 0.2F);
    // Without the terrain caster nothing blocks the sun under the roof.
    EXPECT_GT(red_at(images->without_terrain, setup.cam, k_under_roof), 0.9F * open);
    EXPECT_LT(red_at(images->with_terrain, setup.cam, k_under_roof), 0.2F * open);
}

// The mountain-forest case at scale: a 5.5 degree sun, a 1 km tile of 4 m
// quads (CDLOD levels above 0 in view), a 40 m ridge 50 m behind the camera.
ShadowScene low_sun_ridge() {
    ShadowScene s;
    constexpr std::uint32_t res = 257;
    s.map.resolution = res;
    s.map.tile_size_m = 1024.0F;
    s.map.heights.assign(static_cast<std::size_t>(res) * res, 0.0F);
    for (std::uint32_t z = 0; z < res; ++z) {
        for (std::uint32_t x = 0; x < 28; ++x) s.map.heights[z * res + x] = 40.0F; // x < -400
    }
    s.map.min_height = 0.0F;
    s.map.max_height = 40.0F;
    s.to_light = glm::normalize(glm::vec3(-0.995F, 0.096F, 0.0F));
    s.cam = occ::look_at({-350.0F, 3.0F, 0.0F}, {0.0F, 0.0F, 0.0F}, 55.0F, 1.0F, 0.3F, 2000.0F);
    s.max_distance = 600.0F;
    s.caster_distance = 250.0F;
    return s;
}

// The same ridge 300 m behind the camera, beyond a short cascade's depth
// range: it reaches the map only by pancaking (depth clamp), or through the
// caster reach.
ShadowScene far_ridge() {
    ShadowScene s = low_sun_ridge();
    s.cam = occ::look_at({-100.0F, 3.0F, 0.0F}, {100.0F, 0.0F, 0.0F}, 55.0F, 1.0F, 0.3F, 2000.0F);
    s.max_distance = 150.0F;
    return s;
}

TEST(GpuTerrainShadow, RidgeBeyondTheCascadeDepthStillShadows) {
    QUAT_REQUIRE_GPU(g);
    const ShadowScene setup = far_ridge();
    const auto images = render(*g, setup);
    ASSERT_OK(images);
    const glm::vec3 in_shadow(-40.0F, 0.0F, 0.0F); // 360 m east of the ridge
    const glm::vec3 in_sun(60.0F, 0.0F, 0.0F);     // beyond the ~415 m shadow
    const float lit = red_at(images->with_terrain, setup.cam, in_sun);
    const float dark = red_at(images->with_terrain, setup.cam, in_shadow);
    std::printf("[terrain shadow] far ridge: lit %.4f, shadowed %.4f (without casters %.4f)\n",
                static_cast<double>(lit), static_cast<double>(dark),
                static_cast<double>(red_at(images->without_terrain, setup.cam, in_shadow)));
    EXPECT_TRUE(lit_like_reference(*images, setup.cam, in_sun));
    EXPECT_LT(dark, 0.3F * lit) << "a caster beyond the cascade's depth range is lost";
}

// mountain-forest regression: the terrain casters still reach every cascade
// after mesh casters and an indirect draw the GPU culler emptied, recorded as
// this device's culler records it. Lavapipe applies an earlier count draw's
// count to later plain indirect draws; with that count 0 the terrain drew
// nothing. drawIndirectCount is withheld there (driver_info.hpp); this test
// fails if that gate goes.
TEST(GpuTerrainShadow, RidgeStillShadowsAfterAnEmptiedCasterDraw) {
    QUAT_REQUIRE_GPU(g);
    ShadowScene setup = ridge();
    setup.emptied_draw_first = true;
    const auto images = render(*g, setup);
    ASSERT_OK(images);
    const glm::vec3 in_shadow(-10.0F, 0.0F, 0.0F);
    const glm::vec3 in_sun(50.0F, 0.0F, 0.0F);
    const float lit = red_at(images->with_terrain, setup.cam, in_sun);
    const float dark = red_at(images->with_terrain, setup.cam, in_shadow);
    std::printf("[terrain shadow] after an emptied caster: lit %.4f, shadowed %.4f\n",
                static_cast<double>(lit), static_cast<double>(dark));
    EXPECT_TRUE(lit_like_reference(*images, setup.cam, in_sun));
    EXPECT_LT(dark, 0.3F * lit) << "the terrain casters were dropped after a culled mesh caster";
}

TEST(GpuTerrainShadow, LowSunRidgeShadowsAMeadowHundredsOfMetresAway) {
    QUAT_REQUIRE_GPU(g);
    const ShadowScene setup = low_sun_ridge();
    const auto images = render(*g, setup);
    ASSERT_OK(images);
    const glm::vec3 in_shadow(-250.0F, 0.0F, 0.0F); // 150 m east of the ridge
    const glm::vec3 in_sun(150.0F, 0.0F, 0.0F);     // beyond the ~415 m shadow
    const float lit = red_at(images->with_terrain, setup.cam, in_sun);
    const float dark = red_at(images->with_terrain, setup.cam, in_shadow);
    std::printf("[terrain shadow] low sun: lit %.4f, shadowed %.4f (without casters %.4f)\n",
                static_cast<double>(lit), static_cast<double>(dark),
                static_cast<double>(red_at(images->without_terrain, setup.cam, in_shadow)));
    EXPECT_TRUE(lit_like_reference(*images, setup.cam, in_sun));
    EXPECT_GT(red_at(images->without_terrain, setup.cam, in_shadow), 0.8F * lit);
    EXPECT_LT(dark, 0.3F * lit) << "the ridge casts no shadow on the meadow";
}

// A hill shadows the ground behind it under CDLOD, also when the hill is
// outside the camera's frustum (it reaches the cascades through the
// shadow-caster selection only): the mountain-forest meadow case.
TEST(GpuTerrainShadow, HillOutsideTheViewShadowsTheGroundBehindIt) {
    QUAT_REQUIRE_GPU(g);
    const ShadowScene setup = ridge();
    const auto images = render(*g, setup);
    ASSERT_OK(images);
    const glm::vec3 in_shadow(-10.0F, 0.0F, 0.0F); // 38 m east of the ridge
    const glm::vec3 in_sun(50.0F, 0.0F, 0.0F);     // beyond the shadow's reach
    const float lit = red_at(images->with_terrain, setup.cam, in_sun);
    std::printf("[terrain shadow] ridge: lit %.4f, shadowed %.4f (without casters %.4f)\n",
                static_cast<double>(lit),
                static_cast<double>(red_at(images->with_terrain, setup.cam, in_shadow)),
                static_cast<double>(red_at(images->without_terrain, setup.cam, in_shadow)));
    EXPECT_TRUE(lit_like_reference(*images, setup.cam, in_sun));
    EXPECT_GT(red_at(images->without_terrain, setup.cam, in_shadow), 0.8F * lit);
    EXPECT_LT(red_at(images->with_terrain, setup.cam, in_shadow), 0.3F * lit)
        << "the ridge behind the camera casts no shadow";
}

// #145 foggy-valley regression (R13.2 + R12): before CDLOD, every
// shadow_casters call refilled one CPU chunk list, so the rain-occlusion
// map's call (a +-48 m box around the camera) replaced the CSM's casters
// before the CSM recorded them, and terrain away from the camera stopped
// shadowing the sun wherever the ground was wet. The ridge behind the camera
// must still shadow the ground after a second collection elsewhere.
TEST(GpuTerrainShadow, ASecondCasterCollectionKeepsTheCsmsCasters) {
    QUAT_REQUIRE_GPU(g);
    ShadowScene setup = ridge();
    setup.second_caller = true;
    const auto images = render(*g, setup);
    ASSERT_OK(images);
    const glm::vec3 in_shadow(-10.0F, 0.0F, 0.0F);
    const glm::vec3 in_sun(50.0F, 0.0F, 0.0F);
    const float lit = red_at(images->with_terrain, setup.cam, in_sun);
    const float dark = red_at(images->with_terrain, setup.cam, in_shadow);
    std::printf("[terrain shadow] after a second collection: lit %.4f, shadowed %.4f\n",
                static_cast<double>(lit), static_cast<double>(dark));
    EXPECT_TRUE(lit_like_reference(*images, setup.cam, in_sun));
    EXPECT_LT(dark, 0.2F * lit) << "a second shadow_casters call changed the CSM's casters";
}
