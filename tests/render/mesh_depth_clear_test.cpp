// The GBuffer pass's depth attachment (issue #554): cleared to 1.0, and a
// draw writes its own depth over the part of the screen it covers. Tells apart
// a depth cleared to the wrong value, a pass that did not run, and a read-back
// that happened before the render, from the depth read back alone.

#include <array>
#include <cstdint>
#include <cstring>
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

// The GBuffer depth of `items` under an identity camera, one float per texel.
std::expected<std::vector<float>, engine::core::Error>
render_depth(quat::test::GpuContext& g, std::span<const r::DrawItem> items) {
    auto pass = r::MeshPass::create(g.device, g.allocator, g.cache, g.transfer, g.shader_dir);
    if (!pass) return std::unexpected(pass.error());
    engine::rhi::TransientImagePool pool(g.device, g.allocator);
    engine::rhi::RenderGraph graph(pool);
    auto targets = pass->add_to_graph(graph, k_extent, glm::mat4(1.0F), items);
    if (!targets) return std::unexpected(targets.error());

    const VkDeviceSize bytes = static_cast<VkDeviceSize>(k_extent.width) * k_extent.height * 4;
    auto readback = quat::test::host_readback_buffer(g.allocator, bytes);
    if (!readback) return std::unexpected(readback.error());
    const VkBuffer dst = readback->handle();
    const engine::rhi::ResourceHandle depth = targets->depth;
    (void)graph.add_pass("test_depth_readback", engine::rhi::PassType::transfer)
        .reads(depth, engine::rhi::ResourceUsage::transfer_src)
        .execute([=](engine::rhi::PassContext& ctx) {
            VkBufferImageCopy region{};
            region.imageSubresource = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 0, 1};
            region.imageExtent = {k_extent.width, k_extent.height, 1};
            vkCmdCopyImageToBuffer(ctx.cmd(), ctx.resolve(depth).image,
                                   VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst, 1, &region);
        });
    if (auto c = graph.compile(); !c) return std::unexpected(c.error());
    auto done = quat::test::submit_and_wait(g.device, [&](VkCommandBuffer cmd) {
        graph.execute(cmd);
        quat::test::transfer_to_host_barrier(cmd);
    });
    if (!done) return std::unexpected(done.error());
    if (auto inv = readback->invalidate_mapped(); !inv) return std::unexpected(inv.error());
    std::vector<float> out(static_cast<std::size_t>(k_extent.width) * k_extent.height);
    std::memcpy(out.data(), readback->mapped(), bytes);
    return out;
}

} // namespace

TEST(GpuMeshPassDepth, DepthClearsToOne) {
    QUAT_REQUIRE_GPU(g);
    auto depth = render_depth(*g, {});
    ASSERT_OK(depth);
    for (const float d : *depth) {
        ASSERT_EQ(d, 1.0F) << quat::test::describe_depth(*depth, k_extent);
    }
}

// One draw at z = 0.5 over the left half (x in [-1, 0]): its texels hold 0.5,
// the rest keep the clear. Columns 31 and 32 straddle the edge and are skipped.
TEST(GpuMeshPassDepth, DrawWritesItsDepthAndTheRestKeepsTheClear) {
    QUAT_REQUIRE_GPU(g);
    std::array<asset::Vertex, 4> verts{};
    verts[0].position = {-1.0F, -1.0F, 0.5F};
    verts[1].position = {0.0F, -1.0F, 0.5F};
    verts[2].position = {0.0F, 1.0F, 0.5F};
    verts[3].position = {-1.0F, 1.0F, 0.5F};
    for (asset::Vertex& v : verts) v.normal = {0.0F, 0.0F, 1.0F};
    const std::array<std::uint32_t, 6> indices{0, 1, 2, 0, 2, 3};
    auto mesh = quat::test::upload_mesh(*g, verts, indices);
    ASSERT_OK(mesh);
    auto material = quat::test::occlusion::upload_grey(*g);
    ASSERT_OK(material);
    const std::array<r::DrawItem, 1> items{{{&*mesh, &*material, glm::mat4(1.0F)}}};
    auto depth = render_depth(*g, items);
    ASSERT_OK(depth);
    const std::string seen = quat::test::describe_depth(*depth, k_extent);
    for (std::uint32_t y = 0; y < k_extent.height; ++y) {
        for (std::uint32_t x = 0; x < k_extent.width; ++x) {
            if (x == 31 || x == 32) continue;
            const float want = x < 31 ? 0.5F : 1.0F;
            ASSERT_EQ((*depth)[static_cast<std::size_t>(y) * k_extent.width + x], want)
                << "texel (" << x << ", " << y << "); " << seen;
        }
    }
}
