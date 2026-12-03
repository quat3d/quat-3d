// GPU CDLOD terrain (R27.2): the quadtree selection terrain_lod_select.slang
// runs equals the CPU reference (engine/terrain/cdlod.hpp) on the same
// pages, the patches rasterise, and the shadow-caster view selects too. The
// shared vertex function (lib/terrain_cdlod.slang cdlod_vertex: morph,
// composite height, curvature), run by terrain_cdlod_probe.slang over the
// selected patches, equals the CPU cdlod_vertex and is crack-free on the GPU.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <map>
#include <cstdint>
#include <cstring>
#include <optional>
#include <tuple>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "../terrain/cdlod_edges.hpp"
#include "../terrain/cdlod_world.hpp"
#include "engine/renderer/mesh_pass.hpp"
#include "engine/renderer/terrain_cdlod.hpp"
#include "engine/renderer/terrain_pass.hpp"
#include "engine/rhi/compute_pipeline.hpp"
#include "engine/rhi/descriptor_buffer.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/pipeline_cache.hpp"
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

constexpr float k_frame_s = 1.0F / 60.0F;

struct GpuPatch {
    glm::ivec2    corner;
    std::uint32_t level;
    std::uint32_t bucket;
};

// The analytic world as TerrainPass input: 3x3 tiles + three far levels.
// `quad_m`: metres per lattice unit (the lattice data does not depend on it).
[[nodiscard]] t::Heightmap heightmap_of(const OwnedPage& p, float quad_m = k_quad_m) {
    t::Heightmap m;
    m.resolution = p.page.resolution;
    m.tile_size_m = p.page.extent() * quad_m;
    m.heights = p.heights;
    const auto [lo, hi] = std::ranges::minmax(p.heights);
    m.min_height = lo;
    m.max_height = hi;
    return m;
}

struct Readback {
    std::vector<GpuPatch> raw;     // camera view, in buffer order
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
    // A frame with nothing usable yet (page bounds still building) records no
    // selection: the buffers hold stale bytes.
    if (total > patch_bytes / sizeof(GpuPatch)) return std::nullopt;
    out.shadow_total = shadow_meta[buckets];
    out.patches.resize(total);
    std::memcpy(out.patches.data(), bytes, total * sizeof(GpuPatch));
    out.raw = out.patches;
    std::ranges::sort(out.patches, {}, [](const GpuPatch& p) {
        return std::tuple(p.level, p.corner.y, p.corner.x);
    });
    out.centre_alpha = bytes[patch_bytes + offset_bytes + 3];
    return out;
}

// Uploads `world`'s tiles and far levels to `terrain` and runs the tile
// fade-in out.
void upload_world(quat::test::GpuContext& g, r::TerrainPass& terrain, const World& world,
                  const t::CdlodConfig& cfg) {
    const float quad_m = cfg.tile_size_m / static_cast<float>(k_q);
    for (const auto& [coord, page] : world.tiles) {
        ASSERT_OK(terrain.set_tile(coord, heightmap_of(*page, quad_m), g.transfer));
    }
    for (std::uint32_t i = 0; i < world.far.size(); ++i) {
        t::FarFieldStreamer::Level level;
        level.placement.origin = world.far[i]->page.origin;
        level.placement.step = static_cast<std::int32_t>(world.far[i]->page.step);
        level.placement.resolution = world.far[i]->page.resolution;
        level.map = heightmap_of(*world.far[i], quad_m);
        ASSERT_OK(terrain.set_far_level(i, level, g.transfer));
    }
    terrain.set_lod(cfg);
    terrain.tick(r::terrain_fade_seconds); // the whole fade in one step
}

// World position of a lattice point (anchor at the origin: lattice 0 is tile
// (0,0)'s minimum corner, half a tile off the anchor).
[[nodiscard]] glm::vec3 world_of(glm::vec2 lattice, float height, float quad_m = k_quad_m) {
    return {(lattice.x - 0.5F * k_q) * quad_m, height, (lattice.y - 0.5F * k_q) * quad_m};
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
    const t::CdlodConfig cfg = config();
    upload_world(*g, *terrain, world, cfg);
    if (HasFatalFailure()) return;

    // The camera: lattice (40, 25), 160 m up.
    const glm::vec2 eye_lattice(40.0F, 25.0F);
    const glm::vec3 eye = world_of(eye_lattice, 160.0F);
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
        terrain->tick(k_frame_s);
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

// Replacing pages (edited tiles, recentred far levels) never drops terrain:
// with twelve pages to rebuild at four per frame, the old pages keep drawing
// until their replacements' bounds are built, then are released.
TEST(GpuTerrainCdlod, ReplacedPagesKeepDrawingUntilTheirBoundsBuild) {
    QUAT_REQUIRE_GPU(g);
    auto mesh = r::MeshPass::create(g->device, g->allocator, g->cache, g->transfer, g->shader_dir);
    ASSERT_OK(mesh);
    auto terrain =
        r::TerrainPass::create(g->device, g->allocator, g->cache, g->transfer, g->shader_dir);
    if (!terrain && !g->device.non_uniform_image_indexing()) {
        GTEST_SKIP() << "no shaderSampledImageArrayNonUniformIndexing";
    }
    ASSERT_OK(terrain);
    const World world(glm::ivec2(32, 32), glm::ivec2(0, 0), 1, 1.0F);
    upload_world(*g, *terrain, world, config());
    if (HasFatalFailure()) return;

    const glm::vec3 eye = world_of(glm::vec2(40.0F, 25.0F), 160.0F);
    glm::mat4 proj = glm::perspective(glm::radians(60.0F), 1.5F, 0.5F, 4000.0F);
    proj[1][1] *= -1.0F;
    const glm::mat4 vp = proj * glm::lookAt(eye, eye + glm::vec3(1.0F, -0.35F, 0.4F),
                                            glm::vec3(0.0F, 1.0F, 0.0F));
    const auto near_patches = [](const Readback& rb) {
        return std::ranges::count_if(rb.patches,
                                     [](const GpuPatch& p) { return p.bucket != r::cdlod_far_bucket; });
    };
    std::optional<Readback> rb;
    for (int frame = 0; frame < 4; ++frame) {
        terrain->tick(k_frame_s);
        rb = run_frame(*g, *mesh, *terrain, eye, vp, vp);
        ASSERT_TRUE(rb.has_value());
    }
    const std::size_t total = rb->patches.size();
    const auto near = near_patches(*rb);
    const std::uint32_t free_pages = terrain->cdlod().free_pages();
    ASSERT_GT(near, 0);

    // Replace every page at once.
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
    for (int frame = 0; frame < 8; ++frame) {
        terrain->tick(k_frame_s);
        rb = run_frame(*g, *mesh, *terrain, eye, vp, vp);
        ASSERT_TRUE(rb.has_value());
        EXPECT_EQ(rb->patches.size(), total) << "frame " << frame;
        EXPECT_EQ(near_patches(*rb), near) << "a replaced tile dropped out, frame " << frame;
    }
    // Three frames of builds, then the old pages' in-flight quarantine.
    EXPECT_EQ(terrain->cdlod().free_pages(), free_pages) << "old pages were not released";
}

// Mirrors PushConstants in terrain_cdlod_probe.slang.
struct ProbePush {
    std::uint32_t view = 0;
    std::uint32_t patches = 0;
    std::uint32_t pad0 = 0;
    std::uint32_t pad1 = 0;
};
constexpr std::uint32_t k_patch_vertices = (t::cdlod_patch_quads + 1) * (t::cdlod_patch_quads + 1);

// Runs terrain_cdlod_probe.slang over the first `patches` camera patches of
// the frame `terrain` last prepared: (lattice relative to the frame origin,
// height, morph) per grid vertex, patch-major.
[[nodiscard]] std::optional<std::vector<glm::vec4>> probe_vertices(quat::test::GpuContext& g,
                                                                   const r::TerrainPass& terrain,
                                                                   std::uint32_t patches) {
    auto shader = g.cache.load(g.shader_dir + "/terrain_cdlod_probe.spv");
    if (!shader) return std::nullopt;
    const rhi::DescriptorBufferFunctions fns = rhi::DescriptorBufferFunctions::load(g.device.handle());
    // The probe's own output and the CDLOD block, both placed by reflection.
    const std::array<rhi::BindingRequest, 1> requests{
        {{"g_probe_out", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER}}};
    auto bindings =
        rhi::reflected_bindings((*shader)->reflection, requests, VK_SHADER_STAGE_COMPUTE_BIT);
    if (!bindings) return std::nullopt;
    auto layout = rhi::DescriptorSetLayout::create(g.device, fns, *bindings);
    if (!layout) return std::nullopt;
    const r::TerrainCdlod& cdlod = terrain.cdlod();
    std::uint32_t draw_set = 0;
    auto set_layouts = cdlod.pipeline_set_layouts(**shader, *layout, draw_set);
    if (!set_layouts) return std::nullopt;
    const VkPushConstantRange range{VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(ProbePush)};
    rhi::ComputePipeline::CreateInfo info{};
    info.shader = *shader;
    info.set_layouts = *set_layouts;
    info.push_constants = {&range, 1};
    auto pipeline = g.cache.create_compute_pipeline(info);
    if (!pipeline) return std::nullopt;

    const std::uint32_t count = patches * k_patch_vertices;
    const VkDeviceSize bytes = VkDeviceSize{count} * sizeof(glm::vec4);
    auto out = g.allocator.create_buffer(
        bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
        VMA_MEMORY_USAGE_AUTO,
        VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT);
    auto set = rhi::DescriptorBuffer::create(g.device, g.allocator, fns, *layout);
    if (!out || !set) return std::nullopt;
    set->write_storage_buffer((*bindings)[0].binding,
                              rhi::buffer_device_address(g.device.handle(), *out), bytes);

    auto done = quat::test::submit_and_wait(g.device, [&](VkCommandBuffer cmd) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline->handle());
        cdlod.bind(cmd, pipeline->layout(), draw_set, &*set, VK_PIPELINE_BIND_POINT_COMPUTE);
        const ProbePush push{r::cdlod_view_camera, patches, 0, 0};
        vkCmdPushConstants(cmd, pipeline->layout(), VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(push),
                           &push);
        vkCmdDispatch(cmd, (count + 63) / 64, 1, 1);
        VkMemoryBarrier2 b{};
        b.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
        b.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        b.srcAccessMask = VK_ACCESS_2_SHADER_WRITE_BIT;
        b.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
        b.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
        VkDependencyInfo dep{};
        dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        dep.memoryBarrierCount = 1;
        dep.pMemoryBarriers = &b;
        vkCmdPipelineBarrier2(cmd, &dep);
    });
    if (!done || !out->invalidate_mapped()) return std::nullopt;
    std::vector<glm::vec4> result(count);
    std::memcpy(result.data(), out->mapped(), bytes);
    return result;
}

// The vertex every drawing stage runs (terrain.slang, terrain_shadow.slang
// call the same cdlod_vertex), evaluated on the GPU over the selected patches
// with the far field and curvature on, the camera over the far field more
// than 4 km from the near window (full curvature drop on the near tiles):
// equal to the CPU reference, and shared edges coincide.
TEST(GpuTerrainCdlod, VertexFunctionMatchesTheCpuReference) {
    QUAT_REQUIRE_GPU(g);
    auto mesh = r::MeshPass::create(g->device, g->allocator, g->cache, g->transfer, g->shader_dir);
    ASSERT_OK(mesh);
    auto terrain =
        r::TerrainPass::create(g->device, g->allocator, g->cache, g->transfer, g->shader_dir);
    if (!terrain && !g->device.non_uniform_image_indexing()) {
        GTEST_SKIP() << "no shaderSampledImageArrayNonUniformIndexing";
    }
    ASSERT_OK(terrain);

    // The analytic world at 16 m per lattice unit (1 km tiles), so the page
    // grid (32 tiles) still holds the near window with the eye 4.7 km from it.
    constexpr float quad_m = 16.0F;
    const World world(glm::ivec2(32, 32), glm::ivec2(0, 0), 1, 1.0F);
    t::CdlodConfig cfg = config();
    cfg.tile_size_m = static_cast<float>(k_q) * quad_m;
    cfg.view_distance_m = 8'000.0F;
    upload_world(*g, *terrain, world, cfg);
    if (HasFatalFailure()) return;

    // Eye 292 lattice units (4.7 km) east of the window, looking back at it.
    const glm::vec2 eye_lattice(420.0F, 40.0F);
    const glm::vec3 eye = world_of(eye_lattice, 400.0F, quad_m);
    const glm::mat4 view = glm::lookAt(eye, eye + glm::vec3(-1.0F, -0.06F, 0.1F),
                                       glm::vec3(0.0F, 1.0F, 0.0F));
    glm::mat4 proj = glm::perspective(glm::radians(60.0F), 1.5F, 1.0F, 10'000.0F);
    proj[1][1] *= -1.0F;
    const glm::mat4 vp = proj * view;
    // Page bounds build a few per frame; the early frames may select nothing.
    std::optional<Readback> rb;
    for (int frame = 0; frame < 5; ++frame) {
        terrain->tick(k_frame_s);
        rb = run_frame(*g, *mesh, *terrain, eye, vp, vp);
    }
    ASSERT_TRUE(rb.has_value());
    ASSERT_EQ(rb->overflow, 0U);
    ASSERT_FALSE(rb->raw.empty());
    const auto patches = static_cast<std::uint32_t>(rb->raw.size());
    const auto gpu = probe_vertices(*g, *terrain, patches);
    ASSERT_TRUE(gpu.has_value()) << "probe failed";

    const t::CdlodLevels levels = t::cdlod_levels(cfg);
    t::CdlodView cv;
    cv.eye_lattice = eye_lattice;
    cv.eye_height = eye.y;
    cv.planet_radius_m = t::cdlod_planet_radius_m;
    const glm::vec2 origin(terrain->cdlod().frame_origin());

    float lattice_err = 0.0F;
    float height_err = 0.0F;
    float near_reach_m = 0.0F; // farthest near-tile vertex from the eye
    float max_drop_m = 0.0F;
    std::map<std::tuple<std::int32_t, std::int32_t, std::uint32_t>, std::uint32_t> index;
    std::vector<t::CdlodPatch> selected;
    for (std::uint32_t p = 0; p < patches; ++p) {
        const GpuPatch& gp = rb->raw[p];
        const t::CdlodPatch patch{gp.corner, gp.level, gp.bucket != r::cdlod_far_bucket};
        selected.push_back(patch);
        index[{gp.corner.x, gp.corner.y, gp.level}] = p;
        for (std::uint32_t v = 0; v < k_patch_vertices; ++v) {
            const std::uint32_t gx = v % (t::cdlod_patch_quads + 1);
            const std::uint32_t gz = v / (t::cdlod_patch_quads + 1);
            const glm::vec4 o = (*gpu)[p * k_patch_vertices + v];
            const t::CdlodVertex c = t::cdlod_vertex(levels, cv, world.composite, patch, gx, gz);
            lattice_err = std::max(lattice_err, glm::length(glm::vec2(o) + origin - c.lattice));
            height_err = std::max(height_err, std::abs(o.z - c.height));
            const float d = glm::length(c.lattice - eye_lattice) * quad_m;
            if (patch.near) near_reach_m = std::max(near_reach_m, d);
            max_drop_m = std::max(max_drop_m, t::cdlod_curvature_drop(d, cv.planet_radius_m));
        }
    }
    std::printf("[terrain cdlod] probe %u patches: lattice err %.2e, height err %.2e m, "
                "near reach %.0f m, max drop %.2f m\n",
                patches, static_cast<double>(lattice_err), static_cast<double>(height_err),
                static_cast<double>(near_reach_m), static_cast<double>(max_drop_m));
    EXPECT_GT(near_reach_m, 4'000.0F) << "no near tile in the full-curvature zone";
    EXPECT_GT(max_drop_m, 1.0F);
    // The GPU works relative to the frame origin, the CPU in absolute lattice
    // units: the morph factor differs by float rounding (~1e-6), which moves
    // a morphed vertex by that fraction of its spacing, nothing more.
    EXPECT_LT(lattice_err, 1e-3F);
    EXPECT_LT(height_err, 1e-3F);

    // Crack-free on the GPU itself: shared edges coincide.
    const int shared = expect_edges_agree(
        selected, [&](const t::CdlodPatch& p, std::uint32_t gx, std::uint32_t gz) {
            const std::uint32_t i = index.at({p.corner.x, p.corner.y, p.level});
            const glm::vec4 o = (*gpu)[i * k_patch_vertices + gz * (t::cdlod_patch_quads + 1) + gx];
            return t::CdlodVertex{glm::vec2(o) + origin, o.z, o.w};
        });
    std::printf("[terrain cdlod] probe: %d shared edges agree\n", shared);
}
} // namespace
