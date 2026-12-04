// The GBuffer pass's depth attachment (issue #554): cleared to 1.0, and a
// draw writes its own depth over the part of the screen it covers. Tells apart
// a depth cleared to the wrong value, a pass that did not run, and a read-back
// that happened before the render, from the depth read back alone.

#include <array>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/asset/mesh_asset.hpp"
#include "engine/renderer/mesh_pass.hpp"
#include "engine/rhi/render_graph.hpp"
#include "render/occlusion_fixtures.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/readback_report.hpp"

namespace {

namespace r = engine::renderer;
namespace asset = engine::asset;

constexpr VkExtent2D k_extent{64, 64};

struct DepthAndAlbedo {
    std::vector<float>         depth;  // one float per texel
    std::vector<std::uint32_t> albedo; // RGBA8 per texel, packed little-endian
};

// The GBuffer depth and albedo of `items` under an identity camera. The albedo
// tells whether the draw passed the depth test inside the pass, apart from
// what the depth read-back says.
std::expected<DepthAndAlbedo, engine::core::Error>
render_depth(quat::test::GpuContext& g, std::span<const r::DrawItem> items) {
    auto pass = r::MeshPass::create(g.device, g.allocator, g.cache, g.transfer, g.shader_dir);
    if (!pass) return std::unexpected(pass.error());
    engine::rhi::TransientImagePool pool(g.device, g.allocator);
    engine::rhi::RenderGraph graph(pool);
    auto targets = pass->add_to_graph(graph, k_extent, glm::mat4(1.0F), items);
    if (!targets) return std::unexpected(targets.error());

    const VkDeviceSize bytes = static_cast<VkDeviceSize>(k_extent.width) * k_extent.height * 4;
    auto readback = quat::test::host_readback_buffer(g.allocator, 2 * bytes);
    if (!readback) return std::unexpected(readback.error());
    const VkBuffer dst = readback->handle();
    const engine::rhi::ResourceHandle depth = targets->depth;
    const engine::rhi::ResourceHandle albedo = targets->albedo;
    (void)graph.add_pass("test_depth_readback", engine::rhi::PassType::transfer)
        .reads(depth, engine::rhi::ResourceUsage::transfer_src)
        .reads(albedo, engine::rhi::ResourceUsage::transfer_src)
        .execute([=](engine::rhi::PassContext& ctx) {
            VkBufferImageCopy region{};
            region.imageSubresource = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 0, 1};
            region.imageExtent = {k_extent.width, k_extent.height, 1};
            vkCmdCopyImageToBuffer(ctx.cmd(), ctx.resolve(depth).image,
                                   VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst, 1, &region);
            VkBufferImageCopy colour{};
            colour.bufferOffset = bytes;
            colour.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            colour.imageExtent = {k_extent.width, k_extent.height, 1};
            vkCmdCopyImageToBuffer(ctx.cmd(), ctx.resolve(albedo).image,
                                   VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst, 1, &colour);
        });
    if (auto c = graph.compile(); !c) return std::unexpected(c.error());
    auto done = quat::test::submit_and_wait(g.device, [&](VkCommandBuffer cmd) {
        graph.execute(cmd);
        quat::test::transfer_to_host_barrier(cmd);
    });
    if (!done) return std::unexpected(done.error());
    if (auto inv = readback->invalidate_mapped(); !inv) return std::unexpected(inv.error());
    DepthAndAlbedo out;
    const std::size_t texels = static_cast<std::size_t>(k_extent.width) * k_extent.height;
    out.depth.resize(texels);
    out.albedo.resize(texels);
    const auto* mapped = static_cast<const std::uint8_t*>(readback->mapped());
    std::memcpy(out.depth.data(), mapped, bytes);
    std::memcpy(out.albedo.data(), mapped + bytes, bytes);
    return out;
}

} // namespace

TEST(GpuMeshPassDepth, DepthClearsToOne) {
    QUAT_REQUIRE_GPU(g);
    auto out = render_depth(*g, {});
    ASSERT_OK(out);
    for (const float d : out->depth) {
        ASSERT_EQ(d, 1.0F) << quat::test::describe_depth(out->depth, k_extent);
    }
}

namespace {

// One draw at depth `z` over the left half (x in [-1, 0]): its texels hold `z`,
// the rest keep the clear. Columns 31 and 32 straddle the edge and are skipped.
void expect_left_half_drawn(quat::test::GpuContext* g, float z) {
    std::array<asset::Vertex, 4> verts{};
    verts[0].position = {-1.0F, -1.0F, z};
    verts[1].position = {0.0F, -1.0F, z};
    verts[2].position = {0.0F, 1.0F, z};
    verts[3].position = {-1.0F, 1.0F, z};
    for (asset::Vertex& v : verts) v.normal = {0.0F, 0.0F, 1.0F};
    const std::array<std::uint32_t, 6> indices{0, 1, 2, 0, 2, 3};
    auto mesh = quat::test::upload_mesh(*g, verts, indices);
    ASSERT_OK(mesh);
    auto material = quat::test::occlusion::upload_grey(*g);
    ASSERT_OK(material);
    const std::array<r::DrawItem, 1> items{{{&*mesh, &*material, glm::mat4(1.0F)}}};
    auto out = render_depth(*g, items);
    ASSERT_OK(out);
    const std::vector<float>& depth = out->depth;
    std::size_t drawn = 0;
    for (const std::uint32_t texel : out->albedo) drawn += texel != 0 ? 1 : 0;
    const std::string seen = quat::test::describe_depth(depth, k_extent) +
                             "; albedo texels written by the draw: " + std::to_string(drawn);
    // Whatever the depth read-back holds, the left half must have drawn: that
    // separates a bad depth clear in the pass from a bad depth read-back.
    EXPECT_GT(drawn, k_extent.width * k_extent.height / 3) << seen;
    for (std::uint32_t y = 0; y < k_extent.height; ++y) {
        for (std::uint32_t x = 0; x < k_extent.width; ++x) {
            if (x == 31 || x == 32) continue;
            const float want = x < 31 ? z : 1.0F;
            ASSERT_EQ(depth[static_cast<std::size_t>(y) * k_extent.width + x], want)
                << "texel (" << x << ", " << y << "); " << seen;
        }
    }
}

} // namespace

TEST(GpuMeshPassDepth, DrawAtDepthZeroWritesItsDepth) {
    QUAT_REQUIRE_GPU(g);
    expect_left_half_drawn(g, 0.0F);
}

TEST(GpuMeshPassDepth, DrawAtDepthHalfWritesItsDepthAndTheRestKeepsTheClear) {
    QUAT_REQUIRE_GPU(g);
    expect_left_half_drawn(g, 0.5F);
}
