// Decal receivers and emissive decals in the deferred GBuffer (R24.3):
//  - The no-decals bit of the shading-model target's alpha byte
//    (lib/shading_model.slang) is written for materials flagged no_decals and
//    makes DecalPass skip the pixel; every other byte (model bits included)
//    still takes decals; the relief depth in the albedo's alpha is untouched.
//  - The emissive channel adds light to the GBuffer's emissive target,
//    weighted by the opacity, only inside the box, only on receivers, and
//    leaves the target's alpha (diffuse transmission) alone.
// The floor is drawn by the real MeshPass (decal_gpu_scene.hpp).

#include <array>
#include <cmath>
#include <cstdint>
#include <expected>
#include <span>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/asset/material_params.hpp"
#include "engine/renderer/decal.hpp"
#include "engine/renderer/mesh_pass.hpp"
#include "render/decal_gpu_scene.hpp"
#include "render/parallax_probe.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/render_readback.hpp"

namespace {

using namespace quat::test::decal_scene;

[[nodiscard]] r::DecalGpu decal(const glm::mat4& world, const r::DecalLook& look) {
    auto d = r::make_decal_gpu(world, look);
    EXPECT_TRUE(d.has_value());
    return d.value_or(r::DecalGpu{});
}

[[nodiscard]] r::DecalLook look_of(std::uint32_t channels, float opacity = 1.0F) {
    r::DecalLook look;
    look.color = {1.0F, 0.0F, 0.0F, opacity};
    look.channels = channels;
    look.roughness = 0.1F;
    look.edge_fade = 0.0F;
    return look;
}

constexpr std::uint32_t k_paint = r::decal_channel_albedo | r::decal_channel_roughness;

// The albedo target after DecalPass, the shading-model target's alpha byte
// cleared to `byte` beforehand (as a foliage or no-decals writer would have
// left it).
[[nodiscard]] std::expected<HostImage, Error> albedo_with_shading_byte(Renderer& rnd,
                                                                      const r::DecalGpu& d,
                                                                      std::uint8_t byte) {
    return rnd.render_target(Renderer::Target::albedo, [&](rhi::RenderGraph& graph,
                                                           r::GBufferTargets& gbuffer)
                                                           -> std::expected<void, Error> {
        const rhi::ResourceHandle shading = gbuffer.clearcoat;
        (void)graph.add_pass("shading_byte", rhi::PassType::graphics)
            .writes(shading, rhi::ResourceUsage::color_attachment)
            .execute([shading, byte](rhi::PassContext& ctx) {
                VkRenderingAttachmentInfo a{};
                a.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
                a.imageView = ctx.resolve(shading).view;
                a.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
                a.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
                a.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
                a.clearValue.color = {{0.0F, 0.0F, 0.0F, static_cast<float>(byte) / 255.0F}};
                VkRenderingInfo info{};
                info.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
                info.renderArea = {{0, 0}, k_extent};
                info.layerCount = 1;
                info.colorAttachmentCount = 1;
                info.pColorAttachments = &a;
                vkCmdBeginRendering(ctx.cmd(), &info);
                vkCmdEndRendering(ctx.cmd());
            });
        const r::DecalPassInputs in{.decals = std::span(&d, 1),
                                    .textures = {},
                                    .view_proj = top_down(),
                                    .inv_view_proj = glm::inverse(top_down()),
                                    .camera = {0.0F, 50.0F, 0.0F},
                                    .extent = k_extent};
        auto declared = rnd.decal_pass().add_to_graph(graph, gbuffer, in);
        if (!declared) return std::unexpected(declared.error());
        return {};
    });
}

} // namespace

// The shading-model byte, pinned both ways: only the no-decals bit (4) makes
// DecalPass skip a pixel, whatever the model bits say; the albedo's alpha (the
// relief depth) is left as it was.
TEST(GpuDecalReceivers, OnlyTheNoDecalsBitSkipsAPixel) {
    QUAT_REQUIRE_GPU(g);
    auto rnd = Renderer::create(*g);
    ASSERT_OK(rnd);
    const r::DecalGpu d = decal(box({0, 0, 0}, {6, 1, 6}), look_of(k_paint));
    const glm::uvec2 c = pixel_at(0.1F, 0.1F);
    for (int byte = 0; byte < 8; ++byte) {
        SCOPED_TRACE("shading byte " + std::to_string(byte));
        auto img = albedo_with_shading_byte(*rnd, d, static_cast<std::uint8_t>(byte));
        ASSERT_OK(img);
        const glm::ivec4 px = img->rgba8(c.x, c.y);
        EXPECT_EQ(px.a, 255) << "the relief code is untouched";
        if ((byte & r::gbuffer_shading_no_decals) != 0) {
            // 0.3 x 255 = 76.5: either rounding (the drivers differ).
            EXPECT_NEAR(px.r, 76.5, 0.6) << "a non-receiver keeps the floor's colour (0.3)";
            EXPECT_NEAR(px.g, 76.5, 0.6);
        } else {
            EXPECT_EQ(px.r, 255) << "a receiver takes the opaque red decal";
            EXPECT_EQ(px.g, 0);
        }
    }
}

// The same byte from the shader's side: the Slang constants are the C++
// ones, and every byte decodes to its model bits and receiver flag, also when
// the float is a quarter code above the byte (what the GBuffer writes) or
// stored by either neighbouring rounding.
TEST(GpuDecalReceivers, TheShadingByteCodecIsExactAndMirrored) {
    QUAT_REQUIRE_GPU(g);
    std::vector<glm::vec4> in;
    for (int byte = 0; byte < 256; ++byte) {
        in.emplace_back(static_cast<float>(byte) / 255.0F, 0.0F, 0.0F, 0.0F);
        in.emplace_back((static_cast<float>(byte) + 0.25F) / 255.0F, 0.0F, 0.0F, 0.0F);
    }
    for (int model = 0; model < 2; ++model) {
        for (int no_decals = 0; no_decals < 2; ++no_decals) {
            in.emplace_back(0.0F, static_cast<float>(model), static_cast<float>(no_decals), 0.0F);
        }
    }
    auto out = quat::test::parallax::run_probe_entry(*g, "shading_codec_main", in, in.size(), 2);
    ASSERT_OK(out);
    for (std::size_t i = 0; i < 512; ++i) {
        const int byte = static_cast<int>(i / 2);
        SCOPED_TRACE("byte " + std::to_string(byte) + (i % 2 != 0 ? " + 0.25" : ""));
        const glm::vec4 o = (*out)[i * 2];
        EXPECT_EQ(o.z, static_cast<float>(byte)) << "exact byte decode";
        EXPECT_EQ(o.x, static_cast<float>(byte & r::gbuffer_shading_model_mask));
        EXPECT_EQ(o.y, (byte & r::gbuffer_shading_no_decals) != 0 ? 0.0F : 1.0F);
    }
    EXPECT_EQ((*out)[1].x, static_cast<float>(r::gbuffer_shading_model_mask));
    EXPECT_EQ((*out)[1].y, static_cast<float>(r::gbuffer_shading_no_decals));
    // Encoding: the byte, a quarter code above it.
    std::size_t item = 512;
    for (int model = 0; model < 2; ++model) {
        for (int no_decals = 0; no_decals < 2; ++no_decals, ++item) {
            const int byte = model | (no_decals != 0 ? r::gbuffer_shading_no_decals : 0);
            EXPECT_NEAR((*out)[item * 2].w, static_cast<float>(byte) + 0.25F, 1e-3F);
        }
    }
}

// A material flagged no_decals is drawn with the bit, and the decal pass
// leaves every GBuffer target of it as the floor was drawn.
TEST(GpuDecalReceivers, NoDecalsMaterialIsDrawnWithTheBitAndNotPainted) {
    QUAT_REQUIRE_GPU(g);
    auto skipping = Renderer::create(*g, {0.0F, 1.0F, 0.0F}, asset::material_no_decals);
    auto receiving = Renderer::create(*g);
    ASSERT_OK(skipping);
    ASSERT_OK(receiving);
    r::DecalLook look = look_of(k_paint | r::decal_channel_normal | r::decal_channel_emissive);
    look.emissive = {1.0F, 1.0F, 1.0F};
    const r::DecalGpu d = decal(box({0, 0, 0}, {6, 1, 6}), look);
    auto base = skipping->render({});
    auto skipped = skipping->render(std::span(&d, 1));
    auto base_receiver = receiving->render({});
    auto painted = receiving->render(std::span(&d, 1));
    ASSERT_OK(base);
    ASSERT_OK(skipped);
    ASSERT_OK(base_receiver);
    ASSERT_OK(painted);
    const glm::uvec2 c = pixel_at(0.1F, 0.1F);
    EXPECT_EQ(base->shading.rgba8(c.x, c.y).a, r::gbuffer_shading_no_decals);
    EXPECT_EQ(base_receiver->shading.rgba8(c.x, c.y).a, 0) << "a receiver: standard model";
    EXPECT_EQ(base->albedo.rgba8(c.x, c.y).a, 255) << "the relief code is untouched";
    for (std::uint32_t y = 0; y < 64; ++y) {
        for (std::uint32_t x = 0; x < 64; ++x) {
            ASSERT_TRUE(same_pixel(base->albedo, skipped->albedo, x, y)) << x << "," << y;
            ASSERT_TRUE(same_pixel(base->material, skipped->material, x, y)) << x << "," << y;
            ASSERT_TRUE(same_pixel(base->normal, skipped->normal, x, y)) << x << "," << y;
            ASSERT_TRUE(same_pixel(base->emissive, skipped->emissive, x, y)) << x << "," << y;
        }
    }
    EXPECT_FALSE(same_pixel(base_receiver->albedo, painted->albedo, c.x, c.y));
    EXPECT_FALSE(same_pixel(base_receiver->emissive, painted->emissive, c.x, c.y));
}

// The emissive channel adds its radiance x opacity inside the box, on top of
// the surface's own emission, and changes nothing else.
TEST(GpuDecalReceivers, EmissiveDecalAddsLightInsideItsBoxOnly) {
    QUAT_REQUIRE_GPU(g);
    const glm::vec3 own(0.25F, 0.125F, 0.0625F); // the floor's emission (exact in half floats)
    auto rnd = Renderer::create(*g, {0.0F, 1.0F, 0.0F}, 0, own);
    ASSERT_OK(rnd);
    r::DecalLook look = look_of(r::decal_channel_emissive, 0.5F);
    look.emissive = {4.0F, 2.0F, 1.0F};
    const r::DecalGpu d = decal(box({-2, 0, 0}, {4, 1, 4}), look); // x in [-4, 0]
    auto base = rnd->render({});
    auto out = rnd->render(std::span(&d, 1));
    ASSERT_OK(base);
    ASSERT_OK(out);
    int inside = 0;
    int outside = 0;
    for (std::uint32_t y = 0; y < 64; ++y) {
        for (std::uint32_t x = 0; x < 64; ++x) {
            const glm::vec4 b = base->emission(x, y);
            const glm::vec4 e = out->emission(x, y);
            EXPECT_EQ(e.a, b.a) << "the diffuse transmission is kept: " << x << "," << y;
            // Only the emissive channel: no other target changes.
            EXPECT_TRUE(same_pixel(base->albedo, out->albedo, x, y));
            EXPECT_TRUE(same_pixel(base->material, out->material, x, y));
            EXPECT_TRUE(same_pixel(base->normal, out->normal, x, y));
            const glm::vec2 xz = floor_xz(x, y);
            const bool in_box = std::abs(xz.x + 2.0F) < 1.75F && std::abs(xz.y) < 1.75F;
            const bool out_of_box = std::abs(xz.x + 2.0F) > 2.25F || std::abs(xz.y) > 2.25F;
            if (in_box) {
                ++inside;
                const glm::vec3 want = own + 0.5F * glm::vec3(4.0F, 2.0F, 1.0F);
                EXPECT_NEAR(e.x, want.x, 2e-3F) << x << "," << y;
                EXPECT_NEAR(e.y, want.y, 2e-3F) << x << "," << y;
                EXPECT_NEAR(e.z, want.z, 2e-3F) << x << "," << y;
            } else if (out_of_box) {
                ++outside;
                EXPECT_EQ(e, b) << x << "," << y;
            }
        }
    }
    EXPECT_GT(inside, 100);
    EXPECT_GT(outside, 2000);
}

// Without the channel a decal with an emissive radiance adds nothing.
TEST(GpuDecalReceivers, EmissiveRadianceNeedsTheChannel) {
    QUAT_REQUIRE_GPU(g);
    auto rnd = Renderer::create(*g);
    ASSERT_OK(rnd);
    r::DecalLook look = look_of(k_paint);
    look.emissive = {4.0F, 2.0F, 1.0F};
    const r::DecalGpu d = decal(box({0, 0, 0}, {6, 1, 6}), look);
    auto base = rnd->render({});
    auto out = rnd->render(std::span(&d, 1));
    ASSERT_OK(base);
    ASSERT_OK(out);
    for (std::uint32_t y = 0; y < 64; ++y) {
        for (std::uint32_t x = 0; x < 64; ++x) {
            ASSERT_TRUE(same_pixel(base->emissive, out->emissive, x, y)) << x << "," << y;
        }
    }
}
