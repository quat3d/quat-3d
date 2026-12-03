// R15.2: the radiance cache reaches the passes drawn over the deferred
// image — transparents, particles, froxel fog, the ocean and precipitation
// (lib/gi_lookup.slang). Each reads a cache filled with known light
// (gi_synthetic_cache.hpp), so the expected values are exact: where the
// cache covers a surface or a medium its light replaces the sky's, the
// cache's intensity scales it (a change only the cache can cause), and
// beyond the cache nothing changes.

#include <cmath>
#include <cstdint>
#include <cstring>
#include <expected>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include "engine/asset/hdr_decode.hpp"
#include "engine/asset/material_asset.hpp"
#include "engine/asset/mesh_asset.hpp"
#include "engine/renderer/fog_pass.hpp"
#include "engine/renderer/hdri_environment.hpp"
#include "engine/renderer/mesh_pass.hpp"
#include "engine/renderer/particle_pass.hpp"
#include "engine/renderer/particles.hpp"
#include "engine/renderer/probe_volume.hpp"
#include "engine/renderer/transparent_pass.hpp"
#include "engine/rhi/render_graph.hpp"
#include "render/gi_synthetic_cache.hpp"
#include "render/occlusion_fixtures.hpp"
#include "render/particle_harness.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"
#include "support/render_readback.hpp"

namespace {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
namespace asset = engine::asset;
namespace occ = quat::test::occlusion;
using engine::core::Error;
using quat::test::gi::UploadTracer;

constexpr VkExtent2D k_extent{64, 64};
constexpr float      k_pi = 3.14159265F;

// A cache of constant light `a` around `centre` (intensity in `s`), added to
// `graph`; nothing (GI off) without `a`.
struct Cache {
    std::optional<r::ProbeVolume> probes;
    std::unique_ptr<UploadTracer> tracer;
};

std::expected<r::RadianceCacheView, Error> add_cache(quat::test::GpuContext& g, rhi::RenderGraph& graph,
                                                     Cache& cache, std::optional<glm::vec3> a,
                                                     const glm::vec3& centre, float intensity) {
    if (!a) return r::RadianceCacheView{};
    auto probes = r::ProbeVolume::create(g.device, g.allocator, g.cache, g.shader_dir, 1);
    if (!probes) return std::unexpected(probes.error());
    cache.probes.emplace(std::move(*probes));
    cache.tracer = std::make_unique<UploadTracer>(g, quat::test::gi::constant_light(*a));
    return quat::test::gi::add_synthetic_cache(graph, *cache.probes, *cache.tracer,
                                               quat::test::gi::synthetic_gi(intensity), centre);
}

// Colour and depth targets cleared to `color` and `depth`.
struct Targets {
    rhi::ResourceHandle hdr;
    rhi::ResourceHandle depth;
};

Targets clear_targets(rhi::RenderGraph& graph, VkExtent2D extent, glm::vec4 color, float depth) {
    Targets t;
    t.hdr = graph.create_transient_image("hdr", r::hdr_color_format, extent,
                                         VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                                             VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                                             VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    t.depth = graph.create_transient_image("depth", r::gbuffer_depth_format, extent,
                                           VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT |
                                               VK_IMAGE_USAGE_SAMPLED_BIT |
                                               VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    (void)graph.add_pass("clear", rhi::PassType::transfer)
        .writes(t.hdr, rhi::ResourceUsage::transfer_dst)
        .writes(t.depth, rhi::ResourceUsage::transfer_dst)
        .execute([t, color, depth](rhi::PassContext& ctx) {
            const VkClearColorValue c{{color.r, color.g, color.b, color.a}};
            const VkImageSubresourceRange cr{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            vkCmdClearColorImage(ctx.cmd(), ctx.resolve(t.hdr).image,
                                 VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &c, 1, &cr);
            const VkClearDepthStencilValue d{depth, 0};
            const VkImageSubresourceRange dr{VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
            vkCmdClearDepthStencilImage(ctx.cmd(), ctx.resolve(t.depth).image,
                                        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &d, 1, &dr);
        });
    return t;
}

float relative_error(float got, float want) { return std::abs(got - want) / std::max(std::abs(want), 1e-6F); }

// ---- particles ----------------------------------------------------------------

// One still, lit, additive particle at `p`, seen from the origin down -Z.
std::expected<glm::vec3, Error> lit_particle(quat::test::GpuContext& g, const glm::vec3& p,
                                             std::optional<glm::vec3> a, float intensity) {
    auto pass = r::ParticlePass::create(g.device, g.allocator, g.cache, g.transfer, g.shader_dir, 1, 256);
    if (!pass) return std::unexpected(pass.error());
    quat::test::TestEmitter e;
    e.settings.max_particles = 4;
    e.settings.rate = 0.0F;
    e.settings.burst_count = 1;
    e.settings.lifetime = {100.0F, 100.0F};
    e.settings.speed = {0.0F, 0.0F};
    e.settings.gravity = glm::vec3(0.0F);
    e.settings.size = {0.2F * -p.z, 0.2F * -p.z}; // the same size on screen at any distance
    e.settings.color_keys = 1;
    e.settings.color_curve[0] = {0.0F, glm::vec4(0.5F, 0.5F, 0.5F, 1.0F)};
    e.settings.blend = r::ParticleBlend::additive;
    e.settings.lighting = r::ParticleLighting::lit;
    e.settings.soft_distance = 0.0F;
    e.world = glm::translate(glm::mat4(1.0F), p);
    e.settings = r::sanitize(e.settings);
    r::ParticleEmitterInput in = e.input(1.0F / 60.0F);
    const quat::test::Camera cam = quat::test::look_at({0.0F, 0.0F, 0.0F}, {0.0F, 0.0F, -1.0F});

    rhi::TransientImagePool pool(g.device, g.allocator);
    rhi::RenderGraph graph(pool);
    const Targets t = clear_targets(graph, k_extent, {0.0F, 0.0F, 0.0F, 1.0F}, 1.0F);
    Cache cache;
    auto gi = add_cache(g, graph, cache, a, glm::vec3(0.0F), intensity);
    if (!gi) return std::unexpected(gi.error());
    r::ParticleTargets targets;
    targets.depth = t.depth;
    targets.hdr = t.hdr;
    targets.gi = *gi;
    auto out = pass->add_to_graph(graph, 0, quat::test::make_frame({&in, 1}, cam, 1.0F / 60.0F, k_extent),
                                  targets);
    if (!out) return std::unexpected(out.error());
    auto img = quat::test::render_to_host(g, graph, t.hdr, k_extent, 8);
    if (!img) return std::unexpected(img.error());
    return glm::vec3(img->rgba16f(32, 32));
}

TEST(GpuGiForward, LitParticlesTakeTheCachesMeanRadiance) {
    QUAT_REQUIRE_GPU(g);
    // Lit: albedo x (ambient + sun / pi); the default light has ambient 0.03
    // and a white sun of intensity 1.
    const glm::vec3 near{0.0F, 0.0F, -5.0F};
    const glm::vec3 a{0.6F, 0.4F, 0.2F};
    auto off = lit_particle(*g, near, std::nullopt, 1.0F);
    ASSERT_OK(off);
    auto on = lit_particle(*g, near, a, 1.0F);
    ASSERT_OK(on);
    auto half = lit_particle(*g, near, a, 0.5F);
    ASSERT_OK(half);
    // The centre pixel also carries the flipbook disc's coverage there, the
    // same in every render: compare each with the render without the cache.
    for (int c = 0; c < 3; ++c) {
        const float lit_off = 0.03F + 1.0F / k_pi;
        EXPECT_LT(relative_error((*on)[c] / (*off)[c], (a[c] + 1.0F / k_pi) / lit_off), 0.01F) << c;
        EXPECT_LT(relative_error((*half)[c] / (*off)[c], (0.5F * a[c] + 1.0F / k_pi) / lit_off), 0.01F)
            << c;
    }
    // Beyond the cache (22 m across around the camera) the flat ambient.
    auto far = lit_particle(*g, {0.0F, 0.0F, -40.0F}, a, 1.0F);
    ASSERT_OK(far);
    auto far_off = lit_particle(*g, {0.0F, 0.0F, -40.0F}, std::nullopt, 1.0F);
    ASSERT_OK(far_off);
    EXPECT_LT(relative_error(far->r, far_off->r), 0.01F);
}

// ---- transparents --------------------------------------------------------------

// A 2 x 2 m pane facing the camera at `z` (camera at the origin, looking
// down -Z) with material `params`, drawn by the transparent pass over a
// black image; the centre pixel.
std::expected<glm::vec3, Error> pane(quat::test::GpuContext& g, float z,
                                     const asset::PbrMaterialParams& params,
                                     std::optional<glm::vec3> a, float intensity,
                                     r::IblViewSet ibl = {}) {
    auto pass = r::TransparentPass::create(g.device, g.allocator, g.cache, g.transfer, g.shader_dir);
    if (!pass) return std::unexpected(pass.error());
    auto mesh = occ::upload_box(g, {-1.0F, -1.0F, z - 0.02F}, {1.0F, 1.0F, z + 0.02F});
    if (!mesh) return std::unexpected(mesh.error());
    auto material = asset::upload_material(params, asset::MaterialTextures{}, g.allocator, g.transfer);
    if (!material) return std::unexpected(material.error());
    const occ::Camera cam = occ::look_at({0.0F, 0.0F, 0.0F}, {0.0F, 0.0F, -1.0F});
    r::DirectionalLightParams light;
    light.direction = {0.0F, 1.0F, 0.0F, 0.0F};
    light.color = {1.0F, 1.0F, 1.0F, 0.0F}; // no sun: the ambient alone
    light.ambient = {0.3F, 0.3F, 0.3F, 0.0F};

    rhi::TransientImagePool pool(g.device, g.allocator);
    rhi::RenderGraph graph(pool);
    const Targets t = clear_targets(graph, k_extent, {0.0F, 0.0F, 0.0F, 1.0F}, 1.0F);
    Cache cache;
    auto gi = add_cache(g, graph, cache, a, glm::vec3(0.0F), intensity);
    if (!gi) return std::unexpected(gi.error());
    const r::DrawItem item{&*mesh, &*material, glm::mat4(1.0F)};
    if (auto ok = pass->add_to_graph(graph, t.hdr, t.depth, k_extent, cam.view_proj, light,
                                     cam.position, std::span(&item, 1), ibl, {}, 1.0F, {}, *gi);
        !ok) {
        return std::unexpected(ok.error());
    }
    auto img = quat::test::render_to_host(g, graph, t.hdr, k_extent, 8);
    if (!img) return std::unexpected(img.error());
    return glm::vec3(img->rgba16f(32, 32));
}

TEST(GpuGiForward, BlendedSurfacesTakeTheCachesIrradiance) {
    QUAT_REQUIRE_GPU(g);
    asset::PbrMaterialParams params;
    params.base_color_factor = {0.8F, 0.8F, 0.8F, 1.0F}; // opaque blend: its own light only
    params.metallic_factor = 0.0F;
    params.roughness_factor = 1.0F;
    params.flags = asset::material_blend;
    const glm::vec3 a{0.5F, 0.25F, 0.125F};
    auto off = pane(*g, -4.0F, params, std::nullopt, 1.0F);
    ASSERT_OK(off);
    auto on = pane(*g, -4.0F, params, a, 1.0F);
    ASSERT_OK(on);
    auto half = pane(*g, -4.0F, params, a, 0.5F);
    ASSERT_OK(half);
    auto far = pane(*g, -40.0F, params, a, 1.0F);
    ASSERT_OK(far);
    for (int c = 0; c < 3; ++c) {
        // Diffuse: albedo x E / pi (the flat ambient without the cache).
        EXPECT_LT(relative_error((*off)[c], 0.8F * 0.3F), 0.01F) << c;
        EXPECT_LT(relative_error((*on)[c], 0.8F * a[c]), 0.01F) << c;
        EXPECT_LT(relative_error((*half)[c], 0.8F * 0.5F * a[c]), 0.01F) << c;
        EXPECT_LT(relative_error((*far)[c], 0.8F * 0.3F), 0.01F) << c;
    }
}

// A uniform sky of radiance `s` baked into an HDRI environment.
std::expected<r::HdriEnvironment, Error> uniform_sky(quat::test::GpuContext& g, float s) {
    constexpr std::uint32_t w = 32;
    constexpr std::uint32_t h = 16;
    asset::HdrImage pano;
    pano.width = w;
    pano.height = h;
    pano.pixels = asset::PixelBuffer::allocate(asset::hdr_decoded_bytes(w, h));
    auto* px = reinterpret_cast<float*>(pano.pixels.data());
    for (std::uint32_t i = 0; i < w * h * 3; ++i) px[i] = s;
    auto env = r::HdriEnvironment::create(g.device, g.allocator, g.cache, g.shader_dir);
    if (!env) return std::unexpected(env.error());
    if (auto ok = env->set_image(pano, g.transfer); !ok) return std::unexpected(ok.error());
    rhi::RenderGraph bake;
    if (auto b = env->add_bake_to_graph(bake, {}); !b) return std::unexpected(b.error());
    if (auto c = bake.compile(); !c) return std::unexpected(c.error());
    auto ran = quat::test::submit_and_wait(g.device, [&](VkCommandBuffer cmd) { bake.execute(cmd); });
    if (!ran) return std::unexpected(ran.error());
    return std::move(*env);
}

TEST(GpuGiForward, GlassReflectionIsNormalisedByTheCache) {
    QUAT_REQUIRE_GPU(g);
    // Black glass shows only the environment's reflection: the prefiltered
    // sky times the split-sum terms, times the cache's normalisation where
    // it covers the glass (Lazarov 2013): its irradiance over the sky's,
    // at most 1, whatever the cache's intensity.
    constexpr float s = 2.0F;
    auto env = uniform_sky(*g, s);
    ASSERT_OK(env);
    asset::PbrMaterialParams glass;
    glass.base_color_factor = {0.0F, 0.0F, 0.0F, 1.0F};
    glass.metallic_factor = 0.0F;
    glass.roughness_factor = 0.3F;
    glass.transmission_factor = 1.0F;
    glass.flags = asset::material_transmission;
    auto off = pane(*g, -4.0F, glass, std::nullopt, 1.0F, env->views());
    ASSERT_OK(off);
    ASSERT_GT(off->g, 1e-3F) << "the glass reflects the sky";
    auto quarter = pane(*g, -4.0F, glass, glm::vec3(0.25F * s), 1.0F, env->views());
    ASSERT_OK(quarter);
    auto quarter_half = pane(*g, -4.0F, glass, glm::vec3(0.25F * s), 0.5F, env->views());
    ASSERT_OK(quarter_half);
    auto bright = pane(*g, -4.0F, glass, glm::vec3(4.0F * s), 1.0F, env->views());
    ASSERT_OK(bright);
    // The baked irradiance of a uniform sky is the sky's radiance to within
    // the bake's precision (2 %).
    EXPECT_NEAR(quarter->g / off->g, 0.25F, 0.02F);
    EXPECT_NEAR(quarter_half->g / off->g, 0.25F, 0.02F);
    EXPECT_NEAR(bright->g / off->g, 1.0F, 0.01F);
}

} // namespace
