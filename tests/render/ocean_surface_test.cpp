// The FFT ocean's surface draw (R16.1): over an empty scene the water
// covers the view below the horizon and leaves the sky above it, writes
// depth where it draws, stays finite in half-float HDR, and reflects a sun
// low ahead of the camera as a glitter path brighter than the sea beside it.

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/packing.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include "engine/renderer/lighting_pass.hpp"
#include "engine/renderer/mesh_pass.hpp"
#include "engine/renderer/ocean_sim_pass.hpp"
#include "engine/renderer/ocean_surface_pass.hpp"
#include "engine/renderer/velocity.hpp"
#include "engine/rhi/render_graph.hpp"
#include "engine/water/ocean_reference.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/render_readback.hpp"

namespace {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
namespace w = engine::water;

constexpr VkExtent2D k_extent{160, 96};
const glm::vec4 k_sky{0.25F, 0.5F, 1.0F, 1.0F};

struct Frame {
    quat::test::HostImage color;
};

// One frame: clear HDR to the sky colour and depth to the far plane, then
// the ocean, looking along +z from 6 m with the sun low ahead.
std::expected<Frame, engine::core::Error> render(quat::test::GpuContext& g, bool depth_readback,
                                                bool velocity_readback = false) {
    auto sim = r::OceanSimPass::create(g.device, g.allocator, g.cache, g.shader_dir);
    if (!sim) return std::unexpected(sim.error());
    auto surface = r::OceanSurfacePass::create(g.device, g.allocator, g.cache, g.transfer, g.shader_dir);
    if (!surface) return std::unexpected(surface.error());
    rhi::TransientImagePool pool(g.device, g.allocator);
    rhi::RenderGraph graph(pool);
    const rhi::ResourceHandle hdr = graph.create_transient_image(
        "hdr", r::hdr_color_format, k_extent,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    const rhi::ResourceHandle velocity = graph.create_transient_image(
        "velocity", r::velocity_format, k_extent,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    const rhi::ResourceHandle depth = graph.create_transient_image(
        "depth", r::gbuffer_depth_format, k_extent,
        VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
            VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    (void)graph.add_pass("clear", rhi::PassType::transfer)
        .writes(hdr, rhi::ResourceUsage::transfer_dst)
        .writes(velocity, rhi::ResourceUsage::transfer_dst)
        .writes(depth, rhi::ResourceUsage::transfer_dst)
        .execute([hdr, velocity, depth](rhi::PassContext& ctx) {
            const VkClearColorValue c{{k_sky.r, k_sky.g, k_sky.b, k_sky.a}};
            const VkImageSubresourceRange cr{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            vkCmdClearColorImage(ctx.cmd(), ctx.resolve(hdr).image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &c, 1, &cr);
            const VkClearColorValue zero{{0.0F, 0.0F, 0.0F, 0.0F}};
            vkCmdClearColorImage(ctx.cmd(), ctx.resolve(velocity).image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zero,
                                 1, &cr);
            const VkClearDepthStencilValue d{1.0F, 0};
            const VkImageSubresourceRange dr{VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
            vkCmdClearDepthStencilImage(ctx.cmd(), ctx.resolve(depth).image,
                                        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &d, 1, &dr);
        });

    r::OceanSimInputs si;
    si.surface.spectrum.wind_speed = 8.0F;
    auto out = sim->add_to_graph(graph, si);
    if (!out) return std::unexpected(out.error());

    const glm::dvec3 eye(3.0, 6.0, -2.0);
    const glm::mat4 view = glm::lookAt(glm::vec3(eye), glm::vec3(eye) + glm::vec3(0.0F, -0.05F, 1.0F),
                                       glm::vec3(0.0F, 1.0F, 0.0F));
    glm::mat4 proj = glm::perspective(glm::radians(60.0F),
                                      static_cast<float>(k_extent.width) / static_cast<float>(k_extent.height),
                                      0.1F, 20000.0F);
    proj[1][1] *= -1.0F; // Vulkan clip space: y points down (as scene::camera_matrices)
    r::OceanSurfaceInputs in;
    in.sim = &*out;
    in.eye = eye;
    in.wave_extent_m = 3.0F * w::significant_height(si.surface.spectrum);
    in.view_proj = proj * view;
    // Last frame the camera stood 0.5 m toward -x (looking along +z, screen
    // right is -x): it moved left since, so the water moves right on screen.
    in.motion.prev_view_proj = proj * glm::lookAt(glm::vec3(eye) - glm::vec3(0.5F, 0.0F, 0.0F),
                                                  glm::vec3(eye) - glm::vec3(0.5F, 0.0F, 0.0F) +
                                                      glm::vec3(0.0F, -0.05F, 1.0F),
                                                  glm::vec3(0.0F, 1.0F, 0.0F));
    in.light.direction = glm::vec4(glm::normalize(glm::vec3(0.0F, 0.15F, 1.0F)), 0.0F);
    in.light.color = glm::vec4(1.0F, 0.9F, 0.8F, 4.0F);
    in.light.ambient = glm::vec4(0.2F, 0.3F, 0.4F, 0.0F);
    in.lod.view_distance_m = 8000.0F;
    if (auto ok = surface->add_to_graph(graph, hdr, velocity, depth, k_extent, in); !ok) {
        return std::unexpected(ok.error());
    }
    Frame f;
    if (!depth_readback) {
        auto px = velocity_readback ? quat::test::render_to_host(g, graph, velocity, k_extent, 4)
                                    : quat::test::render_to_host(g, graph, hdr, k_extent, 8);
        if (!px) return std::unexpected(px.error());
        f.color = std::move(*px);
        return f;
    }
    // Depth: the same copy with the depth aspect.
    const VkDeviceSize size = VkDeviceSize{k_extent.width} * k_extent.height * 4;
    auto readback = quat::test::host_readback_buffer(g.allocator, size);
    if (!readback) return std::unexpected(readback.error());
    const VkBuffer dst = readback->handle();
    (void)graph.add_pass("depth_readback", rhi::PassType::transfer)
        .reads(depth, rhi::ResourceUsage::transfer_src)
        .execute([=](rhi::PassContext& ctx) {
            VkBufferImageCopy region{};
            region.imageSubresource = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 0, 1};
            region.imageExtent = {k_extent.width, k_extent.height, 1};
            vkCmdCopyImageToBuffer(ctx.cmd(), ctx.resolve(depth).image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                                   dst, 1, &region);
        });
    if (auto c = graph.compile(); !c) return std::unexpected(c.error());
    auto done = quat::test::submit_and_wait(g.device, [&](VkCommandBuffer cmd) {
        graph.execute(cmd);
        quat::test::transfer_to_host_barrier(cmd);
    });
    if (!done) return std::unexpected(done.error());
    if (auto inv = readback->invalidate_mapped(); !inv) return std::unexpected(inv.error());
    f.color.extent = k_extent;
    f.color.bytes_per_pixel = 4;
    f.color.bytes.resize(static_cast<std::size_t>(size));
    std::memcpy(f.color.bytes.data(), readback->mapped(), f.color.bytes.size());
    return f;
}

} // namespace

TEST(OceanSurfaceLayout, UvOffsetMatchesTheSimTexelGrid) {
    // uv = xz / patch + 0.5 / N, wrapped: texel centre i lies at xz = i * patch / N.
    const glm::vec2 o = r::ocean_uv_offset(glm::dvec2(1000.0 + 3.0 * 500.0 / 256.0, 0.0), 500.0F, 256);
    EXPECT_NEAR(o.x, std::fmod(1000.0 / 500.0 + 3.5 / 256.0, 1.0), 1e-6);
    EXPECT_NEAR(o.y, 0.5F / 256.0F, 1e-7F);
    // The eye-relative matrix maps p - eye where the world one maps p.
    const glm::mat4 vp = glm::perspective(1.0F, 1.5F, 0.1F, 100.0F) *
                         glm::lookAt(glm::vec3(5, 2, 1), glm::vec3(6, 2, 3), glm::vec3(0, 1, 0));
    const glm::mat4 rel = r::eye_relative_view_proj(vp, glm::dvec3(5, 2, 1));
    const glm::vec4 a = vp * glm::vec4(7.0F, 1.0F, 9.0F, 1.0F);
    const glm::vec4 b = rel * glm::vec4(2.0F, -1.0F, 8.0F, 1.0F);
    for (int i = 0; i < 4; ++i) EXPECT_NEAR(a[i], b[i], 1e-4F);
}

TEST(GpuOceanSurface, WaterBelowTheHorizonSkyAbove) {
    QUAT_REQUIRE_GPU(g);
    auto colour = render(*g, false);
    ASSERT_OK(colour);
    auto depth = render(*g, true);
    ASSERT_OK(depth);
    const auto depth_at = [&](std::uint32_t x, std::uint32_t y) {
        float d = 0.0F;
        std::memcpy(&d, depth->color.at(x, y), sizeof(d));
        return d;
    };
    // The camera looks slightly down: the horizon sits a little above the
    // centre. Top rows are sky, bottom rows water.
    for (std::uint32_t x = 0; x < k_extent.width; x += 8) {
        EXPECT_EQ(colour->color.rgba16f(x, 2), k_sky) << x;
        EXPECT_EQ(depth_at(x, 2), 1.0F);
        const glm::vec4 sea = colour->color.rgba16f(x, k_extent.height - 3);
        EXPECT_NE(sea, k_sky) << x;
        EXPECT_LT(depth_at(x, k_extent.height - 3), 1.0F);
    }
    float glitter = 0.0F;
    float beside = 0.0F;
    for (std::uint32_t y = 0; y < k_extent.height; ++y) {
        for (std::uint32_t x = 0; x < k_extent.width; ++x) {
            const glm::vec4 c = colour->color.rgba16f(x, y);
            for (int i = 0; i < 3; ++i) {
                ASSERT_TRUE(std::isfinite(c[i])) << x << ", " << y;
                ASSERT_LT(c[i], 65504.0F);
                ASSERT_GE(c[i], 0.0F);
            }
            if (depth_at(x, y) >= 1.0F) continue;
            const float lum = c.r + c.g + c.b;
            const std::uint32_t dx = x > k_extent.width / 2 ? x - k_extent.width / 2 : k_extent.width / 2 - x;
            if (dx < 8) glitter = std::max(glitter, lum);
            if (dx > k_extent.width / 3) beside = std::max(beside, lum);
        }
    }
    // The sun ahead lays a glitter path down the middle of the view.
    EXPECT_GT(glitter, 2.0F * beside);

    // The camera moved left since last frame: the water's surface points
    // moved right on screen (velocity = uv now - uv before > 0); the sky's
    // cleared velocity is untouched.
    auto motion = render(*g, false, true);
    ASSERT_OK(motion);
    const auto vel = [&](std::uint32_t x, std::uint32_t y) {
        std::uint16_t h[2];
        std::memcpy(h, motion->color.at(x, y), sizeof(h));
        return glm::vec2(glm::unpackHalf1x16(h[0]), glm::unpackHalf1x16(h[1]));
    };
    EXPECT_EQ(vel(k_extent.width / 2, 2), glm::vec2(0.0F));
    EXPECT_GT(vel(k_extent.width / 2, k_extent.height - 3).x, 1e-3F);
    EXPECT_NEAR(vel(k_extent.width / 2, k_extent.height - 3).y, 0.0F, 2e-3F);
}
