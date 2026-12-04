// Clustered decals on forward-shaded surfaces (R24.2): a blended and a glass
// table top under a decal box, drawn by the real TransparentPass with the
// decals DecalPass binned into the LightCullPass's clusters.

#include <cmath>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "decal_gpu_scene.hpp"
#include "engine/asset/material_asset.hpp"
#include "engine/renderer/light_cull_pass.hpp"
#include "engine/renderer/lighting_pass.hpp"
#include "engine/renderer/transparent_pass.hpp"
#include "support/expect_ok.hpp"

namespace {

using namespace quat::test::decal_scene;

const glm::vec3 k_eye(0.0F, 6.0F, 6.0F);
constexpr float k_top = 1.0F; // the table top's height

[[nodiscard]] glm::mat4 view() {
    return glm::lookAt(k_eye, glm::vec3(0.0F), glm::vec3(0.0F, 1.0F, 0.0F));
}
[[nodiscard]] glm::mat4 projection() {
    glm::mat4 p = glm::perspective(glm::radians(60.0F), 1.0F, 0.1F, 60.0F);
    p[1][1] *= -1.0F;
    return p;
}

// The pixel world point `p` lands on.
[[nodiscard]] glm::uvec2 pixel_of(glm::vec3 p) {
    const glm::vec4 c = projection() * view() * glm::vec4(p, 1.0F);
    const glm::vec2 uv = (glm::vec2(c) / c.w * 0.5F + 0.5F) * glm::vec2(64.0F);
    return {static_cast<std::uint32_t>(uv.x), static_cast<std::uint32_t>(uv.y)};
}

// A decal projecting straight down onto the table top around (x, z).
[[nodiscard]] r::DecalGpu decal_at(float x, float z, glm::vec3 colour, float size = 2.0F) {
    r::DecalLook look;
    look.color = {colour, 1.0F};
    look.channels = r::decal_channel_albedo;
    look.edge_fade = 0.0F;
    auto d = r::make_decal_gpu(box({x, k_top, z}, {size, 0.6F, size}), look);
    EXPECT_TRUE(d.has_value());
    return d.value_or(r::DecalGpu{});
}

struct Rig {
    std::optional<Renderer>           scene; // the floor's GBuffer + the DecalPass
    std::optional<r::LightCullPass>   lights;
    std::optional<r::TransparentPass> pass;
    std::optional<asset::MeshAsset>   top;
};

[[nodiscard]] std::expected<Rig, Error> make_rig(quat::test::GpuContext& g) {
    Rig rig;
    auto scene = Renderer::create(g);
    if (!scene) return std::unexpected(scene.error());
    rig.scene.emplace(std::move(*scene));
    auto lights = r::LightCullPass::create(g.device, g.allocator, g.cache, g.shader_dir);
    if (!lights) return std::unexpected(lights.error());
    rig.lights.emplace(std::move(*lights));
    auto pass = r::TransparentPass::create(g.device, g.allocator, g.cache, g.transfer, g.shader_dir);
    if (!pass) return std::unexpected(pass.error());
    rig.pass.emplace(std::move(*pass));
    // A 6 m x 6 m quad facing up (its material is double-sided).
    std::vector<asset::Vertex> verts;
    for (const glm::vec3 c : {glm::vec3(-3, 0, 3), glm::vec3(3, 0, 3), glm::vec3(3, 0, -3),
                              glm::vec3(-3, 0, -3)}) {
        asset::Vertex v{};
        v.position = c;
        v.normal = {0.0F, 1.0F, 0.0F};
        v.tangent = {1.0F, 0.0F, 0.0F, 1.0F};
        verts.push_back(v);
    }
    auto top = quat::test::upload_mesh(g, verts, std::vector<std::uint32_t>{0, 1, 2, 0, 2, 3});
    if (!top) return std::unexpected(top.error());
    rig.top.emplace(std::move(*top));
    return rig;
}

[[nodiscard]] std::expected<asset::MaterialAsset, Error> material(quat::test::GpuContext& g,
                                                                  bool glass) {
    asset::PbrMaterialParams p;
    p.base_color_factor = {0.1F, 0.2F, 0.9F, 0.4F};
    p.roughness_factor = 0.5F;
    p.metallic_factor = 0.0F;
    p.flags = (glass ? asset::material_transmission : asset::material_blend) |
              asset::material_double_sided;
    if (glass) {
        p.base_color_factor = {1.0F, 1.0F, 1.0F, 1.0F};
        p.transmission_factor = 1.0F;
        p.roughness_factor = 0.05F;
        p.ior = 1.5F;
    }
    return asset::upload_material(p, asset::MaterialTextures{}, g.allocator, g.transfer);
}

// The table top drawn over a green background, with `decals` (none: the
// pass gets no clustered decals at all).
[[nodiscard]] std::expected<HostImage, Error> draw(quat::test::GpuContext& g, Rig& rig,
                                                   const asset::MaterialAsset& mat,
                                                   std::span<const r::DecalGpu> decals) {
    rhi::TransientImagePool pool(g.device, g.allocator);
    rhi::RenderGraph graph(pool);
    const glm::mat4 vp = projection() * view();
    auto gbuffer = rig.scene->floor_gbuffer(graph, vp);
    if (!gbuffer) return std::unexpected(gbuffer.error());
    const r::DecalPassInputs in{.decals = decals,
                                .textures = {},
                                .view_proj = vp,
                                .inv_view_proj = glm::inverse(vp),
                                .camera = k_eye,
                                .extent = k_extent};
    if (auto d = rig.scene->decal_pass().add_to_graph(graph, *gbuffer, in); !d) {
        return std::unexpected(d.error());
    }
    auto lights = rig.lights->add_to_graph(graph, view(), projection(), {});
    if (!lights) return std::unexpected(lights.error());
    auto clustered = rig.scene->decal_pass().add_cluster_cull(graph, *lights);
    if (!clustered) return std::unexpected(clustered.error());
    if (clustered->valid() == decals.empty()) return std::unexpected(Error{"cluster cull"});

    const rhi::ResourceHandle hdr = graph.create_transient_image(
        "hdr", r::hdr_color_format, k_extent,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
            VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    (void)graph.add_pass("clear", rhi::PassType::transfer)
        .writes(hdr, rhi::ResourceUsage::transfer_dst)
        .execute([=](rhi::PassContext& ctx) {
            const VkClearColorValue green{{0.0F, 1.0F, 0.0F, 1.0F}};
            const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            vkCmdClearColorImage(ctx.cmd(), ctx.resolve(hdr).image,
                                 VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &green, 1, &range);
        });
    r::DirectionalLightParams light{};
    light.direction = {0.3F, 1.0F, 0.2F, 0.0F};
    light.color = {1.0F, 1.0F, 1.0F, 2.0F};
    light.ambient = {0.3F, 0.3F, 0.3F, 0.0F};
    const r::DrawItem item{&*rig.top, &mat, glm::translate(glm::mat4(1.0F), {0.0F, k_top, 0.0F})};
    if (auto ok = rig.pass->add_to_graph(graph, hdr, gbuffer->depth, k_extent, vp, light, k_eye,
                                         {&item, 1}, {}, *lights, 1.0F, {}, {}, *clustered);
        !ok) {
        return std::unexpected(ok.error());
    }
    return quat::test::render_to_host(g, graph, hdr, k_extent, 8);
}

[[nodiscard]] glm::vec3 rgb(const HostImage& img, glm::uvec2 px) {
    return glm::vec3(img.rgba16f(px.x, px.y));
}

} // namespace

TEST(GpuTransparentDecals, PaintBlendedSurfacesOnlyInsideTheirBox) {
    QUAT_REQUIRE_GPU(g);
    auto rig = make_rig(*g);
    ASSERT_OK(rig);
    ASSERT_TRUE(rig->pass->applies_decals()) << "lavapipe and CI GPUs index non-uniformly";
    auto mat = material(*g, false);
    ASSERT_OK(mat);
    auto plain = draw(*g, *rig, *mat, {});
    ASSERT_OK(plain);
    const r::DecalGpu red = decal_at(-1.0F, 0.0F, {1.0F, 0.0F, 0.0F});
    auto painted = draw(*g, *rig, *mat, std::span(&red, 1));
    ASSERT_OK(painted);

    const glm::uvec2 in = pixel_of({-1.0F, k_top, 0.0F});
    const glm::uvec2 out = pixel_of({1.8F, k_top, 0.0F});
    const glm::vec3 before = rgb(*plain, in);
    const glm::vec3 after = rgb(*painted, in);
    // Blue glaze over green before; an opaque red decal: red, and no green
    // shows through any more (the decal covers the surface).
    EXPECT_GT(before.g, before.r);
    EXPECT_GT(after.r, 4.0F * after.g) << "r " << after.r << " g " << after.g;
    EXPECT_LT(after.g, 0.25F * before.g);
    // Off the decal the surface is bit for bit as drawn without decals.
    EXPECT_TRUE(same_pixel(*plain, *painted, out.x, out.y));
}

TEST(GpuTransparentDecals, StackInDrawOrder) {
    QUAT_REQUIRE_GPU(g);
    auto rig = make_rig(*g);
    ASSERT_OK(rig);
    auto mat = material(*g, false);
    ASSERT_OK(mat);
    const std::vector<r::DecalGpu> red_then_blue{decal_at(-1.0F, 0.0F, {1.0F, 0.0F, 0.0F}),
                                                 decal_at(-1.0F, 0.0F, {0.0F, 0.0F, 1.0F}, 1.0F)};
    auto img = draw(*g, *rig, *mat, red_then_blue);
    ASSERT_OK(img);
    const glm::vec3 centre = rgb(*img, pixel_of({-1.0F, k_top, 0.0F}));
    const glm::vec3 ring = rgb(*img, pixel_of({-1.0F, k_top, 0.8F}));
    EXPECT_GT(centre.b, 4.0F * centre.r) << "the later decal draws on top";
    EXPECT_GT(ring.r, 4.0F * ring.b) << "outside the smaller blue box the red one shows";
}

TEST(GpuTransparentDecals, CoverGlassSoItStopsTransmitting) {
    QUAT_REQUIRE_GPU(g);
    auto rig = make_rig(*g);
    ASSERT_OK(rig);
    auto glass = material(*g, true);
    ASSERT_OK(glass);
    auto clear = draw(*g, *rig, *glass, {});
    ASSERT_OK(clear);
    const r::DecalGpu red = decal_at(-1.0F, 0.0F, {1.0F, 0.0F, 0.0F});
    auto stickered = draw(*g, *rig, *glass, std::span(&red, 1));
    ASSERT_OK(stickered);

    const glm::uvec2 in = pixel_of({-1.0F, k_top, 0.0F});
    const glm::uvec2 out = pixel_of({1.8F, k_top, 0.0F});
    const glm::vec3 before = rgb(*clear, in);
    const glm::vec3 after = rgb(*stickered, in);
    EXPECT_GT(before.g, 0.5F) << "clear glass shows the green behind it";
    EXPECT_LT(after.g, 0.25F * before.g) << "the sticker blocks the transmitted light";
    EXPECT_GT(after.r, 4.0F * after.g);
    EXPECT_TRUE(same_pixel(*clear, *stickered, out.x, out.y));
}

// One pass over several frames: its decal set is one descriptor buffer
// rewritten in place every frame (the pass belongs to one frame-in-flight
// slot). Each frame shows its own decals, none included: nothing is left
// over from the frame before.
TEST(GpuTransparentDecals, OnePassRewritesItsDecalSetEveryFrame) {
    QUAT_REQUIRE_GPU(g);
    auto rig = make_rig(*g);
    ASSERT_OK(rig);
    auto mat = material(*g, false);
    ASSERT_OK(mat);
    const glm::uvec2 left = pixel_of({-1.5F, k_top, 0.0F});
    const glm::uvec2 right = pixel_of({1.5F, k_top, 0.0F});

    const r::DecalGpu red = decal_at(-1.5F, 0.0F, {1.0F, 0.0F, 0.0F}, 1.0F);
    auto first = draw(*g, *rig, *mat, std::span(&red, 1));
    ASSERT_OK(first);
    auto plain = draw(*g, *rig, *mat, {});
    ASSERT_OK(plain);
    const r::DecalGpu blue = decal_at(1.5F, 0.0F, {0.0F, 0.0F, 1.0F}, 1.0F);
    auto third = draw(*g, *rig, *mat, std::span(&blue, 1));
    ASSERT_OK(third);

    const glm::vec3 red_px = rgb(*first, left);
    EXPECT_GT(red_px.r, 4.0F * red_px.g) << "frame 1: the red decal";
    EXPECT_TRUE(same_pixel(*first, *plain, right.x, right.y));
    EXPECT_TRUE(same_pixel(*third, *plain, left.x, left.y)) << "frame 3: no red left over";
    const glm::vec3 blue_px = rgb(*third, right);
    const glm::vec3 plain_px = rgb(*plain, right);
    EXPECT_GT(blue_px.b, plain_px.b) << "frame 3: the blue decal";
    EXPECT_LT(blue_px.g, 0.25F * plain_px.g);
}
