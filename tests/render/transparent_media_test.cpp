// The frame's participating media on the transparent pass (R27.4): blended
// surfaces take L T + S in front of them; glass takes the media only on
// the light it sends itself (the refracted background is already hazed, so
// the in-scattering it adds is weighted by what the glass does not
// transmit); and media of their own never replace the glass's IBL.

#include <cmath>
#include <cstdint>
#include <expected>
#include <optional>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/asset/material_asset.hpp"
#include "engine/renderer/ibl_pass.hpp"
#include "engine/renderer/lighting_pass.hpp"
#include "engine/renderer/mesh_pass.hpp"
#include "engine/renderer/transparent_pass.hpp"
#include "engine/rhi/render_graph.hpp"
#include "engine/scene/gltf_loader.hpp"
#include "engine/scene/primitives.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/media_volume.hpp"
#include "support/render_readback.hpp"

namespace {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
namespace asset = engine::asset;

constexpr VkExtent2D k_extent{64, 64};
constexpr float      k_distance = 50.0F; // past the AP volume's first slice

struct Rig {
    std::optional<r::TransparentPass>  pass;
    std::optional<asset::MeshAsset>    panel;
    std::optional<quat::test::ConstantMediaVolume> media;
    glm::mat4                          view_proj{1.0F};
    glm::vec3                          eye{0.0F};
    r::DirectionalLightParams          light{};
};

[[nodiscard]] std::expected<Rig, engine::core::Error> make_rig(quat::test::GpuContext& g) {
    Rig rig;
    auto pass = r::TransparentPass::create(g.device, g.allocator, g.cache, g.transfer, g.shader_dir);
    if (!pass) return std::unexpected(pass.error());
    rig.pass.emplace(std::move(*pass));
    auto panel = engine::scene::upload_mesh(
        engine::scene::make_box_data(glm::vec3(30.0F, 30.0F, 0.05F)), g.allocator, g.transfer);
    if (!panel) return std::unexpected(panel.error());
    rig.panel.emplace(std::move(*panel));
    auto media = quat::test::ConstantMediaVolume::create(g);
    if (!media) return std::unexpected(media.error());
    rig.media.emplace(std::move(*media));
    glm::mat4 proj = glm::perspective(glm::radians(45.0F), 1.0F, 0.5F, 500.0F);
    proj[1][1] *= -1.0F;
    rig.view_proj = proj * glm::lookAt(rig.eye, glm::vec3(0.0F, 0.0F, -1.0F), glm::vec3(0, 1, 0));
    rig.light.direction = {0.0F, 0.0F, -1.0F, 0.0F}; // lights the panel's camera side
    rig.light.color = {1.0F, 1.0F, 1.0F, 2.0F};
    rig.light.ambient = {0.2F, 0.2F, 0.2F, 0.0F};
    return rig;
}

// The aerial perspective drawn in front of the panel: none, a constant
// (rgb S, a T), or S growing with the screen's x (rgb S at the right edge).
struct Media {
    glm::vec4 value{0.0F};
    bool      ramp = false;
};

// Draws the panel (material `mat`) over black with `media` in front of it
// and returns the pixel `px` (the centre by default). `pre_exposure` is the
// HDR's (R22.2.1), which the pass also takes.
[[nodiscard]] std::expected<glm::vec3, engine::core::Error>
draw(quat::test::GpuContext& g, Rig& rig, const asset::MaterialAsset& mat,
     std::optional<Media> media_value, r::IblViewSet ibl = {}, glm::uvec2 px = {32, 32},
     float pre_exposure = 1.0F) {
    rhi::TransientImagePool pool(g.device, g.allocator);
    rhi::RenderGraph graph(pool);
    const rhi::ResourceHandle hdr = graph.create_transient_image(
        "hdr", r::hdr_color_format, k_extent,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
            VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    const rhi::ResourceHandle depth = graph.create_transient_image(
        "depth", r::gbuffer_depth_format, k_extent,
        VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
            VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    (void)graph.add_pass("clear", rhi::PassType::transfer)
        .writes(hdr, rhi::ResourceUsage::transfer_dst)
        .writes(depth, rhi::ResourceUsage::transfer_dst)
        .execute([=](rhi::PassContext& ctx) {
            const VkClearColorValue black{{0.0F, 0.0F, 0.0F, 1.0F}};
            const VkImageSubresourceRange color{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            vkCmdClearColorImage(ctx.cmd(), ctx.resolve(hdr).image,
                                 VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &color);
            const VkClearDepthStencilValue d{1.0F, 0};
            const VkImageSubresourceRange range{VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
            vkCmdClearDepthStencilImage(ctx.cmd(), ctx.resolve(depth).image,
                                        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &d, 1, &range);
        });
    r::FrameMedia media{};
    if (media_value) {
        media = media_value->ramp
                    ? rig.media->add_column_ramp(graph, glm::vec3(media_value->value),
                                                 media_value->value.a)
                    : rig.media->add(graph, media_value->value);
    }
    const r::DrawItem item{&*rig.panel, &mat,
                           glm::translate(glm::mat4(1.0F), glm::vec3(0.0F, 0.0F, -k_distance))};
    if (auto ok = rig.pass->add_to_graph(graph, hdr, depth, k_extent, rig.view_proj, rig.light,
                                         rig.eye, {&item, 1}, ibl, {}, pre_exposure, media);
        !ok) {
        return std::unexpected(ok.error());
    }
    auto img = quat::test::render_to_host(g, graph, hdr, k_extent, 8);
    if (!img) return std::unexpected(img.error());
    return glm::vec3(img->rgba16f(px.x, px.y));
}

[[nodiscard]] std::expected<asset::MaterialAsset, engine::core::Error>
material(quat::test::GpuContext& g, bool glass) {
    asset::PbrMaterialParams p;
    p.base_color_factor = {0.8F, 0.6F, 0.3F, 0.5F};
    p.roughness_factor = 0.6F;
    p.metallic_factor = 0.0F; // a dielectric (glTF's default is metallic)
    p.flags = glass ? asset::material_transmission : asset::material_blend;
    if (glass) {
        p.base_color_factor.a = 1.0F;
        p.transmission_factor = 0.6F;
        p.ior = 1.5F;
    }
    return asset::upload_material(p, asset::MaterialTextures{}, g.allocator, g.transfer);
}

} // namespace

// Blended: the panel's own light is dimmed by T, and S arrives weighted by
// its coverage, the two composing as L T + S. The panel is a thin box drawn
// two-sided: its back and front faces (alpha 0.5 each) cover 1 - 0.5^2.
TEST(GpuTransparentMedia, BlendedSurfacesTakeTheMediaInFront) {
    QUAT_REQUIRE_GPU(g);
    auto rig = make_rig(*g);
    ASSERT_OK(rig);
    auto mat = material(*g, false);
    ASSERT_OK(mat);
    const glm::vec3 s(0.05F, 0.1F, 0.2F);
    const float t = 0.5F;
    auto plain = draw(*g, *rig, *mat, std::nullopt);
    ASSERT_OK(plain);
    auto dimmed = draw(*g, *rig, *mat, Media{glm::vec4(0.0F, 0.0F, 0.0F, t)});
    ASSERT_OK(dimmed);
    auto hazed = draw(*g, *rig, *mat, Media{glm::vec4(s, 1.0F)});
    ASSERT_OK(hazed);
    auto both = draw(*g, *rig, *mat, Media{glm::vec4(s, t)});
    ASSERT_OK(both);
    const glm::vec3 l = *plain;
    ASSERT_GT(l.r, 0.02F);
    const float cover = 1.0F - 0.5F * 0.5F;
    for (int k = 0; k < 3; ++k) {
        EXPECT_NEAR((*dimmed)[k], l[k] * t, 0.01F * l[k] + 1e-3F) << k;
        EXPECT_NEAR((*hazed)[k] - l[k], cover * s[k], 0.01F * s[k] + 1e-3F) << k;
        EXPECT_NEAR((*both)[k], l[k] * t + cover * s[k], 0.01F * (*both)[k] + 1e-3F) << k;
    }
}

// Glass: the transmitted part (here the black background) carries the media
// already; what the glass adds is its own light x T plus S x the fraction
// it does not transmit, 1 - (1 - F) x transmission.
TEST(GpuTransparentMedia, GlassHazesOnlyItsOwnLight) {
    QUAT_REQUIRE_GPU(g);
    auto rig = make_rig(*g);
    ASSERT_OK(rig);
    auto mat = material(*g, true);
    ASSERT_OK(mat);
    const glm::vec3 s(0.2F, 0.2F, 0.2F);
    auto plain = draw(*g, *rig, *mat, std::nullopt);
    ASSERT_OK(plain);
    auto hazed = draw(*g, *rig, *mat, Media{glm::vec4(s, 1.0F)});
    ASSERT_OK(hazed);
    const float added = (*hazed).g - (*plain).g;
    // F at normal incidence for ior 1.5 is 0.04 (rough: a little more);
    // transmission 0.6 leaves 1 - 0.96 x 0.6 ~ 0.42 of the in-scattering.
    EXPECT_GT(added, 0.35F * s.g);
    EXPECT_LT(added, 0.55F * s.g);
}

// The glass's diffuse IBL is the pass's own `ibl` argument: frames without
// media (FrameMedia{}) must not replace it with the media's stand-in cube.
TEST(GpuTransparentMedia, GlassKeepsItsIblWithoutMedia) {
    QUAT_REQUIRE_GPU(g);
    auto rig = make_rig(*g);
    ASSERT_OK(rig);
    auto mat = material(*g, true);
    ASSERT_OK(mat);
    auto baker = r::IblBaker::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(baker);
    auto maps = baker->bake(glm::normalize(glm::vec3(0.3F, 1.0F, 0.3F)));
    ASSERT_OK(maps);
    auto lit = draw(*g, *rig, *mat, std::nullopt, maps->views());
    ASSERT_OK(lit);
    auto unlit = draw(*g, *rig, *mat, std::nullopt);
    ASSERT_OK(unlit);
    // The sky's irradiance reaches the glass's diffuse and reflection terms.
    EXPECT_GT((*lit).b, (*unlit).b + 0.01F);
}

// Each surface takes the media of its own screen position (round-3 review):
// with the haze growing across the screen, a blended panel's pixel at x
// takes S(u) at its own u = (x + 0.5) / width, also with a pre-exposure that
// is not 1 (the pass's push constants carry it, not the render extent).
TEST(GpuTransparentMedia, SurfacesTakeTheMediaOfTheirOwnScreenPosition) {
    QUAT_REQUIRE_GPU(g);
    auto rig = make_rig(*g);
    ASSERT_OK(rig);
    auto mat = material(*g, false);
    ASSERT_OK(mat);
    const glm::vec3 s_max(0.4F, 0.4F, 0.4F);
    const float cover = 1.0F - 0.5F * 0.5F;
    for (const float pre : {1.0F, 0.37F}) {
        for (const std::uint32_t x : {8U, 56U}) {
            auto plain = draw(*g, *rig, *mat, std::nullopt, {}, {x, 32}, pre);
            ASSERT_OK(plain);
            auto hazed =
                draw(*g, *rig, *mat, Media{glm::vec4(s_max, 1.0F), true}, {}, {x, 32}, pre);
            ASSERT_OK(hazed);
            const float u = (static_cast<float>(x) + 0.5F) / static_cast<float>(k_extent.width);
            const float want = cover * s_max.g * u;
            EXPECT_NEAR((*hazed).g - (*plain).g, want, 0.05F * want + 2e-3F)
                << "pixel x " << x << ", pre-exposure " << pre;
        }
    }
}
