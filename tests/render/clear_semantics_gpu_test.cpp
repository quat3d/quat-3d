// Depth cleared next to colour attachments (issue #554): on an NVIDIA L4 a
// depth image created AFTER the colour images, suballocated in their memory
// block, read back as zeros after a LOAD_OP_CLEAR to 1.0; created first, or
// with memory of its own, it was right. These tests clear depth beside zero to
// six colour attachments through the render graph and through hand-built Vulkan,
// check the barriers the graph plans, and pin down that render targets get their
// own VkDeviceMemory (GpuAllocator::create_image).

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <utility>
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
constexpr float k_clear = 0.75F;

// Records `build(graph, image)` over a transient image of `format` / `usage`,
// reads the image's `aspect` back (4 bytes per texel) and returns the bytes.
std::expected<std::vector<std::uint8_t>, engine::core::Error>
run(quat::test::GpuContext &g, VkFormat format, VkImageUsageFlags usage, VkImageAspectFlags aspect,
    const std::function<void(rhi::RenderGraph &, rhi::ResourceHandle)> &build) {
    rhi::TransientImagePool pool(g.device, g.allocator);
    rhi::RenderGraph graph(pool);
    const rhi::ResourceHandle image = graph.create_transient_image(
        "clear_probe", format, k_extent, usage | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    build(graph, image);
    const VkDeviceSize bytes = static_cast<VkDeviceSize>(k_extent.width) * k_extent.height * 4;
    auto readback = quat::test::host_readback_buffer(g.allocator, bytes);
    if (!readback)
        return std::unexpected(readback.error());
    const VkBuffer dst = readback->handle();
    (void)graph.add_pass("clear_probe_readback", rhi::PassType::transfer)
        .reads(image, rhi::ResourceUsage::transfer_src)
        .execute([=](rhi::PassContext &ctx) {
            VkBufferImageCopy region{};
            region.imageSubresource = {aspect, 0, 0, 1};
            region.imageExtent = {k_extent.width, k_extent.height, 1};
            vkCmdCopyImageToBuffer(ctx.cmd(), ctx.resolve(image).image,
                                   VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst, 1, &region);
        });
    if (auto c = graph.compile(); !c)
        return std::unexpected(c.error());
    auto done = quat::test::submit_and_wait(g.device, [&](VkCommandBuffer cmd) {
        graph.execute(cmd);
        quat::test::transfer_to_host_barrier(cmd);
    });
    if (!done)
        return std::unexpected(done.error());
    if (auto inv = readback->invalidate_mapped(); !inv)
        return std::unexpected(inv.error());
    std::vector<std::uint8_t> out(static_cast<std::size_t>(bytes));
    std::memcpy(out.data(), readback->mapped(), out.size());
    return out;
}

[[nodiscard]] std::vector<float> as_floats(const std::vector<std::uint8_t> &bytes) {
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

void expect_all_depth(const std::vector<std::uint8_t> &bytes, float want) {
    const std::vector<float> depth = as_floats(bytes);
    std::size_t wrong = 0;
    for (const float d : depth)
        wrong += d == want ? 0 : 1;
    EXPECT_EQ(wrong, 0U) << quat::test::describe_depth(depth, k_extent, want);
}

} // namespace

namespace {

// A LOAD_OP_CLEAR depth pass, no draw, of an image with `usage`, cleared to `value`.
void expect_depth_load_op_clear(quat::test::GpuContext &g, VkImageUsageFlags usage, float value) {
    auto bytes = run(g, VK_FORMAT_D32_SFLOAT, usage, VK_IMAGE_ASPECT_DEPTH_BIT,
                     [value](rhi::RenderGraph &graph, rhi::ResourceHandle image) {
                         graph.add_pass("clear_load_op", rhi::PassType::graphics)
                             .writes(image, rhi::ResourceUsage::depth_attachment)
                             .execute([image, value](rhi::PassContext &ctx) {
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

namespace {

// The GBuffer pass's attachments exactly (six colour formats, D32 sampled and
// readable), cleared to 1.0, no draw and no cull pass: tells whether the
// attachment set or the MeshPass's own work (cull compute, indirect draws)
// makes the depth read zero.
struct ProbeShape {
    bool storage = false;
    std::size_t colours = 6;
    bool rgba8_only = false;    // every colour attachment R8G8B8A8_UNORM
    bool colour_sampled = true; // colour usage has SAMPLED (MeshPass does)
    bool depth_first = false;   // create the depth image before the colour ones
    float depth_clear = 1.0F;
    // The depth image's usage (MeshPass: attachment | sampled | transfer-src).
    VkImageUsageFlags depth_usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT |
                                    VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
};

void six_attachment_probe(const rhi::Device &device, rhi::GpuAllocator &allocator,
                          const ProbeShape &shape) {
    const bool storage = shape.storage;
    namespace r = engine::renderer;
    rhi::TransientImagePool pool(device, allocator);
    rhi::RenderGraph graph(pool);
    const VkImageUsageFlags colour_usage =
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
        (shape.colour_sampled ? VK_IMAGE_USAGE_SAMPLED_BIT : 0U) | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    rhi::ResourceHandle depth{};
    const auto make_depth = [&] {
        depth = graph.create_transient_image("probe_depth", r::gbuffer_depth_format, k_extent,
                                             shape.depth_usage);
    };
    if (shape.depth_first)
        make_depth();
    std::array<rhi::ResourceHandle, 6> colours{};
    for (std::size_t i = 0; i < shape.colours; ++i) {
        // MeshPass gives albedo (0) and material (2) STORAGE where supported.
        const bool with_storage = storage && (i == 0 || i == 2);
        colours[i] = graph.create_transient_image(
            "probe_colour",
            shape.rgba8_only ? VK_FORMAT_R8G8B8A8_UNORM : r::gbuffer_color_formats[i], k_extent,
            colour_usage | (with_storage ? VK_IMAGE_USAGE_STORAGE_BIT : 0U));
    }
    if (!shape.depth_first)
        make_depth();
    auto pass = graph.add_pass("probe_gbuffer", rhi::PassType::graphics);
    for (std::size_t i = 0; i < shape.colours; ++i) {
        pass.writes(colours[i], rhi::ResourceUsage::color_attachment);
    }
    pass.writes(depth, rhi::ResourceUsage::depth_attachment)
        .execute([colours, depth, shape](rhi::PassContext &ctx) {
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
        .execute([=](rhi::PassContext &ctx) {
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

// How many colour attachments beside the D32 depth it takes, which formats, and
// whether the clear value matters (0.75 is not a fast-clear value).
TEST(GpuClearSemantics, DepthClearToOneBesideOneColourAttachment) {
    QUAT_REQUIRE_GPU(g);
    six_attachment_probe(g->device, g->allocator, ProbeShape{.colours = 1});
}

namespace {

// The same question without the render graph: hand-built images, views,
// barriers and VkRenderingInfo, one depth cleared to 1.0 with or without one
// colour attachment beside it, then a copy out. A failure here with the
// colour attachment is the driver's; a pass puts the fault in the graph.
// Clears `depth_vk` to 1.0 with hand-built Vulkan, beside `colour_vk` when
// `with_colour`, and returns its depth bytes (empty on failure).
std::vector<std::uint8_t> raw_depth_clear_readback(quat::test::GpuContext *g, VkImage depth_vk,
                                                   VkImage colour_vk, bool with_colour) {
    const VkDevice vk = g->device.handle();
    const VkDeviceSize bytes = static_cast<VkDeviceSize>(k_extent.width) * k_extent.height * 4;
    auto readback = quat::test::host_readback_buffer(g->allocator, bytes);
    if (!readback) {
        ADD_FAILURE() << readback.error().message;
        return {};
    }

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
        make_view(depth_vk, VK_FORMAT_D32_SFLOAT, VK_IMAGE_ASPECT_DEPTH_BIT);
    const VkImageView colour_view =
        make_view(colour_vk, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_ASPECT_COLOR_BIT);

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
        barrier(cmd, depth_vk, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0,
                VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT |
                    VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT |
                    VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT);
        if (with_colour) {
            barrier(cmd, colour_vk, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                    VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0,
                    VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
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
        barrier(cmd, depth_vk, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT |
                    VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_COPY_BIT,
                VK_ACCESS_2_TRANSFER_READ_BIT);
        VkBufferImageCopy region{};
        region.imageSubresource = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 0, 1};
        region.imageExtent = {k_extent.width, k_extent.height, 1};
        vkCmdCopyImageToBuffer(cmd, depth_vk, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst, 1,
                               &region);
        quat::test::transfer_to_host_barrier(cmd);
    });
    vkDestroyImageView(vk, depth_view, nullptr);
    vkDestroyImageView(vk, colour_view, nullptr);
    if (!done) {
        ADD_FAILURE() << done.error().message;
        return {};
    }
    if (auto inv = readback->invalidate_mapped(); !inv) {
        ADD_FAILURE() << inv.error().message;
        return {};
    }
    std::vector<std::uint8_t> out(static_cast<std::size_t>(bytes));
    std::memcpy(out.data(), readback->mapped(), out.size());
    return out;
}

void raw_vulkan_probe(quat::test::GpuContext *g, bool with_colour, VkImageUsageFlags depth_extra) {
    auto depth_image = g->allocator.create_image(VK_FORMAT_D32_SFLOAT, k_extent,
                                                 VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT |
                                                     VK_IMAGE_USAGE_TRANSFER_SRC_BIT | depth_extra);
    ASSERT_OK(depth_image);
    auto colour_image = g->allocator.create_image(VK_FORMAT_R8G8B8A8_UNORM, k_extent,
                                                  VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                                                      VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    ASSERT_OK(colour_image);
    const std::vector<std::uint8_t> out =
        raw_depth_clear_readback(g, depth_image->handle(), colour_image->handle(), with_colour);
    ASSERT_FALSE(out.empty());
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

namespace {

[[nodiscard]] std::string describe_barrier(const VkImageMemoryBarrier2 &b) {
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
        pass.writes(depth, rhi::ResourceUsage::depth_attachment).execute([](rhi::PassContext &) {});
        (void)graph.add_pass("probe_readback", rhi::PassType::transfer)
            .reads(depth, rhi::ResourceUsage::transfer_src)
            .execute([](rhi::PassContext &) {});
        ASSERT_TRUE(graph.compile().has_value());

        std::string dump;
        for (const char *name : {"probe_gbuffer", "probe_readback"}) {
            for (const VkImageMemoryBarrier2 &b : graph.planned_barriers(name)) {
                dump += std::string(name) + ": " + describe_barrier(b) + "\n";
            }
        }
        std::size_t depth_barriers = 0;
        for (const char *name : {"probe_gbuffer", "probe_readback"}) {
            for (const VkImageMemoryBarrier2 &b : graph.planned_barriers(name)) {
                if ((b.subresourceRange.aspectMask & VK_IMAGE_ASPECT_DEPTH_BIT) == 0)
                    continue;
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

namespace {

struct Placed {
    const char *what;
    VmaAllocationInfo info;
    VkMemoryRequirements2 requirements{};
    VkMemoryDedicatedRequirements dedicated{};
};

[[nodiscard]] std::string describe_placed(const std::vector<Placed> &placed) {
    std::string dump;
    for (const Placed &p : placed) {
        dump += std::string(p.what) + ": memory " +
                std::to_string(reinterpret_cast<std::uintptr_t>(p.info.deviceMemory)) + " offset " +
                std::to_string(p.info.offset) + " size " + std::to_string(p.info.size) + " type " +
                std::to_string(p.info.memoryType) + " | driver requirements: size " +
                std::to_string(p.requirements.memoryRequirements.size) + " alignment " +
                std::to_string(p.requirements.memoryRequirements.alignment) + " typeBits " +
                std::to_string(p.requirements.memoryRequirements.memoryTypeBits) +
                " prefersDedicated " + std::to_string(p.dedicated.prefersDedicatedAllocation) +
                " requiresDedicated " + std::to_string(p.dedicated.requiresDedicatedAllocation) +
                "\n";
    }
    return dump;
}

} // namespace

// Render targets get a VkDeviceMemory of their own (GpuAllocator::create_image),
// in either creation order: a depth image suballocated after colour images read
// back zeros on NVIDIA (L4) although VMA's ranges never overlapped (issue #554),
// so the placement is the contract, and no two images may share memory. The
// driver's own requirements are printed with each placement.
TEST(GpuClearSemantics, AttachmentImagesGetTheirOwnDeviceMemory) {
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
        const auto add_depth = [&] {
            auto d = g->allocator.create_image(r::gbuffer_depth_format, k_extent, depth_usage);
            ASSERT_OK(d);
            images.push_back(std::move(*d));
        };
        if (depth_first)
            add_depth();
        for (std::size_t i = 0; i < 6; ++i) {
            auto c = g->allocator.create_image(r::gbuffer_color_formats[i], k_extent, colour_usage);
            ASSERT_OK(c);
            images.push_back(std::move(*c));
        }
        if (!depth_first)
            add_depth();

        std::vector<Placed> placed;
        for (std::size_t i = 0; i < images.size(); ++i) {
            const bool is_depth = depth_first ? i == 0 : i == images.size() - 1;
            Placed p{};
            p.what = is_depth ? "depth" : "colour";
            vmaGetAllocationInfo(g->allocator.handle(), images[i].allocation(), &p.info);
            p.dedicated.sType = VK_STRUCTURE_TYPE_MEMORY_DEDICATED_REQUIREMENTS;
            p.requirements.sType = VK_STRUCTURE_TYPE_MEMORY_REQUIREMENTS_2;
            p.requirements.pNext = &p.dedicated;
            VkImageMemoryRequirementsInfo2 info{};
            info.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_REQUIREMENTS_INFO_2;
            info.image = images[i].handle();
            vkGetImageMemoryRequirements2(g->device.handle(), &info, &p.requirements);
            p.requirements.pNext = nullptr;
            placed.push_back(p);
        }
        const std::string dump = describe_placed(placed);
        // The evidence for issue #554, once per run: what the driver reports.
        if (!depth_first) {
            std::fprintf(stderr, "[image placement, depth last]\n%s", dump.c_str());
        }
        for (std::size_t i = 0; i < placed.size(); ++i) {
            EXPECT_EQ(placed[i].info.offset, 0U) << placed[i].what << " shares a block\n" << dump;
            for (std::size_t j = i + 1; j < placed.size(); ++j) {
                EXPECT_NE(placed[i].info.deviceMemory, placed[j].info.deviceMemory)
                    << placed[i].what << " and " << placed[j].what << " share memory\n"
                    << dump;
            }
        }
    }
}

// Storage images and volumes get memory of their own too: the froxel, cloud and
// aerial-perspective volumes read back wrong on the L4 beside other images.
TEST(GpuClearSemantics, StorageImagesAndVolumesGetTheirOwnDeviceMemory) {
    QUAT_REQUIRE_GPU(g);
    auto sampled =
        g->allocator.create_image(VK_FORMAT_R8G8B8A8_UNORM, k_extent,
                                  VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    ASSERT_OK(sampled);
    auto storage = g->allocator.create_image(
        VK_FORMAT_R32_SFLOAT, k_extent, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    ASSERT_OK(storage);
    auto volume =
        g->allocator.create_image_3d(VK_FORMAT_R16G16B16A16_SFLOAT, {16, 16, 16},
                                     VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    ASSERT_OK(volume);
    VmaAllocationInfo storage_info{};
    VmaAllocationInfo volume_info{};
    vmaGetAllocationInfo(g->allocator.handle(), storage->allocation(), &storage_info);
    vmaGetAllocationInfo(g->allocator.handle(), volume->allocation(), &volume_info);
    EXPECT_EQ(storage_info.offset, 0U) << "a storage image shares a block";
    EXPECT_EQ(volume_info.offset, 0U) << "a volume shares a block";
    EXPECT_NE(storage_info.deviceMemory, volume_info.deviceMemory);
}

namespace {

// A VMA pool of one block, to put images at chosen offsets of a shared block:
// fillers push the next image's offset to the wanted value.
class SharedBlock {
public:
    explicit SharedBlock(VmaAllocator allocator) : allocator_(allocator) {}
    SharedBlock(const SharedBlock &) = delete;
    SharedBlock &operator=(const SharedBlock &) = delete;
    ~SharedBlock() {
        for (const auto &[image, allocation] : images_) {
            vmaDestroyImage(allocator_, image, allocation);
        }
        for (const VmaAllocation allocation : fillers_)
            vmaFreeMemory(allocator_, allocation);
        if (pool_ != nullptr)
            vmaDestroyPool(allocator_, pool_);
    }

    // The pool uses the memory type `sample` would get.
    [[nodiscard]] bool init(const VkImageCreateInfo &sample) {
        VmaAllocationCreateInfo ac{};
        ac.usage = VMA_MEMORY_USAGE_AUTO;
        if (vmaFindMemoryTypeIndexForImageInfo(allocator_, &sample, &ac, &type_) != VK_SUCCESS) {
            return false;
        }
        VmaPoolCreateInfo pi{};
        pi.memoryTypeIndex = type_;
        pi.blockSize = VkDeviceSize{4} << 20;
        pi.maxBlockCount = 1;
        if (vmaCreatePool(allocator_, &pi, &pool_) != VK_SUCCESS)
            return false;
        alloc_.pool = pool_;
        return true;
    }

    [[nodiscard]] bool filler(VkDeviceSize bytes) {
        VkMemoryRequirements requirements{};
        requirements.size = bytes;
        requirements.alignment = 1;
        requirements.memoryTypeBits = 1U << type_;
        VmaAllocation allocation = nullptr;
        if (vmaAllocateMemory(allocator_, &requirements, &alloc_, &allocation, nullptr) !=
            VK_SUCCESS) {
            return false;
        }
        fillers_.push_back(allocation);
        return true;
    }

    // Creates `ci` in the block; its offset and size land in `info`.
    [[nodiscard]] VkImage image(const VkImageCreateInfo &ci, VmaAllocationInfo &info) {
        VkImage created = VK_NULL_HANDLE;
        VmaAllocation allocation = nullptr;
        if (vmaCreateImage(allocator_, &ci, &alloc_, &created, &allocation, &info) != VK_SUCCESS) {
            return VK_NULL_HANDLE;
        }
        images_.emplace_back(created, allocation);
        return created;
    }

private:
    VmaAllocator allocator_;
    VmaPool pool_ = nullptr;
    std::uint32_t type_ = 0;
    VmaAllocationCreateInfo alloc_{};
    std::vector<std::pair<VkImage, VmaAllocation>> images_;
    std::vector<VmaAllocation> fillers_;
};

[[nodiscard]] VkImageCreateInfo image_info(VkImageType type, VkFormat format, VkExtent3D extent,
                                           VkImageUsageFlags usage) {
    VkImageCreateInfo ci{};
    ci.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ci.imageType = type;
    ci.format = format;
    ci.extent = extent;
    ci.mipLevels = 1;
    ci.arrayLayers = 1;
    ci.samples = VK_SAMPLE_COUNT_1_BIT;
    ci.tiling = VK_IMAGE_TILING_OPTIMAL;
    ci.usage = usage;
    ci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    return ci;
}

// vkCmdClearColorImage to 0.75 of a single-channel float storage image (2D or
// 3D, `extent`), read back; true when every texel holds it.
[[nodiscard]] bool clear_storage_and_check(quat::test::GpuContext *g, VkImage image,
                                           VkExtent3D extent) {
    const VkDeviceSize bytes =
        static_cast<VkDeviceSize>(extent.width) * extent.height * extent.depth * 4;
    auto readback = quat::test::host_readback_buffer(g->allocator, bytes);
    if (!readback)
        return false;
    const VkBuffer dst = readback->handle();
    const auto barrier = [image](VkCommandBuffer cmd, VkImageLayout from, VkImageLayout to,
                                 VkPipelineStageFlags2 src_stage, VkAccessFlags2 src_access,
                                 VkPipelineStageFlags2 dst_stage, VkAccessFlags2 dst_access) {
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
        b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        VkDependencyInfo dep{};
        dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        dep.imageMemoryBarrierCount = 1;
        dep.pImageMemoryBarriers = &b;
        vkCmdPipelineBarrier2(cmd, &dep);
    };
    auto done = quat::test::submit_and_wait(g->device, [&](VkCommandBuffer cmd) {
        barrier(cmd, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_2_NONE,
                0, VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
        const VkClearColorValue value{{k_clear, 0.0F, 0.0F, 0.0F}};
        const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdClearColorImage(cmd, image, VK_IMAGE_LAYOUT_GENERAL, &value, 1, &range);
        barrier(cmd, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
        VkBufferImageCopy region{};
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.imageExtent = extent;
        vkCmdCopyImageToBuffer(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst, 1, &region);
        quat::test::transfer_to_host_barrier(cmd);
    });
    if (!done || !readback->invalidate_mapped())
        return false;
    std::vector<float> texels(static_cast<std::size_t>(bytes / 4));
    std::memcpy(texels.data(), readback->mapped(), static_cast<std::size_t>(bytes));
    for (const float t : texels) {
        if (t != k_clear)
            return false;
    }
    return true;
}

} // namespace

// Diagnostic for #554: images suballocated in one shared VMA block at chosen
// offsets (1 KiB-, 4 KiB- and 64 KiB-aligned), each cleared and read back: a
// depth image beside a colour attachment, a 2D storage image and a 3D storage
// image. Prints pass or fail per image and offset; it asserts only that the
// images landed where intended.
TEST(GpuClearSemantics, SharedBlockImagesAtOneKibFourKibAndSixtyFourKibOffsets) {
    QUAT_REQUIRE_GPU(g);
    namespace r = engine::renderer;
    (void)r::gbuffer_depth_format;
    const VkImageCreateInfo colour_ci =
        image_info(VK_IMAGE_TYPE_2D, VK_FORMAT_R8G8B8A8_UNORM, {32, 32, 1},
                   VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    const VkImageCreateInfo depth_ci =
        image_info(VK_IMAGE_TYPE_2D, VK_FORMAT_D32_SFLOAT, {32, 32, 1},
                   VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    const VkImageCreateInfo storage2d_ci =
        image_info(VK_IMAGE_TYPE_2D, VK_FORMAT_R32_SFLOAT, {32, 32, 1},
                   VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                       VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    const VkImageCreateInfo storage3d_ci =
        image_info(VK_IMAGE_TYPE_3D, VK_FORMAT_R32_SFLOAT, {16, 16, 16},
                   VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                       VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    const VmaAllocator allocator = g->allocator.handle();

    struct Case {
        const char *what;
        VkDeviceSize offset;
    };
    for (const Case c : {Case{"1 KiB-aligned, not 4 KiB", 5120},
                         Case{"4 KiB-aligned, not 64 KiB", 12288}, Case{"64 KiB-aligned", 65536}}) {
        std::string line =
            std::string("[shared block, offset ") + std::to_string(c.offset) + " (" + c.what + ")]";
        {
            SharedBlock block(allocator);
            VmaAllocationInfo colour_info{};
            VmaAllocationInfo depth_info{};
            ASSERT_TRUE(block.init(depth_ci));
            const VkImage colour = block.image(colour_ci, colour_info);
            ASSERT_NE(colour, VK_NULL_HANDLE);
            ASSERT_TRUE(block.filler(c.offset - (colour_info.offset + colour_info.size)));
            const VkImage depth = block.image(depth_ci, depth_info);
            ASSERT_NE(depth, VK_NULL_HANDLE);
            const std::vector<std::uint8_t> out = raw_depth_clear_readback(g, depth, colour, true);
            bool ok = !out.empty();
            for (std::size_t i = 0; ok && i + 4 <= out.size(); i += 4) {
                float d = 0.0F;
                std::memcpy(&d, out.data() + i, 4);
                ok = d == 1.0F;
            }
            line += " depth(at " + std::to_string(depth_info.offset) + "): " + (ok ? "ok" : "BAD");
        }
        for (const bool volume : {false, true}) {
            SharedBlock block(allocator);
            const VkImageCreateInfo &ci = volume ? storage3d_ci : storage2d_ci;
            VmaAllocationInfo info{};
            ASSERT_TRUE(block.init(ci));
            ASSERT_TRUE(block.filler(c.offset));
            const VkImage image = block.image(ci, info);
            ASSERT_NE(image, VK_NULL_HANDLE);
            const bool ok = clear_storage_and_check(g, image, ci.extent);
            line += std::string(volume ? " storage3d" : " storage2d") + "(at " +
                    std::to_string(info.offset) + "): " + (ok ? "ok" : "BAD");
        }
        std::fprintf(stderr, "%s\n", line.c_str());
    }
}
