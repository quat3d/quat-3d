// GPU CDLOD terrain (R27.2): the quadtree selection terrain_lod_select.slang
// runs equals the CPU reference (engine/terrain/cdlod.hpp) on the same
// pages, the patches rasterise, and the shadow-caster view selects too.

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <optional>
#include <tuple>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "../terrain/cdlod_world.hpp"
#include "engine/renderer/mesh_pass.hpp"
#include "engine/renderer/terrain_cdlod.hpp"
#include "engine/renderer/terrain_pass.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/render_graph.hpp"
#include "engine/terrain/cdlod.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"

namespace {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
namespace t = engine::terrain;
using namespace cdlod_test;

struct GpuPatch {
    glm::ivec2    corner;
    std::uint32_t level;
    std::uint32_t bucket;
};

// The analytic world as TerrainPass input: 3x3 tiles + three far levels.
[[nodiscard]] t::Heightmap heightmap_of(const OwnedPage& p) {
    t::Heightmap m;
    m.resolution = p.page.resolution;
    m.tile_size_m = p.page.extent() * k_quad_m;
    m.heights = p.heights;
    const auto [lo, hi] = std::ranges::minmax(p.heights);
    m.min_height = lo;
    m.max_height = hi;
    return m;
}

struct Readback {
    std::vector<GpuPatch> patches; // camera view, sorted (level, z, x)
    std::uint32_t         overflow = 0;
    std::uint32_t         shadow_total = 0;
    std::uint8_t          centre_alpha = 0;
};

[[nodiscard]] std::optional<Readback> run_frame(quat::test::GpuContext& g, r::MeshPass& mesh,
                                                r::TerrainPass& terrain, const glm::vec3& eye,
                                                const glm::mat4& vp, const glm::mat4& shadow_vp) {
    constexpr VkExtent2D extent{96, 64};
    rhi::TransientImagePool pool(g.device, g.allocator);
    rhi::RenderGraph graph(pool);
    auto targets = mesh.add_to_graph(graph, extent, vp, r::InstancedDrawList{});
    if (!targets) return std::nullopt;
    terrain.add_to_graph(graph, *targets, extent, vp, eye, glm::vec3(0.0F), 1.0e6F,
                         glm::radians(60.0F), &shadow_vp);
    if (!graph.compile()) return std::nullopt;

    const r::TerrainCdlod& cdlod = terrain.cdlod();
    const VkDeviceSize patch_bytes = cdlod.patches_buffer().size();
    const VkDeviceSize offset_bytes = cdlod.offsets_buffer().size();
    auto host = g.allocator.create_buffer(
        patch_bytes + offset_bytes + 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, VMA_MEMORY_USAGE_AUTO,
        VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT);
    if (!host) return std::nullopt;
    const VkImage albedo = graph.binding(targets->albedo).image;
    auto done = quat::test::submit_and_wait(g.device, [&](VkCommandBuffer cmd) {
        graph.execute(cmd);
        VkMemoryBarrier2 mb{};
        mb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
        mb.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        mb.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
        mb.dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
        mb.dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
        VkImageMemoryBarrier2 b{};
        b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
        b.srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
        b.srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
        b.dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
        b.dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
        b.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = albedo;
        b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        VkDependencyInfo dep{};
        dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        dep.memoryBarrierCount = 1;
        dep.pMemoryBarriers = &mb;
        dep.imageMemoryBarrierCount = 1;
        dep.pImageMemoryBarriers = &b;
        vkCmdPipelineBarrier2(cmd, &dep);
        const VkBufferCopy pc{0, 0, patch_bytes};
        vkCmdCopyBuffer(cmd, cdlod.patches_buffer().handle(), host->handle(), 1, &pc);
        const VkBufferCopy oc{0, patch_bytes, offset_bytes};
        vkCmdCopyBuffer(cmd, cdlod.offsets_buffer().handle(), host->handle(), 1, &oc);
        VkBufferImageCopy region{};
        region.bufferOffset = patch_bytes + offset_bytes;
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.imageOffset = {static_cast<std::int32_t>(extent.width / 2),
                              static_cast<std::int32_t>(extent.height * 3 / 4), 0};
        region.imageExtent = {1, 1, 1};
        vkCmdCopyImageToBuffer(cmd, albedo, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, host->handle(),
                               1, &region);
        quat::test::transfer_to_host_barrier(cmd);
    });
    if (!done || !host->invalidate_mapped()) return std::nullopt;

    const auto* bytes = static_cast<const std::uint8_t*>(host->mapped());
    // ViewOffsetsGpu: offsets[129], total, overflow, pad — per view.
    constexpr std::size_t buckets = r::cdlod_page_slots + 1;
    constexpr std::size_t view_offsets_bytes = (buckets + 3) * sizeof(std::uint32_t);
    std::uint32_t meta[buckets + 3];
    std::memcpy(meta, bytes + patch_bytes, sizeof(meta));
    std::uint32_t shadow_meta[buckets + 3];
    std::memcpy(shadow_meta, bytes + patch_bytes + view_offsets_bytes, sizeof(shadow_meta));
    Readback out;
    const std::uint32_t total = meta[buckets];
    out.overflow = meta[buckets + 1];
    out.shadow_total = shadow_meta[buckets];
    out.patches.resize(total);
    std::memcpy(out.patches.data(), bytes, total * sizeof(GpuPatch));
    std::ranges::sort(out.patches, {}, [](const GpuPatch& p) {
        return std::tuple(p.level, p.corner.y, p.corner.x);
    });
    out.centre_alpha = bytes[patch_bytes + offset_bytes + 3];
    return out;
}

TEST(GpuTerrainCdlod, SelectionMatchesTheCpuReference) {
    QUAT_REQUIRE_GPU(g);
    auto mesh = r::MeshPass::create(g->device, g->allocator, g->cache, g->transfer, g->shader_dir);
    ASSERT_OK(mesh);
    auto terrain =
        r::TerrainPass::create(g->device, g->allocator, g->cache, g->transfer, g->shader_dir);
    if (!terrain && !g->device.non_uniform_image_indexing()) {
        GTEST_SKIP() << "no shaderSampledImageArrayNonUniformIndexing";
    }
    ASSERT_OK(terrain);

    // The CPU world (fully present tiles) and the same pages on the GPU.
    const World world(glm::ivec2(32, 32), glm::ivec2(0, 0), 1, 1.0F);
    for (const auto& [coord, page] : world.tiles) {
        ASSERT_OK(terrain->set_tile(coord, heightmap_of(*page), g->transfer));
    }
    for (std::uint32_t i = 0; i < world.far.size(); ++i) {
        t::FarFieldStreamer::Level level;
        level.placement.origin = world.far[i]->page.origin;
        level.placement.step = static_cast<std::int32_t>(world.far[i]->page.step);
        level.placement.resolution = world.far[i]->page.resolution;
        level.map = heightmap_of(*world.far[i]);
        ASSERT_OK(terrain->set_far_level(i, level, g->transfer));
    }
    t::CdlodConfig cfg = config();
    terrain->set_lod(cfg);
    // Tiles fade in against the far field; run the fade out first.
    for (std::uint32_t i = 0; i <= r::terrain_fade_frames; ++i) terrain->tick();

    // The camera: lattice (40, 25), 160 m up; anchor at the origin (lattice
    // 0 is tile (0,0)'s minimum corner, half a tile off the anchor).
    const glm::vec2 eye_lattice(40.0F, 25.0F);
    const glm::vec3 eye((eye_lattice.x - 0.5F * k_q) * k_quad_m, 160.0F,
                        (eye_lattice.y - 0.5F * k_q) * k_quad_m);
    const glm::mat4 view = glm::lookAt(eye, eye + glm::vec3(1.0F, -0.35F, 0.4F),
                                       glm::vec3(0.0F, 1.0F, 0.0F));
    glm::mat4 proj = glm::perspective(glm::radians(60.0F), 1.5F, 0.5F, 4000.0F);
    proj[1][1] *= -1.0F;
    const glm::mat4 vp = proj * view;
    const glm::mat4 shadow_vp = glm::ortho(-600.0F, 600.0F, -600.0F, 600.0F, -2000.0F, 2000.0F) *
                                glm::lookAt(eye, eye + glm::vec3(0.3F, -1.0F, 0.2F),
                                            glm::vec3(0.0F, 0.0F, 1.0F));

    // Page bounds build a few per frame: after three frames all twelve are in.
    std::optional<Readback> rb;
    for (int frame = 0; frame < 4; ++frame) {
        terrain->tick();
        rb = run_frame(*g, *mesh, *terrain, eye, vp, shadow_vp);
        ASSERT_TRUE(rb.has_value());
    }
    EXPECT_EQ(rb->overflow, 0U);
    EXPECT_GT(rb->shadow_total, 0U) << "the shadow-caster view selected nothing";
    EXPECT_EQ(rb->centre_alpha, 255) << "the terrain did not rasterise below the horizon";

    // CPU reference with the same frame lattice and planes.
    t::CdlodLevels levels = t::cdlod_levels(cfg);
    t::CdlodView cv;
    cv.eye_lattice = eye_lattice;
    cv.eye_height = eye.y;
    cv.planet_radius_m = t::cdlod_planet_radius_m; // the far field is drawn: curved
    cv.planes = t::cdlod_frustum_planes(r::TerrainCdlod::relative(vp, eye));
    std::vector<glm::ivec2> tiles;
    for (const auto& [c, p] : world.tiles) tiles.push_back(c);
    const auto roots = t::cdlod_roots(levels, cv, tiles);
    const auto cpu = t::cdlod_select(levels, cv, roots, world.composite);

    t::CdlodView shadow_view = cv;
    shadow_view.planes = t::cdlod_frustum_planes(r::TerrainCdlod::relative(shadow_vp, eye));
    EXPECT_EQ(rb->shadow_total,
              t::cdlod_select(levels, shadow_view, roots, world.composite).size());
    ASSERT_FALSE(cpu.empty());
    std::size_t matched = 0;
    std::size_t near_mismatch = 0;
    for (const t::CdlodPatch& c : cpu) {
        const auto it = std::ranges::find_if(rb->patches, [&](const GpuPatch& p) {
            return p.corner == c.corner && p.level == c.level;
        });
        if (it == rb->patches.end()) continue;
        ++matched;
        const bool gpu_near = it->bucket != r::cdlod_far_bucket;
        if (gpu_near != c.near) ++near_mismatch;
    }
    std::printf("[terrain cdlod] CPU %zu patches, GPU %zu, matched %zu\n", cpu.size(),
                rb->patches.size(), matched);
    // The GPU works relative to the frame's tile-aligned origin, the CPU in
    // absolute lattice units: a box test exactly on a range boundary may
    // round the other way, nothing more.
    EXPECT_EQ(rb->patches.size(), cpu.size());
    EXPECT_GE(static_cast<double>(matched), 0.99 * static_cast<double>(cpu.size()));
    EXPECT_EQ(near_mismatch, 0U);
}

} // namespace
