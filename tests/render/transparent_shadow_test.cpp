// The forward transparent pass takes the sun through the cascaded shadow map
// (issue #487): a pane behind an opaque occluder gets no direct sun, and a
// pane in the open does. Blended and transmissive (glass) surfaces use two
// different sun terms, so both are checked. Without the lookup the two panes
// shade identically, which is what the first expectations pin.

#include <algorithm>
#include <cstdint>
#include <expected>
#include <optional>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/asset/material_asset.hpp"
#include "engine/asset/mesh_asset.hpp"
#include "engine/renderer/csm.hpp"
#include "engine/renderer/mesh_pass.hpp"
#include "engine/renderer/shadow_pass.hpp"
#include "engine/renderer/transparent_pass.hpp"
#include "engine/rhi/render_graph.hpp"
#include "render/occlusion_fixtures.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/render_readback.hpp"

namespace {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
namespace asset = engine::asset;
namespace occ = quat::test::occlusion;
using engine::core::Error;

constexpr VkExtent2D k_extent{128, 128};
const glm::vec3      k_eye(0.0F, 9.0F, 8.0F);
const glm::vec3      k_target(0.0F, 0.0F, 0.0F);
const glm::vec3      k_to_light = glm::normalize(glm::vec3(0.2F, 1.0F, 0.1F));

// Pane centres (their top faces face the sun): one under the occluder, one
// in the open.
const glm::vec3 k_shadowed_pane(-3.0F, 0.42F, 0.0F);
const glm::vec3 k_open_pane(3.0F, 0.42F, 0.0F);

struct Scene {
    r::TransparentPass   transparent;
    r::ShadowPass        shadow;
    asset::MeshAsset     pane_left;
    asset::MeshAsset     pane_right;
    asset::MeshAsset     occluder;
    asset::MaterialAsset opaque;
    asset::MaterialAsset blended;
    asset::MaterialAsset glass;
    occ::Camera          cam;
};

[[nodiscard]] std::expected<Scene, Error> make_scene(quat::test::GpuContext& g) {
    auto transparent =
        r::TransparentPass::create(g.device, g.allocator, g.cache, g.transfer, g.shader_dir);
    if (!transparent) return std::unexpected(transparent.error());
    auto shadow = r::ShadowPass::create(g.device, g.allocator, g.cache, g.shader_dir, nullptr);
    if (!shadow) return std::unexpected(shadow.error());
    const auto slab = [&](const glm::vec3& centre, const glm::vec3& half) {
        return occ::upload_box(g, centre - half, centre + half);
    };
    auto left = slab(k_shadowed_pane, {1.0F, 0.01F, 1.0F});
    if (!left) return std::unexpected(left.error());
    auto right = slab(k_open_pane, {1.0F, 0.01F, 1.0F});
    if (!right) return std::unexpected(right.error());
    // Floats over the left pane, wide enough to cover the shadow it casts
    // there (the sun leans 0.2 / 0.1 per unit of height).
    auto occluder = slab({-3.0F, 3.0F, 0.0F}, {1.5F, 0.1F, 1.5F});
    if (!occluder) return std::unexpected(occluder.error());
    auto opaque = occ::upload_grey(g);
    if (!opaque) return std::unexpected(opaque.error());

    asset::PbrMaterialParams blend;
    blend.base_color_factor = {0.8F, 0.6F, 0.3F, 1.0F};
    blend.roughness_factor = 0.6F;
    blend.metallic_factor = 0.0F;
    blend.flags = asset::material_blend;
    auto blended = asset::upload_material(blend, asset::MaterialTextures{}, g.allocator, g.transfer);
    if (!blended) return std::unexpected(blended.error());
    asset::PbrMaterialParams glass = blend;
    glass.flags = asset::material_transmission;
    glass.transmission_factor = 0.5F;
    glass.ior = 1.5F;
    auto glass_material =
        asset::upload_material(glass, asset::MaterialTextures{}, g.allocator, g.transfer);
    if (!glass_material) return std::unexpected(glass_material.error());

    return Scene{std::move(*transparent), std::move(*shadow), std::move(*left), std::move(*right),
                 std::move(*occluder),    std::move(*opaque), std::move(*blended),
                 std::move(*glass_material), occ::look_at(k_eye, k_target, 50.0F, 1.0F, 0.1F, 100.0F)};
}

// The sun's luminance on the pane centred at `pane`, rendered through the
// transparent pass: `with_shadows` fits the cascades to the occluder and
// hands them over, otherwise the pass gets the default (unshadowed) sun.
[[nodiscard]] std::expected<float, Error>
sun_on(quat::test::GpuContext& g, Scene& s, const asset::MaterialAsset& pane_material,
       bool with_shadows, const glm::vec3& pane) {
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

    // The occluder is the only opaque caster; the panes are not casters.
    const r::CsmSettings csm{};
    r::ForwardSunShadows sun;
    if (with_shadows) {
        const std::vector<r::DrawItem> casters{{&s.occluder, &s.opaque, glm::mat4(1.0F)}};
        const r::CsmView view{s.cam.view, s.cam.proj, k_to_light};
        auto shadows = s.shadow.add_to_graph(graph, view, csm, nullptr, casters);
        if (!shadows) return std::unexpected(shadows.error());
        sun.shadows = *shadows;
        sun.csm = csm;
    }

    r::DirectionalLightParams light;
    light.direction = glm::vec4(k_to_light, 0.0F);
    light.color = {1.0F, 1.0F, 1.0F, 3.0F};
    light.ambient = {0.0F, 0.0F, 0.0F, 0.0F}; // nothing but the sun lights the panes
    const asset::MeshAsset& mesh = pane.x < 0.0F ? s.pane_left : s.pane_right;
    const r::DrawItem item{&mesh, &pane_material, glm::mat4(1.0F)};
    auto ok = s.transparent.add_to_graph(graph, hdr, depth, k_extent, s.cam.view_proj, light,
                                         s.cam.position, {&item, 1}, {}, {}, 1.0F, {}, {}, {},
                                         sun);
    if (!ok) return std::unexpected(ok.error());
    auto img = quat::test::render_to_host(g, graph, hdr, k_extent, 8);
    if (!img) return std::unexpected(img.error());

    // Mean luminance of a 5x5 block over the pane's centre.
    const glm::uvec2 px = occ::project(s.cam.view_proj, pane, k_extent);
    float sum = 0.0F;
    for (int dy = -2; dy <= 2; ++dy) {
        for (int dx = -2; dx <= 2; ++dx) {
            const glm::vec4 c = img->rgba16f(static_cast<std::uint32_t>(static_cast<int>(px.x) + dx),
                                             static_cast<std::uint32_t>(static_cast<int>(px.y) + dy));
            sum += 0.2126F * c.r + 0.7152F * c.g + 0.0722F * c.b;
        }
    }
    return sum / 25.0F;
}

void expect_sun_shadowed(quat::test::GpuContext& g, Scene& s,
                         const asset::MaterialAsset& material) {
    // Control: the pass without shadows lights both panes alike (the harness
    // sees the sun at all; this is how the pass behaved before #487).
    auto open_unshadowed = sun_on(g, s, material, false, k_open_pane);
    ASSERT_OK(open_unshadowed);
    auto covered_unshadowed = sun_on(g, s, material, false, k_shadowed_pane);
    ASSERT_OK(covered_unshadowed);
    ASSERT_GT(*open_unshadowed, 0.05F) << "the sun should light the pane in the open";
    EXPECT_NEAR(*covered_unshadowed, *open_unshadowed, 0.1F * *open_unshadowed);

    // With the cascades: the pane in the open keeps its sun, the pane under
    // the occluder loses it.
    auto open_lit = sun_on(g, s, material, true, k_open_pane);
    ASSERT_OK(open_lit);
    auto covered = sun_on(g, s, material, true, k_shadowed_pane);
    ASSERT_OK(covered);
    EXPECT_GT(*open_lit, 0.9F * *open_unshadowed) << "a pane in the open stays sunlit";
    EXPECT_LT(*covered, 0.05F * *open_unshadowed) << "a pane behind an occluder gets no sun";
}

} // namespace

TEST(GpuTransparentShadow, BlendedPaneBehindAnOccluderGetsNoSun) {
    QUAT_REQUIRE_GPU(g);
    auto scene = make_scene(*g);
    ASSERT_OK(scene);
    expect_sun_shadowed(*g, *scene, scene->blended);
}

TEST(GpuTransparentShadow, GlassPaneBehindAnOccluderGetsNoSun) {
    QUAT_REQUIRE_GPU(g);
    auto scene = make_scene(*g);
    ASSERT_OK(scene);
    expect_sun_shadowed(*g, *scene, scene->glass);
}
