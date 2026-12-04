// Clustered decals (R24.2): decal_cluster_cull.slang's per-cluster lists,
// read back and compared with the CPU reference (decal_clusters.hpp).

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <random>
#include <span>
#include <sstream>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "decal_gpu_scene.hpp"
#include "engine/renderer/decal_clusters.hpp"
#include "engine/renderer/decal_pass.hpp"
#include "engine/renderer/light_cull_pass.hpp"
#include "engine/rhi/shader_reflection.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_submit.hpp"

namespace {

using namespace quat::test::decal_scene;

constexpr VkDeviceSize k_grid_bytes = VkDeviceSize{r::cluster_count} * 2 * sizeof(std::uint32_t);
constexpr VkDeviceSize k_index_bytes =
    VkDeviceSize{r::max_cluster_decal_indices} * sizeof(std::uint32_t);
constexpr VkDeviceSize k_bounds_bytes = VkDeviceSize{r::decal_max_count} * sizeof(r::DecalBoundsGpu);

// A camera 6 m up and 10 m back, looking at the origin.
const glm::mat4 k_view = glm::lookAt(glm::vec3(0.0F, 6.0F, 10.0F), glm::vec3(0.0F),
                                     glm::vec3(0.0F, 1.0F, 0.0F));
[[nodiscard]] glm::mat4 projection() {
    glm::mat4 p = glm::perspective(glm::radians(60.0F), 1.0F, 0.1F, 60.0F);
    p[1][1] *= -1.0F;
    return p;
}

struct Readback {
    std::vector<std::uint32_t>     grid;
    std::vector<std::uint32_t>     indices;
    std::vector<r::DecalBoundsGpu> bounds;
    bool                           declared = false;

    [[nodiscard]] std::vector<std::uint32_t> list(std::uint32_t cluster) const {
        const std::uint32_t offset = grid[cluster * 2];
        const std::uint32_t count = grid[cluster * 2 + 1];
        return {indices.begin() + offset, indices.begin() + offset + count};
    }
};

[[nodiscard]] std::expected<rhi::GpuBuffer, Error> host(rhi::GpuAllocator& a, VkDeviceSize bytes) {
    return a.create_buffer(bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, VMA_MEMORY_USAGE_AUTO,
                           VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT |
                               VMA_ALLOCATION_CREATE_MAPPED_BIT);
}

// One frame: the floor's GBuffer, the decals, the light cull (no lights:
// only its clusters) and the decal cluster cull, read back.
[[nodiscard]] std::expected<Readback, Error> run(quat::test::GpuContext& g, Renderer& rnd,
                                                 r::LightCullPass& lights,
                                                 std::span<const r::DecalGpu> decals) {
    auto grid = host(g.allocator, k_grid_bytes);
    auto indices = host(g.allocator, k_index_bytes);
    auto bounds = host(g.allocator, k_bounds_bytes);
    if (!grid || !indices || !bounds) return std::unexpected(Error{"readback buffers"});
    // Pre-filled, so a frame that declares nothing reads back as unwritten.
    std::memset(grid->mapped(), 0xFF, k_grid_bytes);

    rhi::TransientImagePool pool(g.device, g.allocator);
    rhi::RenderGraph graph(pool);
    const glm::mat4 vp = projection() * k_view;
    auto gbuffer = rnd.floor_gbuffer(graph, vp);
    if (!gbuffer) return std::unexpected(gbuffer.error());
    const r::DecalPassInputs in{.decals = decals,
                                .textures = {},
                                .view_proj = vp,
                                .inv_view_proj = glm::inverse(vp),
                                .camera = glm::vec3(glm::inverse(k_view)[3]),
                                .extent = k_extent};
    if (auto d = rnd.decal_pass().add_to_graph(graph, *gbuffer, in); !d) {
        return std::unexpected(d.error());
    }
    auto cl = lights.add_to_graph(graph, k_view, projection(), {});
    if (!cl) return std::unexpected(cl.error());
    auto clustered = rnd.decal_pass().add_cluster_cull(graph, *cl);
    if (!clustered) return std::unexpected(clustered.error());
    Readback out;
    out.declared = clustered->valid();
    if (out.declared) {
        const r::ClusteredDecals cd = *clustered;
        const VkBuffer gd = grid->handle();
        const VkBuffer id = indices->handle();
        const VkBuffer bd = bounds->handle();
        (void)graph.add_pass("readback", rhi::PassType::transfer)
            .reads(cd.grid_handle, rhi::ResourceUsage::transfer_src)
            .reads(cd.indices_handle, rhi::ResourceUsage::transfer_src)
            .reads(cd.bounds_handle, rhi::ResourceUsage::transfer_src)
            .execute([=](rhi::PassContext& ctx) {
                const VkBufferCopy gc{0, 0, k_grid_bytes};
                vkCmdCopyBuffer(ctx.cmd(), ctx.resolve(cd.grid_handle).buffer, gd, 1, &gc);
                const VkBufferCopy ic{0, 0, k_index_bytes};
                vkCmdCopyBuffer(ctx.cmd(), ctx.resolve(cd.indices_handle).buffer, id, 1, &ic);
                const VkBufferCopy bc{0, 0, k_bounds_bytes};
                vkCmdCopyBuffer(ctx.cmd(), ctx.resolve(cd.bounds_handle).buffer, bd, 1, &bc);
            });
    }
    if (auto c = graph.compile(); !c) return std::unexpected(c.error());
    auto done = quat::test::submit_and_wait(g.device, [&](VkCommandBuffer cmd) {
        graph.execute(cmd);
        quat::test::transfer_to_host_barrier(cmd);
    });
    if (!done) return std::unexpected(done.error());
    out.grid.resize(r::cluster_count * 2);
    std::memcpy(out.grid.data(), grid->mapped(), k_grid_bytes);
    out.indices.resize(r::max_cluster_decal_indices);
    std::memcpy(out.indices.data(), indices->mapped(), k_index_bytes);
    out.bounds.resize(r::decal_max_count);
    std::memcpy(out.bounds.data(), bounds->mapped(), k_bounds_bytes);
    return out;
}

// Random boxes around the view: rotated, non-uniformly scaled and sheared;
// some lie outside the frustum (the cull drops them).
[[nodiscard]] std::vector<r::DecalGpu> scattered(std::size_t n, float size, std::uint32_t seed) {
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> u(-1.0F, 1.0F);
    std::vector<r::DecalGpu> out;
    while (out.size() < n) {
        glm::mat4 m = glm::translate(glm::mat4(1.0F), {u(rng) * 14.0F, u(rng) * 3.0F,
                                                       u(rng) * 14.0F - 4.0F});
        m = glm::rotate(m, u(rng) * 3.14159F, glm::normalize(glm::vec3(u(rng), u(rng), u(rng)) +
                                                             glm::vec3(0.0F, 0.0F, 1e-3F)));
        glm::mat4 shear(1.0F);
        shear[1][0] = u(rng) * 0.5F;
        m = m * shear;
        m = glm::scale(m, glm::vec3(0.2F + size * (u(rng) + 1.0F), 0.1F + size * (u(rng) + 1.0F),
                                    0.2F + size * (u(rng) + 1.0F)));
        if (auto d = r::make_decal_gpu(m, {})) out.push_back(*d);
    }
    return out;
}

} // namespace

TEST(GpuDecalClusters, ListsMatchTheCpuReference) {
    QUAT_REQUIRE_GPU(g);
    auto rnd = Renderer::create(*g);
    ASSERT_OK(rnd);
    auto lights = r::LightCullPass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(lights);
    const std::vector<r::DecalGpu> decals = scattered(200, 1.5F, 11);
    auto got = run(*g, *rnd, *lights, decals);
    ASSERT_OK(got);
    ASSERT_TRUE(got->declared);

    auto params = r::make_cluster_params(k_view, projection(), 0);
    ASSERT_OK(params);
    // The reference uses the GPU's own visibility (its cull): only the
    // binning is under test here.
    const std::span<const r::DecalBoundsGpu> bounds(got->bounds.data(), decals.size());
    std::size_t visible = 0;
    for (const auto& b : bounds) visible += r::decal_bounds_empty(b) ? 0U : 1U;
    ASSERT_GT(visible, 20U);
    ASSERT_LT(visible, decals.size()) << "the fixture should have culled decals too";
    const auto expected = r::assign_decals_to_clusters(*params, decals, bounds);

    std::size_t total = 0;
    int borderline = 0;
    for (std::uint32_t c = 0; c < r::cluster_count; ++c) {
        const std::vector<std::uint32_t> gpu = got->list(c);
        ASSERT_TRUE(std::is_sorted(gpu.begin(), gpu.end())) << "cluster " << c;
        total += gpu.size();
        if (gpu == expected[c]) continue;
        // Only a decal touching the cluster's box within rounding may differ.
        std::vector<std::uint32_t> diff;
        std::set_symmetric_difference(gpu.begin(), gpu.end(), expected[c].begin(),
                                      expected[c].end(), std::back_inserter(diff));
        const glm::uvec3 cell(c % r::cluster_grid_x, (c / r::cluster_grid_x) % r::cluster_grid_y,
                              c / (r::cluster_grid_x * r::cluster_grid_y));
        const r::ClusterAabb aabb = r::cluster_aabb(*params, cell);
        for (const std::uint32_t i : diff) {
            ++borderline;
            const float gap =
                r::decal_box_separation(r::decal_view_box(decals[i], k_view), aabb);
            EXPECT_LT(std::abs(gap), 1e-3F) << "cluster " << c << " decal " << i;
        }
    }
    EXPECT_LT(borderline, 10);
    EXPECT_GT(total, visible) << "visible decals should span several clusters";
}

// decal_cull.slang's bounds are the CPU reference's (decal_screen_bounds):
// boxes in view, across the near plane, around the camera, behind it and off
// to the side. (Read back through the cluster cull's graph.)
TEST(GpuDecalClusters, DecalCullBoundsMatchTheCpuReference) {
    QUAT_REQUIRE_GPU(g);
    auto rnd = Renderer::create(*g);
    ASSERT_OK(rnd);
    auto lights = r::LightCullPass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(lights);
    const glm::vec3 camera = glm::vec3(glm::inverse(k_view)[3]);
    const glm::vec3 forward = glm::normalize(-camera);
    const auto box_at = [](glm::vec3 centre, float size) {
        return *r::make_decal_gpu(glm::scale(glm::translate(glm::mat4(1.0F), centre), glm::vec3(size)), {});
    };
    const std::vector<r::DecalGpu> decals{
        box_at({0.0F, 0.0F, 0.0F}, 3.0F),               // in view
        box_at({2.0F, 1.0F, -3.0F}, 1.5F),              // in view, off axis
        box_at(camera + forward * 0.1F, 2.0F),          // across the near plane
        box_at(camera, 4.0F),                           // around the camera
        box_at(camera - forward * 5.0F, 1.0F),          // behind it
        box_at({100.0F, 0.0F, 0.0F}, 2.0F),             // far to the side
    };
    auto got = run(*g, *rnd, *lights, decals);
    ASSERT_OK(got);
    ASSERT_TRUE(got->declared);
    const glm::mat4 vp = projection() * k_view;
    int visible = 0;
    for (std::size_t i = 0; i < decals.size(); ++i) {
        const r::DecalBoundsGpu want = r::decal_screen_bounds(decals[i], vp, glm::vec2(64.0F), camera);
        const r::DecalBoundsGpu have = got->bounds[i];
        ASSERT_EQ(r::decal_bounds_empty(have), r::decal_bounds_empty(want)) << "decal " << i;
        if (r::decal_bounds_empty(want)) continue;
        ++visible;
        for (int k = 0; k < 4; ++k) {
            EXPECT_NEAR(have.rect[k], want.rect[k], 1.0F) << "decal " << i << " rect " << k;
        }
        EXPECT_NEAR(have.depth.x, want.depth.x, 1e-3F) << "decal " << i;
        EXPECT_NEAR(have.depth.y, want.depth.y, 1e-3F) << "decal " << i;
        EXPECT_NEAR(have.depth.z, want.depth.z, 1e-3F) << "decal " << i;
    }
    EXPECT_GE(visible, 4) << "in view x2, across the near plane, around the camera";
    EXPECT_LT(visible, static_cast<int>(decals.size())) << "some decals are culled";
}

TEST(GpuDecalClusters, NoDecalsNoClusters) {
    QUAT_REQUIRE_GPU(g);
    auto rnd = Renderer::create(*g);
    ASSERT_OK(rnd);
    auto lights = r::LightCullPass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(lights);
    const std::vector<r::DecalGpu> decals = scattered(4, 1.0F, 3);
    auto first = run(*g, *rnd, *lights, decals);
    ASSERT_OK(first);
    EXPECT_TRUE(first->declared);
    // A frame without decals declares no cluster cull, even though the pass
    // still holds the last frame's lists.
    auto none = run(*g, *rnd, *lights, {});
    ASSERT_OK(none);
    EXPECT_FALSE(none->declared);
}

// Every decal covers the whole view: each cluster asks for all of them.
[[nodiscard]] std::vector<r::DecalGpu> everywhere(std::size_t n) {
    std::vector<r::DecalGpu> decals;
    const glm::mat4 huge = glm::scale(glm::mat4(1.0F), glm::vec3(500.0F));
    for (std::size_t i = 0; i < n; ++i) decals.push_back(*r::make_decal_gpu(huge, {}));
    return decals;
}

// Past the index capacity the first clusters (in cluster order) keep their
// lists, whatever order the GPU's groups run in: the grid and the lists are
// exactly the CPU reference's.
TEST(GpuDecalClusters, OverflowTruncatesTheLastClustersLikeTheCpuReference) {
    QUAT_REQUIRE_GPU(g);
    auto rnd = Renderer::create(*g);
    ASSERT_OK(rnd);
    auto lights = r::LightCullPass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(lights);
    const std::vector<r::DecalGpu> decals = everywhere(r::decal_max_count);
    auto got = run(*g, *rnd, *lights, decals);
    ASSERT_OK(got);
    ASSERT_TRUE(got->declared);

    std::vector<std::uint32_t> all(r::decal_max_count);
    for (std::uint32_t i = 0; i < r::decal_max_count; ++i) all[i] = i;
    const std::vector<std::vector<std::uint32_t>> lists(r::cluster_count, all);
    const r::PackedClusterDecals expected = r::pack_cluster_decal_lists(lists);
    ASSERT_TRUE(expected.truncated());
    ASSERT_EQ(expected.indices.size(), std::size_t{r::max_cluster_decal_indices});
    EXPECT_EQ(got->grid, expected.grid);
    EXPECT_TRUE(std::equal(expected.indices.begin(), expected.indices.end(), got->indices.begin()));

    // The same frame again: the same clusters lose their entries.
    auto again = run(*g, *rnd, *lights, decals);
    ASSERT_OK(again);
    EXPECT_EQ(again->grid, got->grid);
    EXPECT_EQ(again->indices, got->indices);
}

// Clusters with different counts (the full-view decals plus scattered ones):
// what overflows is the tail of the cluster order, the lists stay ascending,
// and a repeat of the frame changes nothing.
TEST(GpuDecalClusters, OverflowKeepsAPrefixOfTheClusterOrder) {
    QUAT_REQUIRE_GPU(g);
    auto rnd = Renderer::create(*g);
    ASSERT_OK(rnd);
    auto lights = r::LightCullPass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(lights);
    // 32 full-view decals alone fill the capacity exactly; the scattered ones
    // push it over and make the clusters' counts differ.
    std::vector<r::DecalGpu> decals = everywhere(32);
    const std::vector<r::DecalGpu> more = scattered(900, 3.0F, 5);
    decals.insert(decals.end(), more.begin(), more.end());
    auto got = run(*g, *rnd, *lights, decals);
    ASSERT_OK(got);
    ASSERT_TRUE(got->declared);

    // offset[c + 1] - offset[c] is cluster c's untruncated count: a cluster is
    // whole when it stores all of them, and once one is cut, every later one
    // is empty.
    bool cut = false;
    std::uint32_t distinct_counts = 0;
    std::uint32_t last_count = 0;
    for (std::uint32_t c = 0; c + 1 < r::cluster_count; ++c) {
        const std::uint32_t offset = got->grid[c * 2];
        const std::uint32_t stored = got->grid[c * 2 + 1];
        const std::uint32_t requested = got->grid[(c + 1) * 2] - offset;
        ASSERT_GE(got->grid[(c + 1) * 2], offset) << "offsets only grow, cluster " << c;
        ASSERT_LE(stored, requested) << "cluster " << c;
        if (cut) {
            EXPECT_EQ(stored, 0U) << "cluster " << c << " follows a truncated one";
        } else {
            EXPECT_EQ(stored, std::min(requested, r::max_cluster_decal_indices - offset))
                << "cluster " << c;
            cut = stored < requested;
        }
        if (requested != last_count) ++distinct_counts;
        last_count = requested;
        if (stored > 0) {
            const std::vector<std::uint32_t> list = got->list(c);
            EXPECT_TRUE(std::is_sorted(list.begin(), list.end())) << "cluster " << c;
        }
    }
    EXPECT_TRUE(cut) << "the fixture should overflow the capacity";
    EXPECT_GT(distinct_counts, 8U) << "the clusters' counts should differ";

    auto again = run(*g, *rnd, *lights, decals);
    ASSERT_OK(again);
    EXPECT_EQ(again->grid, got->grid);
    EXPECT_EQ(again->indices, got->indices);
}

// The forward-decal block's set and slots come from the shader's reflection
// (#435): transparent_decals.slang's, read from its cooked JSON.
TEST(ForwardDecalLayout, TakesTheBlocksSetAndSlotsFromReflection) {
    const auto reflection_of = [](const std::string& shader) {
        std::ifstream f(std::string(QUAT_COOKED_SHADER_DIR) + "/" + shader + ".json");
        std::stringstream text;
        text << f.rdbuf();
        return rhi::parse_reflection_json(text.str());
    };
    auto decals = reflection_of("transparent_decals");
    ASSERT_OK(decals);
    auto layout = r::forward_decal_layout(*decals, VK_SHADER_STAGE_FRAGMENT_BIT, 1);
    ASSERT_OK(layout);
    EXPECT_EQ(layout->set, 1U) << "after the material set's globals";
    ASSERT_EQ(layout->bindings.size(), std::size_t{r::fdecal_slot_count});
    const char* names[] = {"g_fdecal.decals", "g_fdecal.bounds", "g_fdecal.grid",
                           "g_fdecal.indices", "g_fdecal.sampler", "g_fdecal.textures"};
    for (std::size_t i = 0; i < r::fdecal_slot_count; ++i) {
        const rhi::DescriptorBinding* b = decals->find_binding(names[i]);
        ASSERT_NE(b, nullptr) << names[i];
        EXPECT_EQ(layout->slots[i], b->binding) << names[i];
        EXPECT_EQ(layout->bindings[i].set, 1U) << names[i];
        EXPECT_EQ(layout->bindings[i].stages, VkShaderStageFlags{VK_SHADER_STAGE_FRAGMENT_BIT});
    }
    EXPECT_EQ(layout->bindings[r::fdecal_textures].count, r::decal_max_textures);
    // A pipeline layout that puts the block elsewhere, or a shader without
    // it, is refused by name.
    EXPECT_FALSE(r::forward_decal_layout(*decals, VK_SHADER_STAGE_FRAGMENT_BIT, 0).has_value());
    auto plain = reflection_of("transparent");
    ASSERT_OK(plain);
    auto none = r::forward_decal_layout(*plain, VK_SHADER_STAGE_FRAGMENT_BIT, 1);
    ASSERT_FALSE(none.has_value());
    EXPECT_NE(none.error().message.find("g_fdecal"), std::string::npos) << none.error().message;
}
