// Diffuse transmission in full scenes (#164, the #165 review): a shadow-casting
// leaf lit from behind still glows (the shadow lookup is biased toward the
// light), grass `translucency` reaches the GBuffer and the lighting pass under
// the sun and a point light, and blended materials transmit in the forward
// pass too (lib/diffuse_transmission.slang, Barré-Brisebois & Bouchard 2011).

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/asset/material_asset.hpp"
#include "engine/asset/mesh_asset.hpp"
#include "engine/renderer/grass.hpp"
#include "engine/renderer/grass_pass.hpp"
#include "engine/renderer/light_clusters.hpp"
#include "engine/renderer/light_cull_pass.hpp"
#include "engine/renderer/lighting_pass.hpp"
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
using quat::test::HostImage;

constexpr glm::vec3 k_leaf_albedo{0.2F, 0.6F, 0.2F}; // on 8-bit UNORM steps

// A quad with corners origin, origin+u, origin+u+v, origin+v, facing u x v.
std::expected<asset::MeshAsset, Error> upload_quad(quat::test::GpuContext& g,
                                                   const glm::vec3& origin, const glm::vec3& u,
                                                   const glm::vec3& v) {
    const glm::vec3 n = glm::normalize(glm::cross(u, v));
    std::array<asset::Vertex, 4> verts{};
    const std::array<glm::vec3, 4> pos{origin, origin + u, origin + u + v, origin + v};
    for (std::size_t i = 0; i < 4; ++i) {
        verts[i].position = pos[i];
        verts[i].normal = n;
        verts[i].tangent = glm::vec4(glm::normalize(u), 1.0F);
    }
    const std::array<std::uint32_t, 6> indices{0, 1, 2, 0, 2, 3};
    return quat::test::upload_mesh(g, verts, indices);
}

std::expected<asset::MaterialAsset, Error> upload_leaf(quat::test::GpuContext& g, float t,
                                                       float alpha = 1.0F,
                                                       std::uint32_t flags = 0) {
    asset::PbrMaterialParams p;
    p.base_color_factor = glm::vec4(k_leaf_albedo, alpha);
    p.metallic_factor = 0.0F;
    p.roughness_factor = 1.0F;
    p.diffuse_transmission = t;
    p.flags = flags;
    return asset::upload_material(p, asset::MaterialTextures{}, g.allocator, g.transfer);
}

glm::vec3 centre_rgb(const HostImage& img) {
    const glm::uvec2 c = img.centre();
    return glm::vec3(img.rgba16f(c.x, c.y));
}

// --- A shadow-casting leaf lit from behind ---------------------------------

// The leaf: a 1 m quad at z = 0 facing the camera on +Z; the sun behind it.
const glm::vec3 k_behind = glm::normalize(glm::vec3(0.2F, 0.4F, -1.0F));

occ::Camera leaf_camera() {
    return occ::look_at({0.0F, 0.0F, 1.5F}, {0.0F, 0.0F, 0.0F}, 60.0F, 1.0F, 0.05F, 20.0F);
}

// The centre pixel of the transmitting leaf: unshadowed, shadowed by the
// cascaded shadow map with the leaf itself as the only caster, and with an
// opaque blocker between the leaf and the sun as well.
struct LeafLit {
    glm::vec3 unshadowed{0.0F};
    glm::vec3 self_caster{0.0F};
    glm::vec3 blocked{0.0F};
};

std::expected<LeafLit, Error> render_leaf(quat::test::GpuContext& g) {
    constexpr VkExtent2D extent{64, 64};
    auto leaf = upload_quad(g, {-0.5F, -0.5F, 0.0F}, {1.0F, 0.0F, 0.0F}, {0.0F, 1.0F, 0.0F});
    auto blocker = occ::upload_box(g, {-0.8F, -0.8F, -0.55F}, {1.0F, 1.2F, -0.5F});
    auto leaf_mat = upload_leaf(g, 1.0F);
    auto grey = occ::upload_grey(g);
    if (!leaf) return std::unexpected(leaf.error());
    if (!blocker) return std::unexpected(blocker.error());
    if (!leaf_mat) return std::unexpected(leaf_mat.error());
    if (!grey) return std::unexpected(grey.error());
    auto mesh = r::MeshPass::create(g.device, g.allocator, g.cache, g.transfer, g.shader_dir);
    auto shadow = r::ShadowPass::create(g.device, g.allocator, g.cache, g.shader_dir);
    auto lighting = r::LightingPass::create(g.device, g.allocator, g.cache, g.shader_dir);
    if (!mesh) return std::unexpected(mesh.error());
    if (!shadow) return std::unexpected(shadow.error());
    if (!lighting) return std::unexpected(lighting.error());

    const occ::Camera cam = leaf_camera();
    const r::DrawItem leaf_item{&*leaf, &*leaf_mat, glm::mat4(1.0F)};
    const r::DrawItem blocker_item{&*blocker, &*grey, glm::mat4(1.0F)};
    const std::vector<r::DrawItem> leaf_only{leaf_item};
    const std::vector<r::DrawItem> with_blocker{leaf_item, blocker_item};
    r::CsmSettings csm;
    csm.gpu_depth_bounds = false;
    csm.max_distance = 10.0F;
    // A normal offset larger than the depth offset (both within their
    // settings ranges): looked up on the front side, the receiver lands
    // behind the leaf's own shadow-map depth.
    csm.normal_bias = 3.0F;
    csm.depth_bias = 1.0F;

    r::DirectionalLightParams sun;
    sun.direction = glm::vec4(k_behind, 0.0F);
    sun.color = {1.0F, 1.0F, 1.0F, 3.0F};
    sun.ambient = {0.0F, 0.0F, 0.0F, 0.0F};

    const auto run = [&](const std::vector<r::DrawItem>* casters) -> std::expected<glm::vec3, Error> {
        rhi::TransientImagePool pool(g.device, g.allocator);
        rhi::RenderGraph graph(pool);
        auto gbuffer = mesh->add_to_graph(graph, extent, cam.view_proj, {&leaf_item, 1});
        if (!gbuffer) return std::unexpected(gbuffer.error());
        r::LightingOcclusion occlusion;
        if (casters != nullptr) {
            auto shadows =
                shadow->add_to_graph(graph, {cam.view, cam.proj, k_behind}, csm, nullptr, *casters);
            if (!shadows) return std::unexpected(shadows.error());
            occlusion.shadows = *shadows;
            occlusion.csm = csm;
            occlusion.projection = cam.proj;
        }
        auto hdr = lighting->add_to_graph(graph, *gbuffer, extent, sun,
                                          glm::inverse(cam.view_proj), cam.position, occlusion);
        if (!hdr) return std::unexpected(hdr.error());
        auto img = quat::test::render_to_host(g, graph, *hdr, extent, 8);
        if (!img) return std::unexpected(img.error());
        return centre_rgb(*img);
    };
    LeafLit out;
    auto a = run(nullptr);
    if (!a) return std::unexpected(a.error());
    auto b = run(&leaf_only);
    if (!b) return std::unexpected(b.error());
    auto c = run(&with_blocker);
    if (!c) return std::unexpected(c.error());
    out.unshadowed = *a;
    out.self_caster = *b;
    out.blocked = *c;
    return out;
}

// --- Grass ------------------------------------------------------------------

constexpr VkExtent2D k_grass_extent{96, 96};

struct GrassLit {
    HostImage hdr;
    HostImage emissive; // GBuffer emissive (a = diffuse transmission)
};

// A grass field seen from 1.2 m looking along +X, lit by a sun toward
// `to_light` and the given clustered lights (no ambient, no sky).
std::expected<GrassLit, Error> render_grass(quat::test::GpuContext& g, float translucency,
                                            const glm::vec3& to_light, float sun_intensity,
                                            std::span<const r::GpuLight> lights) {
    auto mesh = r::MeshPass::create(g.device, g.allocator, g.cache, g.transfer, g.shader_dir);
    auto grass = r::GrassPass::create(g.device, g.allocator, g.cache, g.transfer, g.shader_dir, 1);
    auto cull = r::LightCullPass::create(g.device, g.allocator, g.cache, g.shader_dir);
    auto lighting = r::LightingPass::create(g.device, g.allocator, g.cache, g.shader_dir);
    if (!mesh) return std::unexpected(mesh.error());
    if (!grass) return std::unexpected(grass.error());
    if (!cull) return std::unexpected(cull.error());
    if (!lighting) return std::unexpected(lighting.error());

    r::GrassFrame frame;
    frame.settings.terrain_only = false;
    frame.settings.ground_y = 0.0F;
    frame.settings.translucency = translucency;
    frame.camera = glm::vec3(0.0F, 1.2F, 0.0F);
    const glm::mat4 view = glm::lookAt(frame.camera, glm::vec3(10.0F, 0.0F, 0.0F),
                                       glm::vec3(0.0F, 1.0F, 0.0F));
    glm::mat4 proj = glm::perspective(glm::radians(70.0F), 1.0F, 0.1F, 200.0F);
    proj[1][1] *= -1.0F;
    frame.cull_view_proj = proj * view;
    frame.draw_view_proj = frame.cull_view_proj;
    frame.time_s = 2.0F;

    r::DirectionalLightParams sun;
    sun.direction = glm::vec4(glm::normalize(to_light), 0.0F);
    sun.color = {1.0F, 1.0F, 1.0F, sun_intensity};
    sun.ambient = {0.0F, 0.0F, 0.0F, 0.0F};

    GrassLit out;
    for (int pass = 0; pass < 2; ++pass) { // 0: lit HDR, 1: GBuffer emissive
        rhi::TransientImagePool pool(g.device, g.allocator);
        rhi::RenderGraph graph(pool);
        auto gbuffer =
            mesh->add_to_graph(graph, k_grass_extent, frame.draw_view_proj, r::InstancedDrawList{});
        if (!gbuffer) return std::unexpected(gbuffer.error());
        auto blades = grass->add_to_graph(graph, 0, frame, &*gbuffer, k_grass_extent);
        if (!blades) return std::unexpected(blades.error());
        rhi::ResourceHandle target = gbuffer->emissive;
        if (pass == 0) {
            auto clustered = cull->add_to_graph(graph, view, proj, lights);
            if (!clustered) return std::unexpected(clustered.error());
            auto hdr = lighting->add_to_graph(graph, *gbuffer, k_grass_extent, sun,
                                              glm::inverse(frame.draw_view_proj), frame.camera, {},
                                              *clustered);
            if (!hdr) return std::unexpected(hdr.error());
            target = *hdr;
        }
        auto img = quat::test::render_to_host(g, graph, target, k_grass_extent, 8);
        if (!img) return std::unexpected(img.error());
        (pass == 0 ? out.hdr : out.emissive) = std::move(*img);
    }
    return out;
}

// Blade pixels: the bottom half of the image (ground, carpeted with blades
// seen from the side) where the GBuffer holds a blade.
struct BladeStats {
    std::size_t count = 0;
    glm::vec3   lit_sum{0.0F};
    float       transmission_min = 1e9F;
    float       transmission_max = -1e9F;
};

BladeStats blade_stats(const GrassLit& img, const GrassLit& reference) {
    BladeStats s;
    for (std::uint32_t y = k_grass_extent.height / 2; y < k_grass_extent.height; ++y) {
        for (std::uint32_t x = 0; x < k_grass_extent.width; ++x) {
            // The reference (translucency 1) marks where blades are.
            if (reference.emissive.rgba16f(x, y).a <= 0.0F) continue;
            ++s.count;
            s.lit_sum += glm::vec3(img.hdr.rgba16f(x, y));
            const float t = img.emissive.rgba16f(x, y).a;
            s.transmission_min = std::min(s.transmission_min, t);
            s.transmission_max = std::max(s.transmission_max, t);
        }
    }
    return s;
}

} // namespace

// Lit from behind, a transmitting leaf that is also a shadow caster glows as
// much as an unshadowed one: its shadow lookup is taken on the lit (back)
// side. A real blocker between it and the sun still shadows it.
TEST(GpuDiffuseTransmissionScene, ShadowCastingLeafLitFromBehindStillTransmits) {
    QUAT_REQUIRE_GPU(g);
    auto lit = render_leaf(*g);
    ASSERT_OK(lit);
    ASSERT_GT(lit->unshadowed.g, 0.05F);
    for (int k = 0; k < 3; ++k) {
        EXPECT_GT(lit->self_caster[k], 0.9F * lit->unshadowed[k]) << "channel " << k;
    }
    EXPECT_LT(lit->blocked.g, 0.1F * lit->unshadowed.g) << "the shadow map is not active";
}

// Grass `translucency` reaches the GBuffer (emissive.a: translucency x
// lerp(0.75, 1, height), thinner tips transmit more) and the lighting pass:
// against a low sun ahead of the camera the blades are lit from behind and
// glow, tinted green.
TEST(GpuDiffuseTransmissionScene, GrassTranslucencyGlowsAgainstTheSun) {
    QUAT_REQUIRE_GPU(g);
    const glm::vec3 sun_ahead(1.0F, 0.3F, 0.0F); // toward +X, the view direction
    auto opaque = render_grass(*g, 0.0F, sun_ahead, 3.0F, {});
    ASSERT_OK(opaque);
    auto translucent = render_grass(*g, 1.0F, sun_ahead, 3.0F, {});
    ASSERT_OK(translucent);
    const BladeStats o = blade_stats(*opaque, *translucent);
    const BladeStats t = blade_stats(*translucent, *translucent);
    ASSERT_GT(t.count, 500U);
    EXPECT_EQ(o.transmission_max, 0.0F);
    EXPECT_GE(t.transmission_min, 0.75F - 1e-3F);
    EXPECT_LE(t.transmission_max, 1.0F + 1e-3F);
    EXPECT_GT(t.transmission_max - t.transmission_min, 0.15F) << "no root-to-tip gradient";
    EXPECT_GT(t.lit_sum.g, 1.5F * o.lit_sum.g);
    const glm::vec3 gain = t.lit_sum - o.lit_sum;
    EXPECT_GT(gain.g, gain.r);
    EXPECT_GT(gain.g, gain.b);
}

// The clustered point/spot lights transmit the same way: a point light beyond
// the field (sun off) shines through translucent blades.
TEST(GpuDiffuseTransmissionScene, GrassTranslucencyTransmitsPointLights) {
    QUAT_REQUIRE_GPU(g);
    const r::GpuLight light =
        r::make_point_light({5.0F, 0.6F, 0.0F}, 8.0F, {1.0F, 1.0F, 1.0F}, 40.0F);
    auto opaque = render_grass(*g, 0.0F, {0.0F, 1.0F, 0.0F}, 0.0F, {&light, 1});
    ASSERT_OK(opaque);
    auto translucent = render_grass(*g, 1.0F, {0.0F, 1.0F, 0.0F}, 0.0F, {&light, 1});
    ASSERT_OK(translucent);
    const BladeStats o = blade_stats(*opaque, *translucent);
    const BladeStats t = blade_stats(*translucent, *translucent);
    ASSERT_GT(t.count, 500U);
    EXPECT_GT(t.lit_sum.g, 1.3F * o.lit_sum.g + 0.1F);
}

// Blended materials go through the forward transparent pass, which splits the
// diffuse the same way: a half-transparent leaf lit from behind glows (tinted
// by its albedo) with transmission and not without.
TEST(GpuDiffuseTransmissionScene, BlendedLeafTransmitsInTheForwardPass) {
    QUAT_REQUIRE_GPU(g);
    constexpr VkExtent2D extent{64, 64};
    auto leaf = upload_quad(*g, {-0.5F, -0.5F, 0.0F}, {1.0F, 0.0F, 0.0F}, {0.0F, 1.0F, 0.0F});
    ASSERT_OK(leaf);
    auto mesh = r::MeshPass::create(g->device, g->allocator, g->cache, g->transfer, g->shader_dir);
    auto lighting = r::LightingPass::create(g->device, g->allocator, g->cache, g->shader_dir);
    auto transparent =
        r::TransparentPass::create(g->device, g->allocator, g->cache, g->transfer, g->shader_dir);
    ASSERT_OK(mesh);
    ASSERT_OK(lighting);
    ASSERT_OK(transparent);
    const occ::Camera cam = leaf_camera();
    r::DirectionalLightParams sun;
    sun.direction = glm::vec4(k_behind, 0.0F);
    sun.color = {1.0F, 1.0F, 1.0F, 3.0F};
    sun.ambient = {0.0F, 0.0F, 0.0F, 0.0F};
    const auto lit = [&](float t) -> std::expected<glm::vec3, Error> {
        auto mat = upload_leaf(*g, t, 0.5F, asset::material_blend);
        if (!mat) return std::unexpected(mat.error());
        const r::DrawItem item{&*leaf, &*mat, glm::mat4(1.0F)};
        rhi::TransientImagePool pool(g->device, g->allocator);
        rhi::RenderGraph graph(pool);
        auto gbuffer = mesh->add_to_graph(graph, extent, cam.view_proj, r::InstancedDrawList{});
        if (!gbuffer) return std::unexpected(gbuffer.error());
        auto hdr = lighting->add_to_graph(graph, *gbuffer, extent, sun,
                                          glm::inverse(cam.view_proj), cam.position);
        if (!hdr) return std::unexpected(hdr.error());
        auto drawn = transparent->add_to_graph(graph, *hdr, gbuffer->depth, extent, cam.view_proj,
                                               sun, cam.position, {&item, 1});
        if (!drawn) return std::unexpected(drawn.error());
        auto img = quat::test::render_to_host(*g, graph, *hdr, extent, 8);
        if (!img) return std::unexpected(img.error());
        return centre_rgb(*img);
    };
    auto opaque = lit(0.0F);
    ASSERT_OK(opaque);
    auto glowing = lit(1.0F);
    ASSERT_OK(glowing);
    const glm::vec3 gain = *glowing - *opaque;
    EXPECT_GT(gain.g, 0.05F);
    EXPECT_GT(gain.g, 2.0F * gain.r);
    EXPECT_GT(gain.g, 2.0F * gain.b);
}
