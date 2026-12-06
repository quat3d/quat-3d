#pragma once

// The forward transparent pass's decal test scene (tests/render/transparent_
// decal_*test.cpp): a 6 m table top at height 1 seen from above and behind,
// drawn over a green background by the real TransparentPass with the decals
// DecalPass binned into the LightCullPass's clusters.

#include <array>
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
#include "engine/renderer/decal_clusters.hpp"
#include "engine/renderer/light_cull_pass.hpp"
#include "engine/renderer/lighting_pass.hpp"
#include "engine/renderer/transparent_pass.hpp"
#include "support/expect_ok.hpp"

namespace quat::test::transparent_scene {

using namespace quat::test::decal_scene;

const glm::vec3 k_eye(0.0F, 6.0F, 6.0F);
constexpr float k_top = 1.0F; // the table top's height

[[nodiscard]] inline glm::mat4 view() {
    return glm::lookAt(k_eye, glm::vec3(0.0F), glm::vec3(0.0F, 1.0F, 0.0F));
}
[[nodiscard]] inline glm::mat4 projection() {
    glm::mat4 p = glm::perspective(glm::radians(60.0F), 1.0F, 0.1F, 60.0F);
    p[1][1] *= -1.0F;
    return p;
}

// The pixel world point `p` lands on.
[[nodiscard]] inline glm::uvec2 pixel_of(glm::vec3 p) {
    const glm::vec4 c = projection() * view() * glm::vec4(p, 1.0F);
    const glm::vec2 uv = (glm::vec2(c) / c.w * 0.5F + 0.5F) * glm::vec2(64.0F);
    return {static_cast<std::uint32_t>(uv.x), static_cast<std::uint32_t>(uv.y)};
}

// A 6 m x 6 m quad in the table's plane whose vertex normals are `normal`
// (counter-clockwise from above, and with `both_windings` also clockwise: a
// single-sided material then draws whichever side faces the camera).
[[nodiscard]] inline std::expected<asset::MeshAsset, Error>
quad(quat::test::GpuContext& g, glm::vec3 normal, bool both_windings = false) {
    std::vector<asset::Vertex> verts;
    for (const glm::vec3 c : {glm::vec3(-3, 0, 3), glm::vec3(3, 0, 3), glm::vec3(3, 0, -3),
                              glm::vec3(-3, 0, -3)}) {
        asset::Vertex v{};
        v.position = c;
        v.normal = normal;
        v.tangent = {1.0F, 0.0F, 0.0F, 1.0F};
        verts.push_back(v);
    }
    std::vector<std::uint32_t> indices{0, 1, 2, 0, 2, 3};
    if (both_windings) indices.insert(indices.end(), {0, 2, 1, 0, 3, 2});
    return quat::test::upload_mesh(g, verts, indices);
}

struct Rig {
    std::optional<Renderer>           scene; // the floor's GBuffer + the DecalPass
    std::optional<r::LightCullPass>   lights;
    std::optional<r::TransparentPass> pass;
    std::optional<asset::MeshAsset>   top;
};

[[nodiscard]] inline std::expected<Rig, Error> make_rig(quat::test::GpuContext& g) {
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
    auto top = quad(g, {0.0F, 1.0F, 0.0F});
    if (!top) return std::unexpected(top.error());
    rig.top.emplace(std::move(*top));
    return rig;
}

// The blended surface the textured cases paint.
constexpr glm::vec3 k_base_albedo{0.1F, 0.2F, 0.9F};
constexpr float     k_base_alpha = 0.4F;
constexpr float     k_base_roughness = 0.5F;

[[nodiscard]] inline std::expected<asset::MaterialAsset, Error> material(quat::test::GpuContext& g,
                                                                  bool glass,
                                                                  bool double_sided = true,
                                                                  std::uint32_t extra_flags = 0,
                                                                  glm::vec3 emissive = {0.0F, 0.0F, 0.0F}) {
    asset::PbrMaterialParams p;
    p.base_color_factor = {k_base_albedo, k_base_alpha};
    p.roughness_factor = k_base_roughness;
    p.metallic_factor = 0.0F;
    p.emissive_factor = {emissive, 0.0F};
    p.flags = (glass ? asset::material_transmission : asset::material_blend) |
              (double_sided ? asset::material_double_sided : 0U) | extra_flags;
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
struct DrawOptions {
    glm::vec3                    to_light{0.3F, 1.0F, 0.2F};
    std::span<const VkImageView> textures{}; // the decals' texture slots
    const asset::MeshAsset*      mesh = nullptr; // the table top
};

[[nodiscard]] inline std::expected<HostImage, Error> draw(quat::test::GpuContext& g, Rig& rig,
                                                   const asset::MaterialAsset& mat,
                                                   std::span<const r::DecalGpu> decals,
                                                   const DrawOptions& options = {}) {
    rhi::TransientImagePool pool(g.device, g.allocator);
    rhi::RenderGraph graph(pool);
    const glm::mat4 vp = projection() * view();
    auto gbuffer = rig.scene->floor_gbuffer(graph, vp);
    if (!gbuffer) return std::unexpected(gbuffer.error());
    const r::DecalPassInputs in{.decals = decals,
                                .textures = options.textures,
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
    light.direction = {options.to_light, 0.0F};
    light.color = {1.0F, 1.0F, 1.0F, 2.0F};
    light.ambient = {0.3F, 0.3F, 0.3F, 0.0F};
    const asset::MeshAsset* mesh = options.mesh != nullptr ? options.mesh : &*rig.top;
    const r::DrawItem item{mesh, &mat, glm::translate(glm::mat4(1.0F), {0.0F, k_top, 0.0F})};
    if (auto ok = rig.pass->add_to_graph(graph, hdr, gbuffer->depth, k_extent, vp, light, k_eye,
                                         {&item, 1}, {}, *lights, 1.0F, {}, {}, *clustered);
        !ok) {
        return std::unexpected(ok.error());
    }
    return quat::test::render_to_host(g, graph, hdr, k_extent, 8);
}

[[nodiscard]] inline glm::vec3 rgb(const HostImage& img, glm::uvec2 px) {
    return glm::vec3(img.rgba16f(px.x, px.y));
}

} // namespace quat::test::transparent_scene
