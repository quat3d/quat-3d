// What clears do on this device (issue #554): a depth attachment cleared by
// LOAD_OP_CLEAR, by vkCmdClearAttachments inside a pass and by
// vkCmdClearDepthStencilImage outside one, and a colour attachment cleared by
// LOAD_OP_CLEAR, each to a value that is neither 0 nor 1, with no draw anywhere.
// A device that drops clear values reads zeros in every case; one that
// ignores LOAD_OP_CLEAR reads stale or garbage memory; a depth-only fault
// leaves the colour case intact.

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/renderer/mesh_pass.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/render_graph.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"
#include "support/readback_report.hpp"
#include "support/render_readback.hpp"

namespace {

namespace rhi = engine::rhi;

constexpr VkExtent2D k_extent{32, 32};
constexpr float      k_clear = 0.75F;

// Records `build(graph, image)` over a transient image of `format` / `usage`,
// reads the image's `aspect` back (4 bytes per texel) and returns the bytes.
std::expected<std::vector<std::uint8_t>, engine::core::Error>
run(quat::test::GpuContext& g, VkFormat format, VkImageUsageFlags usage, VkImageAspectFlags aspect,
    const std::function<void(rhi::RenderGraph&, rhi::ResourceHandle)>& build) {
    rhi::TransientImagePool pool(g.device, g.allocator);
    rhi::RenderGraph graph(pool);
    const rhi::ResourceHandle image = graph.create_transient_image(
        "clear_probe", format, k_extent, usage | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    build(graph, image);
    const VkDeviceSize bytes = static_cast<VkDeviceSize>(k_extent.width) * k_extent.height * 4;
    auto readback = quat::test::host_readback_buffer(g.allocator, bytes);
    if (!readback) return std::unexpected(readback.error());
    const VkBuffer dst = readback->handle();
    (void)graph.add_pass("clear_probe_readback", rhi::PassType::transfer)
        .reads(image, rhi::ResourceUsage::transfer_src)
        .execute([=](rhi::PassContext& ctx) {
            VkBufferImageCopy region{};
            region.imageSubresource = {aspect, 0, 0, 1};
            region.imageExtent = {k_extent.width, k_extent.height, 1};
            vkCmdCopyImageToBuffer(ctx.cmd(), ctx.resolve(image).image,
                                   VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst, 1, &region);
        });
    if (auto c = graph.compile(); !c) return std::unexpected(c.error());
    auto done = quat::test::submit_and_wait(g.device, [&](VkCommandBuffer cmd) {
        graph.execute(cmd);
        quat::test::transfer_to_host_barrier(cmd);
    });
    if (!done) return std::unexpected(done.error());
    if (auto inv = readback->invalidate_mapped(); !inv) return std::unexpected(inv.error());
    std::vector<std::uint8_t> out(static_cast<std::size_t>(bytes));
    std::memcpy(out.data(), readback->mapped(), out.size());
    return out;
}

[[nodiscard]] std::vector<float> as_floats(const std::vector<std::uint8_t>& bytes) {
    std::vector<float> out(bytes.size() / sizeof(float));
    std::memcpy(out.data(), bytes.data(), out.size() * sizeof(float));
    return out;
}

constexpr VkImageUsageFlags k_depth_usage =
    VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;

void begin_depth_rendering(VkCommandBuffer cmd, VkImageView view, VkAttachmentLoadOp load,
                           float value = k_clear) {
    VkRenderingAttachmentInfo depth{};
    depth.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    depth.imageView = view;
    depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    depth.loadOp = load;
    depth.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    depth.clearValue.depthStencil = {value, 0};
    VkRenderingInfo info{};
    info.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
    info.renderArea = {{0, 0}, k_extent};
    info.layerCount = 1;
    info.pDepthAttachment = &depth;
    vkCmdBeginRendering(cmd, &info);
}

void expect_all_depth(const std::vector<std::uint8_t>& bytes, float want) {
    const std::vector<float> depth = as_floats(bytes);
    std::size_t wrong = 0;
    for (const float d : depth) wrong += d == want ? 0 : 1;
    EXPECT_EQ(wrong, 0U) << quat::test::describe_depth(depth, k_extent, want);
}

} // namespace

TEST(GpuClearSemantics, DepthLoadOpClearInARenderingPass) {
    QUAT_REQUIRE_GPU(g);
    auto bytes = run(*g, VK_FORMAT_D32_SFLOAT, k_depth_usage, VK_IMAGE_ASPECT_DEPTH_BIT,
                     [](rhi::RenderGraph& graph, rhi::ResourceHandle image) {
                         graph.add_pass("clear_load_op", rhi::PassType::graphics)
                             .writes(image, rhi::ResourceUsage::depth_attachment)
                             .execute([image](rhi::PassContext& ctx) {
                                 begin_depth_rendering(ctx.cmd(), ctx.resolve(image).view,
                                                       VK_ATTACHMENT_LOAD_OP_CLEAR);
                                 vkCmdEndRendering(ctx.cmd());
                             });
                     });
    ASSERT_OK(bytes);
    expect_all_depth(*bytes, k_clear);
}

TEST(GpuClearSemantics, DepthClearAttachmentsInsideARenderingPass) {
    QUAT_REQUIRE_GPU(g);
    // The image first holds 0.25 (a transfer clear), the pass LOADs it and
    // clears the attachment to 0.75 with vkCmdClearAttachments.
    auto bytes = run(*g, VK_FORMAT_D32_SFLOAT, k_depth_usage, VK_IMAGE_ASPECT_DEPTH_BIT,
                     [](rhi::RenderGraph& graph, rhi::ResourceHandle image) {
                         graph.add_pass("clear_seed", rhi::PassType::transfer)
                             .writes(image, rhi::ResourceUsage::transfer_dst)
                             .execute([image](rhi::PassContext& ctx) {
                                 const VkClearDepthStencilValue seed{0.25F, 0};
                                 const VkImageSubresourceRange range{VK_IMAGE_ASPECT_DEPTH_BIT, 0,
                                                                     1, 0, 1};
                                 vkCmdClearDepthStencilImage(
                                     ctx.cmd(), ctx.resolve(image).image,
                                     VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &seed, 1, &range);
                             });
                         graph.add_pass("clear_attachments", rhi::PassType::graphics)
                             .writes(image, rhi::ResourceUsage::depth_attachment)
                             .execute([image](rhi::PassContext& ctx) {
                                 begin_depth_rendering(ctx.cmd(), ctx.resolve(image).view,
                                                       VK_ATTACHMENT_LOAD_OP_LOAD);
                                 VkClearAttachment clear{};
                                 clear.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
                                 clear.clearValue.depthStencil = {k_clear, 0};
                                 const VkClearRect rect{{{0, 0}, k_extent}, 0, 1};
                                 vkCmdClearAttachments(ctx.cmd(), 1, &clear, 1, &rect);
                                 vkCmdEndRendering(ctx.cmd());
                             });
                     });
    ASSERT_OK(bytes);
    expect_all_depth(*bytes, k_clear);
}

TEST(GpuClearSemantics, DepthClearImageOutsideAPass) {
    QUAT_REQUIRE_GPU(g);
    auto bytes = run(*g, VK_FORMAT_D32_SFLOAT, k_depth_usage, VK_IMAGE_ASPECT_DEPTH_BIT,
                     [](rhi::RenderGraph& graph, rhi::ResourceHandle image) {
                         graph.add_pass("clear_image", rhi::PassType::transfer)
                             .writes(image, rhi::ResourceUsage::transfer_dst)
                             .execute([image](rhi::PassContext& ctx) {
                                 const VkClearDepthStencilValue value{k_clear, 0};
                                 const VkImageSubresourceRange range{VK_IMAGE_ASPECT_DEPTH_BIT, 0,
                                                                     1, 0, 1};
                                 vkCmdClearDepthStencilImage(
                                     ctx.cmd(), ctx.resolve(image).image,
                                     VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &value, 1, &range);
                             });
                     });
    ASSERT_OK(bytes);
    expect_all_depth(*bytes, k_clear);
}

TEST(GpuClearSemantics, ColourLoadOpClearInARenderingPass) {
    QUAT_REQUIRE_GPU(g);
    auto bytes = run(*g, VK_FORMAT_R8G8B8A8_UNORM,
                     VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, VK_IMAGE_ASPECT_COLOR_BIT,
                     [](rhi::RenderGraph& graph, rhi::ResourceHandle image) {
                         graph.add_pass("clear_colour", rhi::PassType::graphics)
                             .writes(image, rhi::ResourceUsage::color_attachment)
                             .execute([image](rhi::PassContext& ctx) {
                                 VkRenderingAttachmentInfo colour{};
                                 colour.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
                                 colour.imageView = ctx.resolve(image).view;
                                 colour.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
                                 colour.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
                                 colour.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
                                 colour.clearValue.color = {{0.25F, 0.5F, 0.75F, 1.0F}};
                                 VkRenderingInfo info{};
                                 info.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
                                 info.renderArea = {{0, 0}, k_extent};
                                 info.layerCount = 1;
                                 info.colorAttachmentCount = 1;
                                 info.pColorAttachments = &colour;
                                 vkCmdBeginRendering(ctx.cmd(), &info);
                                 vkCmdEndRendering(ctx.cmd());
                             });
                     });
    ASSERT_OK(bytes);
    std::size_t wrong = 0;
    for (std::size_t i = 0; i < bytes->size(); i += 4) {
        const bool ok = std::abs(int((*bytes)[i]) - 64) <= 1 && std::abs(int((*bytes)[i + 1]) - 128) <= 1 &&
                        std::abs(int((*bytes)[i + 2]) - 191) <= 1 && (*bytes)[i + 3] == 255;
        wrong += ok ? 0 : 1;
    }
    EXPECT_EQ(wrong, 0U) << "of " << bytes->size() / 4 << " texels, first (" << int((*bytes)[0])
                         << ", " << int((*bytes)[1]) << ", " << int((*bytes)[2]) << ", "
                         << int((*bytes)[3]) << "), wanted (64, 128, 191, 255)";
}

namespace {

// A LOAD_OP_CLEAR depth pass, no draw, of an image with `usage`, cleared to `value`.
void expect_depth_load_op_clear(quat::test::GpuContext& g, VkImageUsageFlags usage, float value) {
    auto bytes = run(g, VK_FORMAT_D32_SFLOAT, usage, VK_IMAGE_ASPECT_DEPTH_BIT,
                     [value](rhi::RenderGraph& graph, rhi::ResourceHandle image) {
                         graph.add_pass("clear_load_op", rhi::PassType::graphics)
                             .writes(image, rhi::ResourceUsage::depth_attachment)
                             .execute([image, value](rhi::PassContext& ctx) {
                                 begin_depth_rendering(ctx.cmd(), ctx.resolve(image).view,
                                                       VK_ATTACHMENT_LOAD_OP_CLEAR, value);
                                 vkCmdEndRendering(ctx.cmd());
                             });
                     });
    ASSERT_OK(bytes);
    expect_all_depth(*bytes, value);
}

} // namespace

// The GBuffer depth is cleared to 1.0 and is also sampled (HiZ, lighting).
TEST(GpuClearSemantics, DepthLoadOpClearToOne) {
    QUAT_REQUIRE_GPU(g);
    expect_depth_load_op_clear(*g, k_depth_usage, 1.0F);
}

TEST(GpuClearSemantics, DepthLoadOpClearToOneOfASampledImage) {
    QUAT_REQUIRE_GPU(g);
    expect_depth_load_op_clear(*g, k_depth_usage | VK_IMAGE_USAGE_SAMPLED_BIT, 1.0F);
}

TEST(GpuClearSemantics, DepthLoadOpClearToHalfOfASampledImage) {
    QUAT_REQUIRE_GPU(g);
    expect_depth_load_op_clear(*g, k_depth_usage | VK_IMAGE_USAGE_SAMPLED_BIT, k_clear);
}

namespace {

// The GBuffer pass's attachments exactly (six colour formats, D32 sampled and
// readable), cleared to 1.0, no draw and no cull pass: tells whether the
// attachment set or the MeshPass's own work (cull compute, indirect draws)
// makes the depth read zero.
struct ProbeShape {
    bool         storage = false;
    std::size_t  colours = 6;
    bool         rgba8_only = false; // every colour attachment R8G8B8A8_UNORM
    bool         colour_sampled = true; // colour usage has SAMPLED (MeshPass does)
    bool         dedicated = false;   // dedicated memory for attachment images
    bool         depth_first = false; // create the depth image before the colour ones
    float        depth_clear = 1.0F;
    // The depth image's usage (MeshPass: attachment | sampled | transfer-src).
    VkImageUsageFlags depth_usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT |
                                    VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
};

void six_attachment_probe(const rhi::Device& device, rhi::GpuAllocator& allocator,
                          const ProbeShape& shape) {
    const bool storage = shape.storage;
    namespace r = engine::renderer;
    struct DedicatedGuard {
        rhi::GpuAllocator& a;
        bool               before;
        ~DedicatedGuard() { a.set_dedicated_attachments(before); }
    } guard{allocator, allocator.dedicated_attachments()};
    allocator.set_dedicated_attachments(shape.dedicated);
    rhi::TransientImagePool pool(device, allocator);
    rhi::RenderGraph graph(pool);
    const VkImageUsageFlags colour_usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                                           (shape.colour_sampled ? VK_IMAGE_USAGE_SAMPLED_BIT : 0U) |
                                           VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    rhi::ResourceHandle depth{};
    const auto make_depth = [&] {
        depth = graph.create_transient_image("probe_depth", r::gbuffer_depth_format, k_extent,
                                             shape.depth_usage);
    };
    if (shape.depth_first) make_depth();
    std::array<rhi::ResourceHandle, 6> colours{};
    for (std::size_t i = 0; i < shape.colours; ++i) {
        // MeshPass gives albedo (0) and material (2) STORAGE where supported.
        const bool with_storage = storage && (i == 0 || i == 2);
        colours[i] = graph.create_transient_image(
            "probe_colour", shape.rgba8_only ? VK_FORMAT_R8G8B8A8_UNORM : r::gbuffer_color_formats[i],
            k_extent,
            colour_usage | (with_storage ? VK_IMAGE_USAGE_STORAGE_BIT : 0U));
    }
    if (!shape.depth_first) make_depth();
    auto pass = graph.add_pass("probe_gbuffer", rhi::PassType::graphics);
    for (std::size_t i = 0; i < shape.colours; ++i) {
        pass.writes(colours[i], rhi::ResourceUsage::color_attachment);
    }
    pass.writes(depth, rhi::ResourceUsage::depth_attachment)
        .execute([colours, depth, shape](rhi::PassContext& ctx) {
            std::array<VkRenderingAttachmentInfo, 6> attachments{};
            for (std::size_t i = 0; i < shape.colours; ++i) {
                attachments[i].sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
                attachments[i].imageView = ctx.resolve(colours[i]).view;
                attachments[i].imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
                attachments[i].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
                attachments[i].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
                attachments[i].clearValue.color = {{0.0F, 0.0F, 0.0F, 0.0F}};
            }
            VkRenderingAttachmentInfo d{};
            d.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
            d.imageView = ctx.resolve(depth).view;
            d.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
            d.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
            d.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            d.clearValue.depthStencil = {shape.depth_clear, 0};
            VkRenderingInfo info{};
            info.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
            info.renderArea = {{0, 0}, k_extent};
            info.layerCount = 1;
            info.colorAttachmentCount = static_cast<std::uint32_t>(shape.colours);
            info.pColorAttachments = attachments.data();
            info.pDepthAttachment = &d;
            vkCmdBeginRendering(ctx.cmd(), &info);
            vkCmdEndRendering(ctx.cmd());
        });
    const VkDeviceSize bytes = static_cast<VkDeviceSize>(k_extent.width) * k_extent.height * 4;
    auto readback = quat::test::host_readback_buffer(allocator, bytes);
    ASSERT_OK(readback);
    const VkBuffer dst = readback->handle();
    (void)graph.add_pass("probe_readback", rhi::PassType::transfer)
        .reads(depth, rhi::ResourceUsage::transfer_src)
        .execute([=](rhi::PassContext& ctx) {
            VkBufferImageCopy region{};
            region.imageSubresource = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 0, 1};
            region.imageExtent = {k_extent.width, k_extent.height, 1};
            vkCmdCopyImageToBuffer(ctx.cmd(), ctx.resolve(depth).image,
                                   VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst, 1, &region);
        });
    if (auto c = graph.compile(); !c) {
        GTEST_SKIP() << "probe images not creatable here: " << c.error().message;
    }
    auto done = quat::test::submit_and_wait(device, [&](VkCommandBuffer cmd) {
        graph.execute(cmd);
        quat::test::transfer_to_host_barrier(cmd);
    });
    ASSERT_OK(done);
    ASSERT_OK(readback->invalidate_mapped());
    std::vector<std::uint8_t> out(static_cast<std::size_t>(bytes));
    std::memcpy(out.data(), readback->mapped(), out.size());
    expect_all_depth(out, shape.depth_clear);
}

} // namespace

TEST(GpuClearSemantics, DepthClearToOneBesideSixGBufferColourAttachments) {
    QUAT_REQUIRE_GPU(g);
    six_attachment_probe(g->device, g->allocator, ProbeShape{});
}

// The same, with STORAGE usage on albedo and material as MeshPass creates them.
TEST(GpuClearSemantics, DepthClearToOneBesideSixAttachmentsWithStorageUsage) {
    QUAT_REQUIRE_GPU(g);
    six_attachment_probe(g->device, g->allocator, ProbeShape{.storage = true});
}

namespace {

// The six-attachment probe on a device of its own whose VkApplicationInfo
// carries `application_name`: drivers keep per-application profiles.
void six_attachment_probe_named(quat::test::GpuContext* g, const char* application_name) {
    auto device = rhi::Device::create({.enable_validation = false,
                                       .application_name = application_name});
    if (!device) GTEST_SKIP() << "no second device: " << device.error().message;
    auto allocator = rhi::GpuAllocator::create(*device);
    ASSERT_OK(allocator);
    (void)g;
    six_attachment_probe(*device, *allocator, ProbeShape{});
}

} // namespace

TEST(GpuClearSemantics, SixAttachmentsOnAFreshDeviceNamedEngineTests) {
    QUAT_REQUIRE_GPU(g);
    six_attachment_probe_named(g, "engine_tests");
}

TEST(GpuClearSemantics, SixAttachmentsOnAFreshDeviceNamedLikeTheGame) {
    QUAT_REQUIRE_GPU(g);
    six_attachment_probe_named(g, "quat-3d");
}

// How many colour attachments beside the D32 depth it takes, which formats, and
// whether the clear value matters (0.75 is not a fast-clear value).
TEST(GpuClearSemantics, DepthClearToOneBesideOneColourAttachment) {
    QUAT_REQUIRE_GPU(g);
    six_attachment_probe(g->device, g->allocator, ProbeShape{.colours = 1});
}

TEST(GpuClearSemantics, DepthClearToOneBesideTwoColourAttachments) {
    QUAT_REQUIRE_GPU(g);
    six_attachment_probe(g->device, g->allocator, ProbeShape{.colours = 2});
}

TEST(GpuClearSemantics, DepthClearToOneBesideFourColourAttachments) {
    QUAT_REQUIRE_GPU(g);
    six_attachment_probe(g->device, g->allocator, ProbeShape{.colours = 4});
}

TEST(GpuClearSemantics, DepthClearToOneBesideFiveColourAttachments) {
    QUAT_REQUIRE_GPU(g);
    six_attachment_probe(g->device, g->allocator, ProbeShape{.colours = 5});
}

TEST(GpuClearSemantics, DepthClearToOneBesideSixRgba8ColourAttachments) {
    QUAT_REQUIRE_GPU(g);
    six_attachment_probe(g->device, g->allocator, ProbeShape{.rgba8_only = true});
}

TEST(GpuClearSemantics, DepthClearToHalfBesideSixGBufferColourAttachments) {
    QUAT_REQUIRE_GPU(g);
    six_attachment_probe(g->device, g->allocator, ProbeShape{.depth_clear = 0.75F});
}

// The depth image's usage flags: MeshPass's depth has no TRANSFER_DST, and
// every passing probe above has it.
TEST(GpuClearSemantics, DepthOnlyLoadOpClearWithMeshPassUsage) {
    QUAT_REQUIRE_GPU(g);
    expect_depth_load_op_clear(
        *g, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, 1.0F);
}

TEST(GpuClearSemantics, DepthOnlyLoadOpClearWithAttachmentUsageOnly) {
    QUAT_REQUIRE_GPU(g);
    expect_depth_load_op_clear(*g, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, 1.0F);
}

TEST(GpuClearSemantics, DepthClearToOneBesideOneColourAttachmentWithTransferDst) {
    QUAT_REQUIRE_GPU(g);
    six_attachment_probe(
        g->device, g->allocator,
        ProbeShape{.colours = 1,
                   .depth_usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT |
                                  VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                                  VK_IMAGE_USAGE_TRANSFER_DST_BIT});
}

namespace {

// The same question without the render graph: hand-built images, views,
// barriers and VkRenderingInfo, one depth cleared to 1.0 with or without one
// colour attachment beside it, then a copy out. A failure here with the
// colour attachment is the driver's; a pass puts the fault in the graph.
void raw_vulkan_probe(quat::test::GpuContext* g, bool with_colour, VkImageUsageFlags depth_extra) {
    const VkDevice vk = g->device.handle();
    auto depth_image = g->allocator.create_image(
        VK_FORMAT_D32_SFLOAT, k_extent,
        VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | depth_extra);
    ASSERT_OK(depth_image);
    auto colour_image = g->allocator.create_image(
        VK_FORMAT_R8G8B8A8_UNORM, k_extent,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    ASSERT_OK(colour_image);
    const VkDeviceSize bytes = static_cast<VkDeviceSize>(k_extent.width) * k_extent.height * 4;
    auto readback = quat::test::host_readback_buffer(g->allocator, bytes);
    ASSERT_OK(readback);

    const auto make_view = [&](VkImage image, VkFormat format, VkImageAspectFlags aspect) {
        VkImageViewCreateInfo vi{};
        vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        vi.image = image;
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = format;
        vi.subresourceRange = {aspect, 0, 1, 0, 1};
        VkImageView view = VK_NULL_HANDLE;
        EXPECT_EQ(vkCreateImageView(vk, &vi, nullptr, &view), VK_SUCCESS);
        return view;
    };
    const VkImageView depth_view =
        make_view(depth_image->handle(), VK_FORMAT_D32_SFLOAT, VK_IMAGE_ASPECT_DEPTH_BIT);
    const VkImageView colour_view =
        make_view(colour_image->handle(), VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_ASPECT_COLOR_BIT);

    const auto barrier = [](VkCommandBuffer cmd, VkImage image, VkImageAspectFlags aspect,
                            VkImageLayout from, VkImageLayout to, VkPipelineStageFlags2 src_stage,
                            VkAccessFlags2 src_access, VkPipelineStageFlags2 dst_stage,
                            VkAccessFlags2 dst_access) {
        VkImageMemoryBarrier2 b{};
        b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
        b.srcStageMask = src_stage;
        b.srcAccessMask = src_access;
        b.dstStageMask = dst_stage;
        b.dstAccessMask = dst_access;
        b.oldLayout = from;
        b.newLayout = to;
        b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = image;
        b.subresourceRange = {aspect, 0, 1, 0, 1};
        VkDependencyInfo dep{};
        dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        dep.imageMemoryBarrierCount = 1;
        dep.pImageMemoryBarriers = &b;
        vkCmdPipelineBarrier2(cmd, &dep);
    };

    const VkBuffer dst = readback->handle();
    auto done = quat::test::submit_and_wait(g->device, [&](VkCommandBuffer cmd) {
        barrier(cmd, depth_image->handle(), VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0,
                VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT |
                    VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT |
                    VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT);
        if (with_colour) {
            barrier(cmd, colour_image->handle(), VK_IMAGE_ASPECT_COLOR_BIT,
                    VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                    VK_PIPELINE_STAGE_2_NONE, 0, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                    VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
        }
        VkRenderingAttachmentInfo colour{};
        colour.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        colour.imageView = colour_view;
        colour.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        colour.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        colour.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        colour.clearValue.color = {{0.0F, 0.0F, 0.0F, 0.0F}};
        VkRenderingAttachmentInfo depth{};
        depth.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        depth.imageView = depth_view;
        depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
        depth.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        depth.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        depth.clearValue.depthStencil = {1.0F, 0};
        VkRenderingInfo info{};
        info.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
        info.renderArea = {{0, 0}, k_extent};
        info.layerCount = 1;
        info.colorAttachmentCount = with_colour ? 1U : 0U;
        info.pColorAttachments = with_colour ? &colour : nullptr;
        info.pDepthAttachment = &depth;
        vkCmdBeginRendering(cmd, &info);
        vkCmdEndRendering(cmd);
        barrier(cmd, depth_image->handle(), VK_IMAGE_ASPECT_DEPTH_BIT,
                VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT |
                    VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_COPY_BIT,
                VK_ACCESS_2_TRANSFER_READ_BIT);
        VkBufferImageCopy region{};
        region.imageSubresource = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 0, 1};
        region.imageExtent = {k_extent.width, k_extent.height, 1};
        vkCmdCopyImageToBuffer(cmd, depth_image->handle(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                               dst, 1, &region);
        quat::test::transfer_to_host_barrier(cmd);
    });
    vkDestroyImageView(vk, depth_view, nullptr);
    vkDestroyImageView(vk, colour_view, nullptr);
    ASSERT_OK(done);
    ASSERT_OK(readback->invalidate_mapped());
    std::vector<std::uint8_t> out(static_cast<std::size_t>(bytes));
    std::memcpy(out.data(), readback->mapped(), out.size());
    expect_all_depth(out, 1.0F);
}

} // namespace

TEST(GpuClearSemantics, RawVulkanDepthOnlyClearToOne) {
    QUAT_REQUIRE_GPU(g);
    raw_vulkan_probe(g, false, 0);
}

TEST(GpuClearSemantics, RawVulkanDepthClearToOneBesideOneColourAttachment) {
    QUAT_REQUIRE_GPU(g);
    raw_vulkan_probe(g, true, 0);
}

TEST(GpuClearSemantics, RawVulkanDepthClearToOneBesideOneColourAttachmentWithTransferDst) {
    QUAT_REQUIRE_GPU(g);
    raw_vulkan_probe(g, true, VK_IMAGE_USAGE_TRANSFER_DST_BIT);
}

// Creation order: the depth image created before the colour one (the raw probe
// does that); MeshPass and the failing probes create it after.
TEST(GpuClearSemantics, DepthCreatedBeforeOneColourAttachmentThroughTheGraph) {
    QUAT_REQUIRE_GPU(g);
    six_attachment_probe(g->device, g->allocator, ProbeShape{.colours = 1, .depth_first = true});
}

TEST(GpuClearSemantics, DepthCreatedBeforeSixColourAttachmentsThroughTheGraph) {
    QUAT_REQUIRE_GPU(g);
    six_attachment_probe(g->device, g->allocator, ProbeShape{.depth_first = true});
}

// The raw probe's colour image has no SAMPLED usage; the graph probes' have.
TEST(GpuClearSemantics, DepthClearToOneBesideOneUnsampledColourAttachmentThroughTheGraph) {
    QUAT_REQUIRE_GPU(g);
    six_attachment_probe(g->device, g->allocator,
                         ProbeShape{.colours = 1, .colour_sampled = false,
                                    .depth_usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT |
                                                   VK_IMAGE_USAGE_TRANSFER_SRC_BIT});
}

namespace {

[[nodiscard]] std::string describe_barrier(const VkImageMemoryBarrier2& b) {
    return "image " + std::to_string(reinterpret_cast<std::uintptr_t>(b.image)) + " aspect 0x" +
           std::to_string(b.subresourceRange.aspectMask) + " layout " +
           std::to_string(b.oldLayout) + " -> " + std::to_string(b.newLayout) + " src stage 0x" +
           std::to_string(b.srcStageMask) + " access 0x" + std::to_string(b.srcAccessMask) +
           " dst stage 0x" + std::to_string(b.dstStageMask) + " access 0x" +
           std::to_string(b.dstAccessMask);
}

} // namespace

// The barriers the graph plans for the colour + depth probe (no GPU work run):
// the gbuffer pass moves the depth from UNDEFINED, and the read-back pass must
// move it on from DEPTH_ATTACHMENT_OPTIMAL, never from UNDEFINED, which would
// discard the clear on a driver that compresses depth. Valid on every driver.
TEST(GpuClearSemantics, TheGraphNeverReadsBackDepthThroughAnUndefinedTransition) {
    QUAT_REQUIRE_GPU(g);
    namespace r = engine::renderer;
    for (const std::size_t colours : {std::size_t{0}, std::size_t{1}, std::size_t{6}}) {
        rhi::TransientImagePool pool(g->device, g->allocator);
        rhi::RenderGraph graph(pool);
        std::array<rhi::ResourceHandle, 6> colour{};
        for (std::size_t i = 0; i < colours; ++i) {
            colour[i] = graph.create_transient_image(
                "probe_colour", r::gbuffer_color_formats[i], k_extent,
                VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                    VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
        }
        const rhi::ResourceHandle depth = graph.create_transient_image(
            "probe_depth", r::gbuffer_depth_format, k_extent,
            VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
        auto pass = graph.add_pass("probe_gbuffer", rhi::PassType::graphics);
        for (std::size_t i = 0; i < colours; ++i) {
            pass.writes(colour[i], rhi::ResourceUsage::color_attachment);
        }
        pass.writes(depth, rhi::ResourceUsage::depth_attachment).execute([](rhi::PassContext&) {});
        (void)graph.add_pass("probe_readback", rhi::PassType::transfer)
            .reads(depth, rhi::ResourceUsage::transfer_src)
            .execute([](rhi::PassContext&) {});
        ASSERT_TRUE(graph.compile().has_value());

        std::string dump;
        for (const char* name : {"probe_gbuffer", "probe_readback"}) {
            for (const VkImageMemoryBarrier2& b : graph.planned_barriers(name)) {
                dump += std::string(name) + ": " + describe_barrier(b) + "\n";
            }
        }
        std::fprintf(stderr, "[barriers, %zu colour attachment(s)]\n%s", colours, dump.c_str());
        std::size_t depth_barriers = 0;
        for (const char* name : {"probe_gbuffer", "probe_readback"}) {
            for (const VkImageMemoryBarrier2& b : graph.planned_barriers(name)) {
                if ((b.subresourceRange.aspectMask & VK_IMAGE_ASPECT_DEPTH_BIT) == 0) continue;
                ++depth_barriers;
                if (std::string_view(name) == "probe_gbuffer") {
                    EXPECT_EQ(b.oldLayout, VK_IMAGE_LAYOUT_UNDEFINED) << dump;
                    EXPECT_EQ(b.newLayout, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL) << dump;
                } else {
                    EXPECT_EQ(b.oldLayout, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL) << dump;
                    EXPECT_EQ(b.newLayout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL) << dump;
                }
            }
        }
        EXPECT_EQ(depth_barriers, 2U) << "colour attachments: " << colours << "\n" << dump;
    }
}

// The graph with the raw probe's create info on every count: depth created
// first, usage attachment | transfer-src, colour without SAMPLED.
TEST(GpuClearSemantics, GraphWithTheRawProbesImageCreateInfo) {
    QUAT_REQUIRE_GPU(g);
    six_attachment_probe(g->device, g->allocator,
                         ProbeShape{.colours = 1, .colour_sampled = false, .depth_first = true,
                                    .depth_usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT |
                                                   VK_IMAGE_USAGE_TRANSFER_SRC_BIT});
}

// Depth created last, as MeshPass does, but with dedicated memory for every
// attachment image: if this passes where the same probe without it fails, the
// failing case shares memory between images.
TEST(GpuClearSemantics, DepthLastBesideOneColourAttachmentWithDedicatedMemory) {
    QUAT_REQUIRE_GPU(g);
    six_attachment_probe(g->device, g->allocator, ProbeShape{.colours = 1, .dedicated = true});
}

TEST(GpuClearSemantics, DepthLastBesideSixColourAttachmentsWithDedicatedMemory) {
    QUAT_REQUIRE_GPU(g);
    six_attachment_probe(g->device, g->allocator, ProbeShape{.dedicated = true});
}

namespace {

struct Placed {
    const char*    what;
    VmaAllocationInfo info;
};

void expect_no_overlap(const std::vector<Placed>& placed) {
    std::string dump;
    for (const Placed& p : placed) {
        dump += std::string(p.what) + ": memory " +
                std::to_string(reinterpret_cast<std::uintptr_t>(p.info.deviceMemory)) +
                " offset " + std::to_string(p.info.offset) + " size " + std::to_string(p.info.size) +
                " type " + std::to_string(p.info.memoryType) + "\n";
    }
    std::fprintf(stderr, "[image placement]\n%s", dump.c_str());
    for (std::size_t i = 0; i < placed.size(); ++i) {
        for (std::size_t j = i + 1; j < placed.size(); ++j) {
            const VmaAllocationInfo& a = placed[i].info;
            const VmaAllocationInfo& b = placed[j].info;
            if (a.deviceMemory != b.deviceMemory) continue;
            const bool apart = a.offset + a.size <= b.offset || b.offset + b.size <= a.offset;
            EXPECT_TRUE(apart) << placed[i].what << " overlaps " << placed[j].what << "\n" << dump;
        }
    }
}

} // namespace

// Where the allocator places the probe's images, in both creation orders
// (the same create calls the transient pool makes): no two may overlap.
TEST(GpuClearSemantics, ImagesTheAllocatorPlacesNeverOverlap) {
    QUAT_REQUIRE_GPU(g);
    namespace r = engine::renderer;
    const VkImageUsageFlags colour_usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                                           VK_IMAGE_USAGE_SAMPLED_BIT |
                                           VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    const VkImageUsageFlags depth_usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT |
                                          VK_IMAGE_USAGE_SAMPLED_BIT |
                                          VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    for (const bool depth_first : {false, true}) {
        std::vector<rhi::GpuImage> images;
        std::vector<Placed> placed;
        const auto add_depth = [&] {
            auto d = g->allocator.create_image(r::gbuffer_depth_format, k_extent, depth_usage);
            ASSERT_OK(d);
            images.push_back(std::move(*d));
        };
        if (depth_first) add_depth();
        for (std::size_t i = 0; i < 6; ++i) {
            auto c = g->allocator.create_image(r::gbuffer_color_formats[i], k_extent, colour_usage);
            ASSERT_OK(c);
            images.push_back(std::move(*c));
        }
        if (!depth_first) add_depth();
        for (std::size_t i = 0; i < images.size(); ++i) {
            const bool is_depth = depth_first ? i == 0 : i == images.size() - 1;
            VmaAllocationInfo info{};
            vmaGetAllocationInfo(g->allocator.handle(), images[i].allocation(), &info);
            placed.push_back({is_depth ? "depth" : "colour", info});
        }
        std::fprintf(stderr, "[order: depth %s]\n", depth_first ? "first" : "last");
        expect_no_overlap(placed);
    }
}
