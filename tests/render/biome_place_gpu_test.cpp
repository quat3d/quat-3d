// GPU biome placement (ROADMAP R14.4): lib/biome_common.slang, loaded with
// strict float, decides every candidate as the CPU reference
// (src/scene/biome_place.cpp) does and places the kept ones at the same bits:
// lattice positions, rule weights, competition across tile edges (pending on
// the rim), and the look. Every division and square root on both sides is
// det_float's rcp / rsqrt, so the comparison is exact, not within a margin.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/rhi/descriptor_buffer.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/scene/biome.hpp"
#include "engine/scene/biome_place.hpp"
#include "engine/terrain/heightmap.hpp"
#include "renderer/compute_kernel.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"

namespace {

namespace rhi = engine::rhi;
namespace rd = engine::renderer::detail;
namespace s = engine::scene;
namespace t = engine::terrain;

constexpr std::uint32_t k_res = 65;  // 1 m texels
constexpr float         k_size = 64.0F;

// Heights from the global texel lattice (exact in float, so shared edge
// texels hold the same bits on both tiles): a ramp, a ridge across it and
// integer-hash bumps.
float ground(std::int32_t gx, std::int32_t gz) {
    const auto h = static_cast<std::uint32_t>(gx * 73856093 ^ gz * 19349663);
    const float bump = static_cast<float>((h >> 7U) % 64U) * 0.0625F;
    const float ridge = static_cast<float>(std::abs(((gx + 2 * gz) % 48 + 48) % 48 - 24)) * 0.5F;
    return static_cast<float>(gx) * 0.375F + ridge + bump;
}

t::Heightmap make_tile(std::int32_t tx, std::int32_t tz, bool fields) {
    t::Heightmap m;
    m.resolution = k_res;
    m.tile_size_m = k_size;
    m.heights.resize(static_cast<std::size_t>(k_res) * k_res);
    const auto o = static_cast<std::int32_t>(k_res - 1);
    for (std::uint32_t z = 0; z < k_res; ++z) {
        for (std::uint32_t x = 0; x < k_res; ++x) {
            m.heights[z * k_res + x] = ground(tx * o + static_cast<std::int32_t>(x), tz * o + static_cast<std::int32_t>(z));
        }
    }
    if (fields) {
        m.fields.resolution = k_res;
        m.fields.texels.resize(static_cast<std::size_t>(k_res) * k_res * 4);
        for (std::size_t i = 0; i < m.fields.texels.size(); ++i) {
            m.fields.texels[i] = static_cast<std::uint16_t>((i * 2654435761U) >> 16U);
        }
    }
    return m;
}

s::Biome probe_biome() {
    s::Biome b;
    b.seed = 11;
    s::BiomeRecipe trees;
    trees.name = "trees";
    trees.density = 0.04F;
    trees.min_spacing = 2.0F;
    trees.priority = 2;
    trees.clearance_m = 5.0F;
    trees.slope = {.enabled = true, .min = 0.0F, .max = 35.0F, .soft = 6.0F};
    trees.aspect = {.enabled = true, .facing_deg = 200.0F, .min_alignment = -0.2F, .soft = 0.6F};
    trees.tree_line = {.enabled = true, .altitude_m = 70.0F, .falloff_m = 12.0F, .warm_deg = 160.0F,
                       .aspect_shift_m = 9.0F};
    trees.scale_range = {0.8F, 1.4F};
    trees.align_to_normal = 0.2F;
    s::BiomeRecipe shrubs;
    shrubs.name = "shrubs";
    shrubs.density = 0.5F;
    shrubs.priority = 1;
    shrubs.clearance_m = 1.0F;
    shrubs.height = {.enabled = true, .min = 6.0F, .max = 60.0F, .soft = 4.0F};
    shrubs.flow = {.enabled = true, .min = 0.1F, .max = 0.8F, .soft = 0.15F};
    shrubs.curvature = {.enabled = true, .min = 0.2F, .max = 1.0F, .soft = 0.2F};
    shrubs.cluster = {.scale_m = 9.0F, .strength = 0.7F};
    shrubs.align_to_normal = 0.6F;
    shrubs.base_offset = -0.1F;
    s::BiomeRecipe grass;
    grass.name = "grass";
    grass.density = 1.5F;
    grass.priority = 1; // ties the shrubs: only the trees clear it
    grass.random_yaw = false;
    grass.slope = {.enabled = true, .min = 3.0F, .max = 50.0F, .soft = 3.0F};
    grass.deposition = {.enabled = true, .min = 0.0F, .max = 0.7F, .soft = 0.1F};
    grass.wear = {.enabled = true, .min = 0.0F, .max = 0.9F};
    b.recipes = {trees, shrubs, grass};
    return b;
}

// ProbeTile of biome_place_probe.slang (std430, 48 bytes).
struct ProbeTile {
    float         origin[3];
    float         size;
    float         inv_texel;
    float         texel;
    std::int32_t  top;
    std::uint32_t has_fields;
    std::uint32_t heights_offset;
    std::uint32_t fields_offset;
    std::uint32_t pad[2];
};
static_assert(sizeof(ProbeTile) == 48);

struct ProbePush {
    std::uint32_t seed = 0;
    std::uint32_t recipe = 0;
    std::uint32_t recipe_count = 0;
    std::uint32_t tile_count = 0;
    std::uint32_t home = 0;
    std::int32_t  x0 = 0;
    std::int32_t  z0 = 0;
    std::uint32_t nx = 0;
    std::uint32_t nz = 0;
    std::uint32_t pad[3] = {};
};

bool same_bits(float a, float b) { return std::memcmp(&a, &b, sizeof a) == 0; }

} // namespace

namespace {

struct Totals {
    std::uint64_t compared = 0;
    std::uint64_t suppressed = 0;
    std::uint64_t pending = 0;
};

// Every lattice cell of every recipe on every tile of `world`, on the GPU
// (biome_place_probe.slang) against biome_place_tile with competitors on all
// of `world`: statuses, counts and placement bits.
void compare_on_gpu(quat::test::GpuContext& g, const s::Biome& biome, const std::vector<s::BiomeGround>& world,
                    Totals& totals) {
    const rhi::DescriptorBufferFunctions fns = rhi::DescriptorBufferFunctions::load(g.device.handle());
    ASSERT_TRUE(fns.valid());
    const std::array<rhi::BindingRequest, 5> bindings{{
        {"g_recipes", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
        {"g_tiles", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
        {"g_heights", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
        {"g_fields", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
        {"g_out", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    }};
    auto kernel = rd::build_compute_kernel(g.device, fns, g.cache, g.shader_dir, "biome_place_probe", bindings,
                                           sizeof(ProbePush), "biome place probe", "compute_main", true);
    ASSERT_OK(kernel);

    std::vector<s::BiomeRecipeConstants> recipes;
    for (std::uint32_t i = 0; i < biome.recipes.size(); ++i) {
        recipes.push_back(s::biome_recipe_constants(biome.recipes[i], i));
    }
    std::vector<ProbeTile> tiles;
    std::vector<float> heights;
    std::vector<glm::vec4> fields(1, glm::vec4(0.0F));
    for (const s::BiomeGround& w : world) {
        const t::Heightmap& m = *w.map;
        ProbeTile pt{};
        pt.origin[0] = w.origin.x;
        pt.origin[1] = w.origin.y;
        pt.origin[2] = w.origin.z;
        pt.size = m.tile_size_m;
        pt.inv_texel = 1.0F / m.metres_per_texel();
        pt.texel = m.metres_per_texel();
        pt.top = static_cast<std::int32_t>(m.resolution) - 1;
        pt.has_fields = m.fields.valid() ? 1U : 0U;
        pt.heights_offset = static_cast<std::uint32_t>(heights.size());
        pt.fields_offset = static_cast<std::uint32_t>(fields.size());
        heights.insert(heights.end(), m.heights.begin(), m.heights.end());
        if (m.fields.valid()) {
            for (std::uint32_t z = 0; z < m.resolution; ++z) {
                for (std::uint32_t x = 0; x < m.resolution; ++x) {
                    fields.push_back(m.fields.at(static_cast<std::int32_t>(x), static_cast<std::int32_t>(z)));
                }
            }
        }
        tiles.push_back(pt);
    }

    const auto host_buffer = [&](VkDeviceSize bytes) {
        return g.allocator.create_buffer(
            bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
            VMA_MEMORY_USAGE_AUTO, VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT);
    };
    const auto upload = [&](const void* data, VkDeviceSize bytes) {
        auto buf = host_buffer(bytes);
        if (buf) {
            std::memcpy(buf->mapped(), data, bytes);
            (void)buf->flush();
        }
        return buf;
    };
    auto recipe_buf = upload(recipes.data(), recipes.size() * sizeof(recipes[0]));
    auto tile_buf = upload(tiles.data(), tiles.size() * sizeof(tiles[0]));
    auto height_buf = upload(heights.data(), heights.size() * sizeof(float));
    auto field_buf = upload(fields.data(), fields.size() * sizeof(glm::vec4));
    ASSERT_OK(recipe_buf);
    ASSERT_OK(tile_buf);
    ASSERT_OK(height_buf);
    ASSERT_OK(field_buf);

    for (std::uint32_t home = 0; home < world.size(); ++home) {
        for (std::uint32_t ri = 0; ri < biome.recipes.size(); ++ri) {
            SCOPED_TRACE("tile " + std::to_string(home) + " recipe " + biome.recipes[ri].name);
            // The CPU reference, competitors on all four tiles.
            std::vector<s::BiomePlacement> cpu;
            const s::BiomeTileStats stats = s::biome_place_tile(biome, ri, world[home], cpu, {}, world);
            totals.suppressed += stats.suppressed;
            totals.pending += stats.pending;

            // The same lattice range (one cell of slack on each side: cells
            // off the home tile report status 0 on the GPU and are skipped
            // on the CPU).
            const float cell = recipes[ri].cell;
            ProbePush push;
            push.seed = biome.seed;
            push.recipe = ri;
            push.recipe_count = static_cast<std::uint32_t>(recipes.size());
            push.tile_count = static_cast<std::uint32_t>(tiles.size());
            push.home = home;
            push.x0 = static_cast<std::int32_t>(std::floor(world[home].origin.x / cell)) - 1;
            push.z0 = static_cast<std::int32_t>(std::floor(world[home].origin.z / cell)) - 1;
            push.nx = static_cast<std::uint32_t>(std::ceil(world[home].map->tile_size_m / cell)) + 3U;
            push.nz = push.nx;
            const std::uint32_t cells = push.nx * push.nz;
            const VkDeviceSize out_bytes = static_cast<VkDeviceSize>(cells) * 3U * sizeof(glm::vec4);
            auto out_buf = host_buffer(out_bytes);
            ASSERT_OK(out_buf);
            auto set = rd::make_descriptor(g.device, g.allocator, fns, *kernel);
            ASSERT_OK(set);
            const auto bind = [&](std::size_t slot, const rhi::GpuBuffer& b, VkDeviceSize bytes) {
                set->write_storage_buffer(kernel->slots[slot], rhi::buffer_device_address(g.device.handle(), b),
                                          bytes);
            };
            bind(0, *recipe_buf, recipes.size() * sizeof(recipes[0]));
            bind(1, *tile_buf, tiles.size() * sizeof(tiles[0]));
            bind(2, *height_buf, heights.size() * sizeof(float));
            bind(3, *field_buf, fields.size() * sizeof(glm::vec4));
            bind(4, *out_buf, out_bytes);
            ASSERT_OK(quat::test::submit_and_wait(g.device, [&](VkCommandBuffer cmd) {
                kernel->dispatch(cmd, *set, &push, rd::groups_of(cells, 64), 1, 1);
                VkMemoryBarrier2 to_host{};
                to_host.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
                to_host.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
                to_host.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
                to_host.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
                to_host.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
                VkDependencyInfo dep{};
                dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
                dep.memoryBarrierCount = 1;
                dep.pMemoryBarriers = &to_host;
                vkCmdPipelineBarrier2(cmd, &dep);
            }));
            ASSERT_OK(out_buf->invalidate_mapped());
            std::vector<glm::vec4> out(static_cast<std::size_t>(cells) * 3U);
            std::memcpy(out.data(), out_buf->mapped(), out_bytes);

            std::array<std::uint32_t, 5> by_status{};
            std::vector<std::size_t> placed;
            for (std::size_t i = 0; i < cells; ++i) {
                const auto st = static_cast<std::uint32_t>(out[3 * i].x);
                ASSERT_LT(st, 5U);
                ++by_status[st];
                if (st == 2U) placed.push_back(i);
            }
            EXPECT_EQ(by_status[1] + by_status[2] + by_status[3] + by_status[4], stats.candidates);
            EXPECT_EQ(by_status[2], stats.kept);
            EXPECT_EQ(by_status[3], stats.suppressed);
            EXPECT_EQ(by_status[4], stats.pending);
            ASSERT_EQ(placed.size(), cpu.size());
            for (std::size_t k = 0; k < cpu.size(); ++k) {
                const glm::vec4 pos = out[3 * placed[k] + 1];
                const glm::vec4 rot = out[3 * placed[k] + 2];
                const s::BiomePlacement& c = cpu[k];
                const bool same = same_bits(pos.x, c.position.x) && same_bits(pos.y, c.position.y) &&
                                  same_bits(pos.z, c.position.z) && same_bits(pos.w, c.scale) &&
                                  same_bits(rot.x, c.rotation.x) && same_bits(rot.y, c.rotation.y) &&
                                  same_bits(rot.z, c.rotation.z) && same_bits(rot.w, c.rotation.w);
                EXPECT_TRUE(same) << "placement " << k << ": GPU (" << pos.x << ", " << pos.y << ", " << pos.z
                                  << ") x" << pos.w << " vs CPU (" << c.position.x << ", " << c.position.y << ", "
                                  << c.position.z << ") x" << c.scale;
                if (!same) break;
            }
            totals.compared += cpu.size();
        }
    }
}
} // namespace

TEST(GpuBiomePlace, MatchesTheCpuReferenceBitForBit) {
    QUAT_REQUIRE_GPU(g);
    // 2x2 tiles; the diagonal pair are vista tiles with erosion fields.
    const s::Biome biome = probe_biome();
    std::vector<t::Heightmap> maps;
    std::vector<s::BiomeGround> world;
    for (std::int32_t tz = 0; tz < 2; ++tz) {
        for (std::int32_t tx = 0; tx < 2; ++tx) maps.push_back(make_tile(tx, tz, tx == tz));
    }
    for (std::size_t i = 0; i < maps.size(); ++i) {
        const float ox = static_cast<float>(i % 2) * k_size;
        const float oz = static_cast<float>(i / 2) * k_size;
        world.push_back({&maps[i], glm::vec3(ox - 10.0F, 3.5F, oz + 20.0F)});
    }

    Totals totals;
    compare_on_gpu(*g, biome, world, totals);
    std::printf("[biome place] %llu GPU placements compared with the CPU reference\n",
                static_cast<unsigned long long>(totals.compared));
    EXPECT_GT(totals.compared, 3000U);
    // The probe covers every outcome somewhere across the tiles.
    EXPECT_GT(totals.suppressed, 0U);
    EXPECT_GT(totals.pending, 0U);
}

// The CPU reference's boundary cases (tests/scene/biome_place_test.cpp), on
// the GPU: a candidate exactly on a tile edge belongs to the +x tile only,
// and a competitor exactly at the clearance radius does not suppress while
// one float further out does.
TEST(GpuBiomePlace, BoundaryCasesMatchTheCpuReference) {
    QUAT_REQUIRE_GPU(g);
    s::Biome open;
    s::BiomeRecipe meadow;
    meadow.name = "meadow";
    meadow.density = 0.3F; // no rules: every candidate is kept
    open.recipes = {meadow};
    const t::Heightmap base = make_tile(0, 0, false);
    std::vector<s::BiomePlacement> all;
    (void)s::biome_place_tile(open, 0, {&base, glm::vec3(0.0F)}, all);
    const auto it = std::ranges::find_if(all, [](const s::BiomePlacement& p) {
        return p.position.x > 20.0F && p.position.x < 40.0F && p.position.z > 20.0F && p.position.z < 40.0F;
    });
    ASSERT_NE(it, all.end());
    const float edge = it->position.x;
    const std::vector<s::BiomeGround> split{{&base, glm::vec3(edge - k_size, 0.0F, 0.0F)},
                                            {&base, glm::vec3(edge, 0.0F, 0.0F)}};
    std::vector<s::BiomePlacement> west;
    std::vector<s::BiomePlacement> east;
    (void)s::biome_place_tile(open, 0, split[0], west, {}, split);
    (void)s::biome_place_tile(open, 0, split[1], east, {}, split);
    const auto has = [&](const std::vector<s::BiomePlacement>& ps) {
        return std::ranges::any_of(ps, [&](const s::BiomePlacement& p) {
            return p.position.x == edge && p.position.z == it->position.z;
        });
    };
    ASSERT_FALSE(has(west));
    ASSERT_TRUE(has(east));
    Totals edge_totals;
    compare_on_gpu(*g, open, split, edge_totals); // the GPU's per-tile counts and bits equal the CPU's
    EXPECT_GT(edge_totals.compared, 0U);

    // Trees clearing shrubs over 2x2 tiles; a shrub whose nearest tree is at
    // an exactly representable distance.
    s::Biome wood;
    wood.seed = 9;
    s::BiomeRecipe trees = meadow;
    trees.name = "trees";
    trees.density = 0.01F;
    trees.priority = 1;
    s::BiomeRecipe shrubs = meadow;
    shrubs.name = "shrubs";
    shrubs.density = 0.5F;
    wood.recipes = {trees, shrubs};
    std::vector<t::Heightmap> maps;
    for (std::int32_t tz = 0; tz < 2; ++tz) {
        for (std::int32_t tx = 0; tx < 2; ++tx) maps.push_back(make_tile(tx, tz, false));
    }
    std::vector<s::BiomeGround> world;
    for (std::size_t i = 0; i < maps.size(); ++i) {
        world.push_back({&maps[i], glm::vec3(static_cast<float>(i % 2) * k_size, 0.0F,
                                             static_cast<float>(i / 2) * k_size)});
    }
    std::vector<s::BiomePlacement> tree_list;
    std::vector<s::BiomePlacement> shrub_list;
    for (const s::BiomeGround& tile : world) {
        (void)s::biome_place_tile(wood, 0, tile, tree_list, {}, world);
        (void)s::biome_place_tile(wood, 1, tile, shrub_list, {}, world);
    }
    float radius = 0.0F;
    const s::BiomePlacement* target = nullptr;
    for (const s::BiomePlacement& shrub : shrub_list) {
        if (shrub.position.x < 40.0F || shrub.position.x > 88.0F || shrub.position.z < 40.0F ||
            shrub.position.z > 88.0F) {
            continue;
        }
        std::vector<float> ds;
        for (const s::BiomePlacement& tree : tree_list) {
            const float dx = tree.position.x - shrub.position.x;
            const float dz = tree.position.z - shrub.position.z;
            ds.push_back(dx * dx + dz * dz);
        }
        std::ranges::sort(ds);
        const float r = std::sqrt(ds[0]);
        for (const float cand : {std::nextafter(r, 0.0F), r, std::nextafter(r, 100.0F)}) {
            const float up = std::nextafter(cand, 100.0F);
            if (cand * cand == ds[0] && up * up < ds[1] && cand > 0.5F && cand < 25.0F) radius = cand;
        }
        if (radius > 0.0F) {
            target = &shrub;
            break;
        }
    }
    ASSERT_NE(target, nullptr);
    for (const float clearance : {radius, std::nextafter(radius, 100.0F)}) {
        SCOPED_TRACE("clearance " + std::to_string(clearance));
        s::Biome c = wood;
        c.recipes[0].clearance_m = clearance;
        std::vector<s::BiomePlacement> placed;
        for (const s::BiomeGround& tile : world) (void)s::biome_place_tile(c, 1, tile, placed, {}, world);
        const bool kept = std::ranges::any_of(placed, [&](const s::BiomePlacement& p) {
            return p.position.x == target->position.x && p.position.z == target->position.z;
        });
        EXPECT_EQ(kept, clearance == radius); // strict d^2 < r^2 on the CPU ...
        Totals totals;
        compare_on_gpu(*g, c, world, totals); // ... and the GPU decides every cell the same way
        EXPECT_GT(totals.suppressed, 0U);
    }
}
