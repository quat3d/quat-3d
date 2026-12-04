// Decal receivers and emissive decals in the deferred GBuffer (R24.3):
//  - The "not a decal receiver" code (127) in the GBuffer albedo's alpha is
//    written for materials flagged no_decals, is never read as relief depth,
//    and makes DecalPass skip the pixel; every relief code (128..254) and
//    255 (no relief) still takes decals, and the alpha is kept.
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

// The albedo target after DecalPass, its alpha cleared to `code` beforehand
// (as a relief or no-receiver writer would have left it).
[[nodiscard]] std::expected<HostImage, Error> albedo_with_alpha(Renderer& rnd, const r::DecalGpu& d,
                                                               std::uint8_t code) {
    return rnd.render_target(Renderer::Target::albedo, [&](rhi::RenderGraph& graph,
                                                           r::GBufferTargets& gbuffer)
                                                           -> std::expected<void, Error> {
        const rhi::ResourceHandle albedo = gbuffer.albedo;
        (void)graph.add_pass("albedo_alpha", rhi::PassType::graphics)
            .writes(albedo, rhi::ResourceUsage::color_attachment)
            .execute([albedo, code](rhi::PassContext& ctx) {
                VkRenderingAttachmentInfo a{};
                a.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
                a.imageView = ctx.resolve(albedo).view;
                a.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
                a.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
                a.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
                a.clearValue.color = {{0.2F, 0.2F, 0.2F, static_cast<float>(code) / 255.0F}};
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

// The code in the albedo's alpha, pinned both ways: 127 is never read as
// relief and is the only code decals skip; relief codes and "no relief"
// receive them, and the alpha comes back unchanged.
TEST(GpuDecalReceivers, TheAlphaCodeSkipsOnlyTheNoReceiverCode) {
    QUAT_REQUIRE_GPU(g);
    auto rnd = Renderer::create(*g);
    ASSERT_OK(rnd);
    const r::DecalGpu d = decal(box({0, 0, 0}, {6, 1, 6}), look_of(k_paint));
    const glm::uvec2 c = pixel_at(0.1F, 0.1F);
    for (const int code : {127, 128, 129, 190, 253, 254, 255}) {
        SCOPED_TRACE("alpha code " + std::to_string(code));
        auto img = albedo_with_alpha(*rnd, d, static_cast<std::uint8_t>(code));
        ASSERT_OK(img);
        const glm::ivec4 px = img->rgba8(c.x, c.y);
        EXPECT_EQ(px.a, code) << "the alpha is written back unchanged";
        if (code == r::gbuffer_albedo_alpha_no_receiver) {
            EXPECT_EQ(px.r, 51) << "a non-receiver keeps its colour (0.2)";
            EXPECT_EQ(px.g, 51);
        } else {
            EXPECT_EQ(px.r, 255) << "a receiver takes the opaque red decal";
            EXPECT_EQ(px.g, 0);
        }
    }
}

// The same code from the shader's side: the Slang constant is the C++ one,
// and the codec reads 127 as "not a receiver" and "no relief", every code in
// 128..255 as a receiver (a relief depth in 128..254).
TEST(GpuDecalReceivers, TheCodeIsMirroredAndNeverReadAsRelief) {
    QUAT_REQUIRE_GPU(g);
    std::vector<glm::vec4> in;
    for (int code = 0; code <= 255; ++code) {
        in.emplace_back(static_cast<float>(code) / 255.0F, 0.0F, 0.0F, 0.0F);
    }
    auto out = quat::test::parallax::run_probe_entry(*g, "receiver_codec_main", in, in.size(), 1);
    ASSERT_OK(out);
    for (int code = 0; code <= 255; ++code) {
        SCOPED_TRACE("alpha code " + std::to_string(code));
        const glm::vec4 o = (*out)[static_cast<std::size_t>(code)];
        EXPECT_EQ(o.x, code == 127 ? 0.0F : 1.0F) << "is_receiver";
        EXPECT_EQ(o.w, static_cast<float>(r::gbuffer_albedo_alpha_no_receiver))
            << "the Slang constant is the C++ one";
        const bool relief = code >= 128 && code <= 254;
        EXPECT_EQ(o.z > 0.0F, relief) << "relief_depth_decode: 127 and 255 are no relief";
    }
    // What the GBuffer writes (a quarter code above the code) reads back as it.
    const glm::vec4 written = (*out)[0];
    EXPECT_NEAR(written.y, static_cast<float>(r::gbuffer_albedo_alpha_no_receiver) + 0.25F, 1e-3F);
    // A coverage test (>= 0.5) is not the way to read this target's alpha:
    // 127 is the one code below it that a covered pixel can hold, so
    // readers that need coverage use the material target (a < 0.5).
    EXPECT_LT(static_cast<float>(r::gbuffer_albedo_alpha_no_receiver) / 255.0F, 0.5F);
}

// A material flagged no_decals is drawn with the code, and the decal pass
// leaves every GBuffer target of it as the floor was drawn.
TEST(GpuDecalReceivers, NoDecalsMaterialIsDrawnWithTheCodeAndNotPainted) {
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
    EXPECT_EQ(base->albedo.rgba8(c.x, c.y).a, r::gbuffer_albedo_alpha_no_receiver);
    EXPECT_EQ(base_receiver->albedo.rgba8(c.x, c.y).a, 255) << "a receiver: no relief code";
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
