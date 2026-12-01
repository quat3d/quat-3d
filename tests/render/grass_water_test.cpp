// Grass gives way to standing water (R14.1, #255): grass_generate evaluates
// the puddle depth of lib/standing_water.slang (the weather GBuffer pass's
// puddles) and thins blades where water stands. Compared blade by blade with the CPU
// mirror (engine/renderer/standing_water.hpp) on a tile whose concavity rises
// across X.

#include <array>
#include <cstdint>
#include <map>
#include <span>
#include <vector>
#include <tuple>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include "engine/renderer/grass.hpp"
#include "engine/renderer/grass_pass.hpp"
#include "engine/renderer/standing_water.hpp"
#include "engine/rhi/render_graph.hpp"
#include "render/wet_ground_fixture.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/grass_readback.hpp"

namespace {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
namespace sw = engine::renderer::standing_water;

constexpr float k_flooded = 0.45F; // WeatherSurfaces::puddle_level() when soaked

// A top-down orthographic view over the whole disc (culling removes nothing).
glm::mat4 overview(const glm::vec3& centre) {
    const glm::mat4 view = glm::lookAt(centre + glm::vec3(0.0F, 100.0F, 0.0F), centre,
                                       glm::vec3(0.0F, 0.0F, 1.0F));
    return glm::ortho(-120.0F, 120.0F, -120.0F, 120.0F, 1.0F, 300.0F) * view;
}

r::GrassFrame frame_over(float level) {
    r::GrassFrame frame;
    frame.settings.seed = 77;
    frame.settings.density = 20.0F;
    frame.settings.radius = 20.0F;
    frame.settings.terrain_only = true;
    frame.settings.lod_start = 1.0F;
    frame.settings.far_density = 1.0F;
    frame.camera = glm::vec3(0.0F, 2.0F, 0.0F);
    frame.draw_view_proj = frame.cull_view_proj = overview(frame.camera);
    frame.puddle_level = level;
    return frame;
}

// Concavity from -0.8 at x = -32 m to 0.8 at x = 32 m; flow 0.
glm::vec2 rising_hollow(glm::vec2 xz) { return {xz.x / 40.0F, 0.0F}; }

using Key = std::tuple<float, float>;
std::map<Key, r::GrassBladeGpu> by_root(const quat::test::GrassGenerated& gen) {
    std::map<Key, r::GrassBladeGpu> out;
    for (const r::GrassBladeGpu& b : gen.blades) out[{b.root.x, b.root.z}] = b;
    return out;
}

quat::test::GrassGenerated run(quat::test::GpuContext& g, r::GrassPass& pass,
                               r::GrassFrame frame, std::span<const r::TerrainHeightTile> tiles) {
    frame.terrain = tiles;
    rhi::RenderGraph graph;
    auto gen = quat::test::run_grass(g, pass, graph, frame);
    EXPECT_TRUE(gen.has_value()) << (gen ? "" : gen.error().message);
    return gen ? std::move(*gen) : quat::test::GrassGenerated{};
}

quat::test::GrassGenerated run(quat::test::GpuContext& g, r::GrassPass& pass,
                               r::GrassFrame frame, const r::TerrainHeightTile& tile) {
    const std::array<r::TerrainHeightTile, 1> tiles{tile};
    return run(g, pass, std::move(frame), tiles);
}

TEST(GpuGrassWater, DryWeatherLeavesTheFieldUnchanged) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::GrassPass::create(g->device, g->allocator, g->cache, g->transfer, g->shader_dir, 1);
    ASSERT_OK(pass);
    auto tile = quat::test::make_water_tile(*g, glm::vec2(-32.0F), 64.0F, 65, rising_hollow);
    ASSERT_OK(tile);
    // The same field with and without attributes (flat, dry stand-in) when
    // no water stands: bit-identical blades.
    r::TerrainHeightTile bare = tile->tile;
    bare.attributes = VK_NULL_HANDLE;
    const auto with = run(*g, *pass, frame_over(0.0F), tile->tile);
    const auto without = run(*g, *pass, frame_over(0.0F), bare);
    ASSERT_GT(with.blades.size(), 1000U);
    ASSERT_EQ(with.blades.size(), without.blades.size());
    const auto a = by_root(with);
    const auto b = by_root(without);
    for (const auto& [k, blade] : a) {
        const auto it = b.find(k);
        ASSERT_NE(it, b.end());
        EXPECT_EQ(blade.packed, it->second.packed);
    }
}

TEST(GpuGrassWater, BladesGiveWayWhereWaterStands) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::GrassPass::create(g->device, g->allocator, g->cache, g->transfer, g->shader_dir, 1);
    ASSERT_OK(pass);
    auto tile = quat::test::make_water_tile(*g, glm::vec2(-32.0F), 64.0F, 65, rising_hollow);
    ASSERT_OK(tile);
    const auto dry = by_root(run(*g, *pass, frame_over(0.0F), tile->tile));
    const auto wet = by_root(run(*g, *pass, frame_over(k_flooded), tile->tile));

    // Water only removes or shrinks blades; it never adds any.
    for (const auto& [k, blade] : wet) ASSERT_TRUE(dry.contains(k));

    // Blade by blade against the CPU mirror: where it keeps all the grass
    // the blade is unchanged, where it keeps none the blade is gone.
    std::uint32_t in_water = 0;
    std::uint32_t on_dry_ground = 0;
    std::uint32_t mismatches = 0;
    for (const auto& [k, blade] : dry) {
        const glm::vec2 xz(blade.root.x, blade.root.z);
        const float keep = sw::grass_keep(k_flooded, 1.0F, xz, tile->ground(xz));
        const auto it = wet.find(k);
        if (keep <= 0.0F) {
            ++in_water;
            mismatches += it != wet.end() ? 1U : 0U;
        } else if (keep >= 1.0F) {
            ++on_dry_ground;
            mismatches += it == wet.end() || it->second.packed != blade.packed ? 1U : 0U;
        }
    }
    EXPECT_GT(in_water, 300U) << "the hollow side floods";
    EXPECT_GT(on_dry_ground, 300U) << "the crest side stays dry";
    // Bilinear weights and unorm8 attributes may round a texel's worth of
    // blades at the very ends of the shoreline ramps the other way.
    EXPECT_LE(mismatches, (in_water + on_dry_ground) / 200) << "GPU and CPU disagree";

    // Density inside the water falls to nothing.
    std::uint32_t wet_in_water = 0;
    for (const auto& [k, blade] : wet) {
        const glm::vec2 xz(blade.root.x, blade.root.z);
        if (sw::cover(k_flooded, 1.0F, xz, tile->ground(xz)) > 0.99F) ++wet_in_water;
    }
    EXPECT_EQ(wet_in_water, 0U);
}

// Four tiles around the camera, bound in an order unlike their layout, one
// of them flat with only a drainage line (flow) to gather water: blade by
// blade the grass gives way where the CPU mirror floods the right tile, so a
// tile bound to the wrong slot or a dropped flow term changes the field.
TEST(GpuGrassWater, BladesFollowEachTileAndItsDrainage) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::GrassPass::create(g->device, g->allocator, g->cache, g->transfer, g->shader_dir, 1);
    ASSERT_OK(pass);
    struct Spec {
        glm::vec2 origin;
        glm::vec2 (*attributes)(glm::vec2);
    };
    const std::array<Spec, 4> specs{{
        {{0.0F, 0.0F}, [](glm::vec2) { return glm::vec2(-1.0F, 0.0F); }},          // crest
        {{-32.0F, -32.0F}, [](glm::vec2 xz) { return glm::vec2(-xz.y / 25.0F, 0.0F); }},
        {{0.0F, -32.0F}, [](glm::vec2 xz) { return glm::vec2(0.0F, xz.x / 20.0F); }}, // drainage
        {{-32.0F, 0.0F}, [](glm::vec2 xz) { return glm::vec2(-xz.x / 25.0F, 0.0F); }},
    }};
    std::vector<quat::test::WaterTile> tiles;
    for (const Spec& sp : specs) {
        auto t = quat::test::make_water_tile(*g, sp.origin, 32.0F, 33, sp.attributes);
        ASSERT_OK(t);
        tiles.push_back(std::move(*t));
    }
    std::vector<r::TerrainHeightTile> bound;
    std::vector<const quat::test::WaterTile*> order;
    for (const quat::test::WaterTile& t : tiles) {
        bound.push_back(t.tile);
        order.push_back(&t);
    }
    const auto dry = by_root(run(*g, *pass, frame_over(0.0F), bound));
    const auto wet = by_root(run(*g, *pass, frame_over(k_flooded), bound));
    std::uint32_t in_water = 0;
    std::uint32_t on_dry_ground = 0;
    std::uint32_t channel_water = 0;
    std::uint32_t mismatches = 0;
    for (const auto& [k, blade] : dry) {
        const glm::vec2 xz(blade.root.x, blade.root.z);
        const float keep = sw::grass_keep(k_flooded, 1.0F, xz, quat::test::ground_over(order, xz));
        const auto it = wet.find(k);
        if (keep <= 0.0F) {
            ++in_water;
            channel_water += xz.x > 0.0F && xz.y < 0.0F ? 1U : 0U;
            mismatches += it != wet.end() ? 1U : 0U;
        } else if (keep >= 1.0F) {
            ++on_dry_ground;
            mismatches += it == wet.end() || it->second.packed != blade.packed ? 1U : 0U;
        }
    }
    EXPECT_GT(in_water, 300U);
    EXPECT_GT(on_dry_ground, 300U);
    EXPECT_GT(channel_water, 50U) << "the drainage line floods by its flow alone";
    EXPECT_LE(mismatches, (in_water + on_dry_ground) / 200) << "GPU and CPU disagree";
}

} // namespace
