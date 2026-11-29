// The dithered shadow pipelines on the GPU (R9.4.2): a caster inside the last
// metres of its shadow_distance draws through the cascades' fading bucket
// with the screen-door dither (shadow.slang vertex_dithered /
// fragment_dithered), so it writes about `fade` of the shadow-map texels it
// covers; a caster short of the band writes all of them, one past
// shadow_distance none; and the app's frame number steps the dither mask.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <expected>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/renderer/csm.hpp"
#include "engine/renderer/draw_batching.hpp"
#include "engine/renderer/instance_cull.hpp"
#include "engine/renderer/shadow_pass.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/render_graph.hpp"
#include "render/instance_cull_fixtures.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"
#include "support/render_readback.hpp"

namespace {

using namespace quat::test::cull; // NOLINT(google-build-using-namespace)

constexpr float k_shadow_distance = 40.0F; // fade band: its last 4 m

// Copies cascade 0's depth layer of `map` into a host buffer at the end of
// `graph`.
std::expected<rhi::GpuBuffer, Error> read_layer(quat::test::GpuContext& g,
                                                rhi::RenderGraph& graph, rhi::ResourceHandle map,
                                                std::uint32_t texel_bytes) {
    const VkDeviceSize bytes =
        VkDeviceSize{r::shadow_map_size} * r::shadow_map_size * texel_bytes;
    auto host = quat::test::host_readback_buffer(g.allocator, bytes);
    if (!host) return std::unexpected(host.error());
    const VkBuffer dst = host->handle();
    (void)graph.add_pass("test_shadow_layer", rhi::PassType::transfer)
        .reads(map, rhi::ResourceUsage::transfer_src)
        .execute([=](rhi::PassContext& ctx) {
            VkBufferImageCopy region{};
            region.imageSubresource = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 0, 1};
            region.imageExtent = {r::shadow_map_size, r::shadow_map_size, 1};
            vkCmdCopyImageToBuffer(ctx.cmd(), ctx.resolve(map).image,
                                   VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst, 1, &region);
        });
    return host;
}

// Texels of the layer a caster wrote (depth below the clear value, 1).
std::vector<bool> written_texels(const rhi::GpuBuffer& host, VkFormat format) {
    const std::size_t n = std::size_t{r::shadow_map_size} * r::shadow_map_size;
    std::vector<bool> out(n);
    (void)host.invalidate_mapped();
    const auto* bytes = static_cast<const unsigned char*>(host.mapped());
    for (std::size_t i = 0; i < n; ++i) {
        if (format == VK_FORMAT_D16_UNORM) {
            std::uint16_t d = 0;
            std::memcpy(&d, bytes + i * 2, sizeof(d));
            out[i] = d < 0xFFFFU;
        } else {
            float d = 0.0F;
            std::memcpy(&d, bytes + i * 4, sizeof(d));
            out[i] = d < 1.0F;
        }
    }
    return out;
}

std::size_t count(const std::vector<bool>& texels) {
    std::size_t c = 0;
    for (bool t : texels) c += t ? 1U : 0U;
    return c;
}

TEST(GpuShadowDither, CasterFadeWritesItsShareOfTexels) {
    QUAT_REQUIRE_GPU(g);
    if (!g->device.indirect_caps().first_instance) GTEST_SKIP() << "no drawIndirectFirstInstance";
    auto slab = unit_box(*g, false);
    ASSERT_OK(slab);
    auto grey = occ::upload_grey(*g);
    ASSERT_OK(grey);
    auto shadow = r::ShadowPass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(shadow);
    const VkFormat format = shadow->shared().format();
    const std::uint32_t texel_bytes = format == VK_FORMAT_D16_UNORM ? 2U : 4U;

    // A flat slab ahead of the camera, one instance: its bounding sphere's
    // near edge sits `edge` metres from the camera.
    const occ::Camera cam = occ::look_at(k_eye, k_target, 60.0F, 1.0F, 0.1F, 150.0F);
    const glm::vec3 forward = glm::normalize(k_target - k_eye);
    const glm::vec3 ground_fwd = glm::normalize(glm::vec3(forward.x, 0.0F, forward.z));
    const glm::vec3 half(6.0F, 0.1F, 6.0F);
    // The cull's sphere: the unit box's (half its diagonal) times the
    // largest axis scale (instance_cull.cpp world_sphere).
    const float radius = 0.5F * std::sqrt(3.0F) * 2.0F * std::max(half.x, half.z);
    r::CsmSettings csm = cpu_fit_settings();
    csm.cascade_count = 1; // one layer covers the slab wherever it sits

    const auto render = [&](float edge, std::uint32_t frame)
        -> std::expected<std::vector<bool>, Error> {
        // On the ground straight ahead, its centre edge + radius from the eye.
        const float flat = std::sqrt(std::max(0.0F, (edge + radius) * (edge + radius) -
                                                        k_eye.y * k_eye.y));
        const glm::vec3 centre = glm::vec3(k_eye.x, 0.0F, k_eye.z) + ground_fwd * flat;
        r::InstancedDrawList list;
        list.instances.push_back(r::make_instance_data(
            glm::scale(glm::translate(glm::mat4(1.0F), centre), 2.0F * half)));
        r::InstancedDraw draw;
        draw.mesh = &*slab;
        draw.material = &*grey;
        draw.instance_count = 1;
        draw.shadow_distance = k_shadow_distance;
        list.draws.push_back(draw);

        shadow->set_lod(r::LodSettings{}, 0, 720.0F, frame);
        rhi::TransientImagePool pool(g->device, g->allocator);
        rhi::RenderGraph graph(pool);
        auto out = shadow->add_to_graph(graph, csm_view(cam), csm, nullptr, list);
        if (!out) return std::unexpected(out.error());
        auto host = read_layer(*g, graph, out->shadow_map, texel_bytes);
        if (!host) return std::unexpected(host.error());
        if (auto r = run(*g, graph); !r) return std::unexpected(r.error());
        return written_texels(*host, format);
    };

    // Short of the band: every texel the slab covers.
    auto solid = render(30.0F, 0);
    ASSERT_OK(solid);
    const std::size_t full = count(*solid);
    ASSERT_GT(full, 5000U) << "the slab should cover a good patch of cascade 0";

    // Half-way (fade 0.5) and a quarter of the way (fade 0.25) through the
    // band: about that share of the texels, all inside the solid footprint.
    for (const float share : {0.5F, 0.25F}) {
        const float edge = k_shadow_distance - share * r::shadow_fade_band(k_shadow_distance);
        auto faded = render(edge, 0);
        ASSERT_OK(faded);
        // One CPU-fitted cascade: the slab's footprint has the same texel
        // count wherever it sits inside it.
        const float fraction = static_cast<float>(count(*faded)) / static_cast<float>(full);
        EXPECT_NEAR(fraction, share, 0.1F) << "fade " << share;
    }

    // Past shadow_distance: nothing.
    auto gone = render(k_shadow_distance + 1.0F, 0);
    ASSERT_OK(gone);
    EXPECT_EQ(count(*gone), 0U);

    // The frame number steps the dither: consecutive frames write different
    // texels at the same fade (the TAA-resolved crossfade relies on it).
    const float edge = k_shadow_distance - 0.5F * r::shadow_fade_band(k_shadow_distance);
    auto f0 = render(edge, 0);
    ASSERT_OK(f0);
    auto f1 = render(edge, 1);
    ASSERT_OK(f1);
    std::size_t differ = 0;
    for (std::size_t i = 0; i < f0->size(); ++i) differ += (*f0)[i] != (*f1)[i] ? 1U : 0U;
    EXPECT_GT(differ, count(*f0) / 4) << "frames 0 and 1 dither the same mask";
}

} // namespace
