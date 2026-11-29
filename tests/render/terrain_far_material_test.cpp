// The layered terrain material (R26.1) on the CDLOD far field (R27.2): the
// far bucket shades with the same material (its set 0 carries the material,
// default paint and flat, dry attributes), and the altitude rules read the
// uncurved terrain height H, not the drawn position the curvature drop
// lowers (#183's merge plan). A flat world under a snow layer above -10 m
// must be snow out to the horizon; reading the curved height would turn the
// ground past ~11 km (drop > 10 m) back to the base layer.

#include <cstdint>
#include <expected>
#include <utility>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "../terrain/cdlod_world.hpp"
#include "engine/renderer/mesh_pass.hpp"
#include "engine/renderer/terrain_pass.hpp"
#include "engine/rhi/render_graph.hpp"
#include "engine/terrain/cdlod.hpp"
#include "engine/terrain/far_field.hpp"
#include "engine/terrain/material.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/render_readback.hpp"

namespace {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
namespace t = engine::terrain;
using namespace cdlod_test;

constexpr float k_far_quad_m = 128.0F; // 8 km tiles: the far levels reach 512 km

// A flat page (height 0) on `page`'s placement.
t::Heightmap flat_map(const OwnedPage& page) {
    t::Heightmap m;
    m.resolution = page.page.resolution;
    m.tile_size_m = page.page.extent() * k_far_quad_m;
    m.heights.assign(static_cast<std::size_t>(m.resolution) * m.resolution, 0.0F);
    m.min_height = 0.0F;
    m.max_height = 0.0F;
    return m;
}

// Grass, with snow wherever the (world) altitude is above -10 m: all of a
// flat world at height 0. Untextured (no sets are cooked for tests), so each
// layer draws its fallback colour.
t::TerrainMaterial snow_above_minus_ten() {
    t::TerrainMaterial m;
    m.layers.resize(2);
    m.layers[0].texture_set = "grass";
    m.layers[1].texture_set = "snow";
    m.layers[1].rule.altitude_m = {-10.0F, 100000.0F};
    m.layers[1].rule.altitude_softness_m = 1.0F;
    m.layers[1].rule.altitude_ref = t::AltitudeRef::world;
    for (auto& l : m.layers) l.rule.noise = 0.0F;
    m.macro_strength = 0.0F;
    return m;
}

} // namespace

TEST(GpuTerrainMaterial, FarFieldAltitudeRulesReadTheUncurvedHeight) {
    QUAT_REQUIRE_GPU(g);
    auto mesh = r::MeshPass::create(g->device, g->allocator, g->cache, g->transfer, g->shader_dir);
    ASSERT_OK(mesh);
    auto terrain =
        r::TerrainPass::create(g->device, g->allocator, g->cache, g->transfer, g->shader_dir);
    if (!terrain && !g->device.non_uniform_image_indexing()) {
        GTEST_SKIP() << "no shaderSampledImageArrayNonUniformIndexing";
    }
    ASSERT_OK(terrain);
    terrain->set_material(snow_above_minus_ten());
    terrain->wait_for_textures();

    const World world(glm::ivec2(k_q / 2), glm::ivec2(0, 0), 0, 1.0F);
    t::CdlodConfig cfg = config();
    cfg.tile_size_m = static_cast<float>(k_q) * k_far_quad_m;
    cfg.view_distance_m = 150'000.0F;
    for (const auto& [coord, page] : world.tiles) {
        ASSERT_OK(terrain->set_tile(coord, flat_map(*page), g->transfer));
    }
    for (std::uint32_t i = 0; i < world.far.size(); ++i) {
        t::FarFieldStreamer::Level level;
        level.placement.origin = world.far[i]->page.origin;
        level.placement.step = static_cast<std::int32_t>(world.far[i]->page.step);
        level.placement.resolution = world.far[i]->page.resolution;
        level.map = flat_map(*world.far[i]);
        ASSERT_OK(terrain->set_far_level(i, level, g->transfer));
    }
    terrain->set_lod(cfg);
    terrain->tick(r::terrain_fade_seconds);

    // 300 m above the tile's centre, 1 degree down at the horizon (0.56
    // degrees down, ~62 km away) through a 10 degree lens: the rows above
    // the centre see ground from ~11 km (where the drop passes 10 m) out to
    // the horizon, the bottom rows ~3 km away.
    const glm::vec3 eye(0.0F, 300.0F, 0.0F);
    const glm::mat4 view =
        glm::lookAt(eye, eye + glm::vec3(0.0F, -0.01745F, 1.0F), glm::vec3(0.0F, 1.0F, 0.0F));
    constexpr float fov = glm::radians(10.0F);
    glm::mat4 proj = glm::perspective(fov, 2.0F, 1.0F, 200'000.0F);
    proj[1][1] *= -1.0F;
    const glm::mat4 vp = proj * view;
    constexpr VkExtent2D extent{256, 128};

    std::expected<quat::test::HostImage, engine::core::Error> albedo =
        std::unexpected(engine::core::Error{"no frame"});
    // Page bounds build over the first frames; the last frame draws them all.
    for (int frame = 0; frame < 6; ++frame) {
        terrain->tick(1.0F / 60.0F);
        rhi::TransientImagePool pool(g->device, g->allocator);
        rhi::RenderGraph graph(pool);
        auto targets = mesh->add_to_graph(graph, extent, vp, r::InstancedDrawList{});
        ASSERT_OK(targets);
        terrain->add_to_graph(graph, *targets, extent, vp, eye, glm::vec3(0.0F), 1.0e6F, fov);
        albedo = quat::test::render_to_host(*g, graph, targets->albedo, extent, 4);
        ASSERT_OK(albedo);
    }

    // Every terrain pixel is snow (bright), the far field's included: rows
    // just below the horizon are tens of kilometres out.
    int terrain_px = 0;
    int base_px = 0;
    int horizon_rows_px = 0;
    for (std::uint32_t y = 0; y < extent.height; ++y) {
        for (std::uint32_t x = 0; x < extent.width; ++x) {
            const glm::ivec4 c = albedo->rgba8(x, y);
            if (c.a == 0) continue; // sky
            ++terrain_px;
            if (y < extent.height / 2) ++horizon_rows_px; // beyond ~11 km
            if (c.r < 128) ++base_px;
        }
    }
    ASSERT_GT(terrain_px, 0);
    ASSERT_GT(horizon_rows_px, 0) << "the frame shows no distant ground";
    EXPECT_EQ(base_px, 0) << "far ground lost its snow: the altitude rule read the curved height";
}
