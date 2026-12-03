// Parallax occlusion mapping on the GPU (R28).
//
//  - The march itself: parallax_probe.slang runs lib/parallax.slang over rays
//    against an analytic brick field; every hit (uv, depth, depth offset)
//    and self-shadow matches the CPU reference (engine/renderer/parallax.hpp).
//  - The GBuffer pass: a quad with a height map draws its relief at its
//    apparent depth (each pixel's depth reconstructs to a point on the height
//    surface), never in front of the polygon, with velocity that follows the
//    displaced point; with the scale at 0 it draws exactly the flat quad.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <expected>
#include <memory>
#include <numbers>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/asset/asset_manager.hpp"
#include "engine/asset/material_asset.hpp"
#include "engine/asset/material_parallax.hpp"
#include "engine/asset/mesh_asset.hpp"
#include "engine/asset/texture_asset.hpp"
#include "engine/asset/texture_data.hpp"
#include "engine/renderer/draw_batching.hpp"
#include "engine/renderer/mesh_pass.hpp"
#include "engine/renderer/parallax.hpp"
#include "engine/renderer/velocity.hpp"
#include "engine/rhi/compute_pipeline.hpp"
#include "engine/rhi/pipeline_cache.hpp"
#include "engine/rhi/render_graph.hpp"
#include "render/parallax_fixture.hpp"
#include "render/parallax_probe.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"
#include "support/render_readback.hpp"

namespace {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
namespace asset = engine::asset;
using engine::core::Error;
using quat::test::parallax::run_probe_entry;

// ---- The march: GPU vs CPU reference ------------------------------------------

struct ProbeRay {
    glm::vec3 dpdx, dpdy, normal, to_eye, to_light;
    glm::vec2 duvdx, duvdy, uv;
    r::ParallaxParams params;
};

[[nodiscard]] std::expected<std::vector<glm::vec4>, Error>
run_probe(quat::test::GpuContext& g, const std::vector<ProbeRay>& rays) {
    std::vector<glm::vec4> in;
    for (const ProbeRay& ray : rays) {
        in.emplace_back(ray.dpdx, ray.params.scale);
        in.emplace_back(ray.dpdy, ray.params.reference);
        in.emplace_back(ray.normal, ray.params.texels_per_uv);
        in.emplace_back(ray.to_eye, ray.params.lod);
        in.emplace_back(ray.to_light, ray.params.fade_with_lod ? 1.0F : 0.0F);
        in.emplace_back(ray.duvdx.x, ray.duvdx.y, ray.duvdy.x, ray.duvdy.y);
        in.emplace_back(ray.uv.x, ray.uv.y, 0.0F, 0.0F);
    }
    return run_probe_entry(g, "compute_main", in, rays.size(), 2);
}

// Rays over a brick wall (the plane z = 0, one uv unit = 1.6 m, pixel
// derivatives of a ~4 mm footprint, slightly sheared): views from head-on to
// 80 degrees off the normal in four azimuths, at many uvs, two reference
// planes, a sun from four directions.
std::vector<ProbeRay> brick_rays() {
    std::vector<ProbeRay> rays;
    const glm::vec3 dpdx(0.0040F, 0.0007F, 0.0F);
    const glm::vec3 dpdy(-0.0005F, 0.0042F, 0.0F);
    const float uv_per_m = 1.0F / 1.6F;
    for (int a = 0; a < 6; ++a) {
        const float tilt = glm::radians(10.0F + 14.0F * static_cast<float>(a));
        for (int az = 0; az < 4; ++az) {
            const float phi = 0.3F + static_cast<float>(az) * std::numbers::pi_v<float> * 0.5F;
            const glm::vec3 eye(std::sin(tilt) * std::cos(phi), std::sin(tilt) * std::sin(phi),
                                std::cos(tilt));
            for (int k = 0; k < 24; ++k) {
                ProbeRay ray;
                ray.dpdx = dpdx;
                ray.dpdy = dpdy;
                ray.duvdx = glm::vec2(dpdx) * uv_per_m;
                ray.duvdy = glm::vec2(dpdy) * uv_per_m;
                ray.normal = {0.0F, 0.0F, 1.0F};
                ray.to_eye = eye;
                ray.to_light = glm::normalize(glm::vec3(std::cos(phi + 1.0F * k), 0.4F, 0.6F));
                ray.uv = {0.013F + 0.0371F * static_cast<float>(k),
                          0.007F + 0.0213F * static_cast<float>(k * 7 % 24)};
                ray.params.uv = ray.uv;
                ray.params.scale = 0.0125F; // 2 cm of relief
                ray.params.reference = (k % 3 == 0) ? 0.5F : 0.0F;
                ray.params.texels_per_uv = 1024.0F;
                ray.params.lod = static_cast<float>(k % 5) * 0.4F;
                ray.params.fade_with_lod = true;
                rays.push_back(ray);
            }
        }
    }
    return rays;
}

TEST(GpuParallax, MarchMatchesTheCpuReference) {
    QUAT_REQUIRE_GPU(g);
    const std::vector<ProbeRay> rays = brick_rays();
    auto hits = run_probe(*g, rays);
    ASSERT_OK(hits);
    int matched = 0;
    int deep = 0;
    float worst_depth = 0.0F;
    for (std::size_t i = 0; i < rays.size(); ++i) {
        const ProbeRay& ray = rays[i];
        const r::ParallaxFrame f =
            r::parallax_frame(ray.dpdx, ray.dpdy, ray.duvdx, ray.duvdy, ray.normal);
        const r::ParallaxHit cpu =
            r::parallax_march(r::parallax_reference_bricks, f, ray.to_eye, ray.params);
        const float cpu_shadow = r::parallax_self_shadow(r::parallax_reference_bricks, f, cpu,
                                                         ray.to_light, ray.params);
        const glm::vec4 gpu0 = (*hits)[i * 2];
        const glm::vec4 gpu1 = (*hits)[i * 2 + 1];
        ASSERT_EQ(gpu1.w, 1.0F) << "ray " << i << ": the GPU frame is degenerate";
        ASSERT_TRUE(f.valid);
        EXPECT_NEAR(gpu1.z, cpu.scale, 1e-6F) << "ray " << i;
        const float d_depth = std::abs(gpu0.z - cpu.depth);
        worst_depth = std::max(worst_depth, d_depth);
        // A sample landing exactly on a crossing may take either side; the
        // secant puts both at the same hit, so even then the answers agree
        // to well under a step.
        const bool same = d_depth < 2e-3F && glm::length(glm::vec2(gpu0) - cpu.uv) < 2e-4F &&
                          std::abs(gpu0.w - cpu.travel) < 1e-4F &&
                          std::abs(gpu1.y - cpu_shadow) < 0.02F;
        matched += same ? 1 : 0;
        deep += cpu.depth > 0.3F ? 1 : 0;
        EXPECT_NEAR(gpu1.x, cpu.steps, 1.0F) << "ray " << i;
    }
    // The set exercises the joints (deep hits), not only brick faces.
    EXPECT_GT(deep, static_cast<int>(rays.size()) / 20);
    EXPECT_GE(matched, static_cast<int>(rays.size()) - 2) << "worst depth error " << worst_depth;
}

// ---- The GBuffer pass ------------------------------------------------------------

constexpr VkExtent2D k_extent{96, 96};
constexpr float k_scale = 0.05F;  // uv units; the quad spans 1 uv over 2 m: 10 cm deep
using quat::test::parallax::k_quad_m;
using quat::test::parallax::sampled_wave;
using quat::test::parallax::wave_texture;

struct Rig {
    asset::AssetManager assets;
    std::expected<asset::MeshAsset, Error> quad = std::unexpected(Error{});
    asset::AssetHandle<asset::TextureAsset> height;
    glm::mat4 view_proj{1.0F};
    glm::mat4 prev_view_proj{1.0F};
};

// The quad z = 0, x, y in [-1, 1] m, uv = (x + 1) / 2, (1 - y) / 2, facing +z,
// seen 35 degrees off its normal from 2.2 m.
void make_rig(quat::test::GpuContext& g, Rig& rig) {
    rig.quad = quat::test::parallax::upload_wave_quad(g);
    rig.height = rig.assets.load<asset::TextureAsset>("test/parallax_wave", [&](const auto&) {
        return asset::upload_texture_data(wave_texture(), g.allocator, g.transfer);
    });
    const glm::vec3 eye =
        2.2F * glm::vec3(std::sin(glm::radians(35.0F)), 0.0F, std::cos(glm::radians(35.0F)));
    const glm::mat4 proj = glm::perspective(glm::radians(50.0F), 1.0F, 0.1F, 20.0F);
    rig.view_proj = proj * glm::lookAt(eye, glm::vec3(0.0F), glm::vec3(0.0F, 1.0F, 0.0F));
    // Last frame's camera 5 cm to the side: velocity is the displaced point's.
    rig.prev_view_proj =
        proj * glm::lookAt(eye + glm::vec3(0.0F, 0.05F, 0.0F), glm::vec3(0.0F, 0.05F, 0.0F),
                           glm::vec3(0.0F, 1.0F, 0.0F));
}

struct Frame {
    std::vector<float> depth;      // per pixel, row-major
    std::vector<glm::vec2> velocity;
    std::vector<glm::ivec4> material;
    std::vector<int> albedo_a;     // the albedo's alpha: relief depth code
    bool relief_pipelines = false; // the pass built its relief twins
};

[[nodiscard]] std::expected<Frame, Error>
render(quat::test::GpuContext& g, Rig& rig, float scale, bool with_height,
       glm::vec3 to_sun = glm::vec3(0.3F, 0.5F, 0.8F), bool relief_enabled = true) {
    asset::PbrMaterialParams params;
    params.base_color_factor = {0.6F, 0.5F, 0.4F, 1.0F};
    params.metallic_factor = 0.0F;
    params.roughness_factor = 0.8F;
    asset::MaterialTextures textures;
    if (with_height) {
        params.flags |= asset::material_has_height;
        textures.height = rig.height;
    }
    params.parallax = {scale, 0.0F, 0.0F, 0.0F};
    auto material = asset::upload_material(params, textures, g.allocator, g.transfer);
    if (!material) return std::unexpected(material.error());
    auto pass = r::MeshPass::create(g.device, g.allocator, g.cache, g.transfer, g.shader_dir);
    if (!pass) return std::unexpected(pass.error());
    pass->set_sun(to_sun);
    pass->set_relief(relief_enabled);

    rhi::TransientImagePool pool(g.device, g.allocator);
    rhi::RenderGraph graph(pool);
    const r::DrawItem item{&*rig.quad, &*material, glm::mat4(1.0F)};
    const r::InstancedDrawList list = r::batch_draws({&item, 1});
    auto targets = pass->add_to_graph(graph, k_extent, rig.view_proj, list,
                                      r::ViewMotion{rig.prev_view_proj, glm::vec2(0.0F)});
    if (!targets) return std::unexpected(targets.error());

    const VkDeviceSize n = VkDeviceSize{k_extent.width} * k_extent.height;
    auto depth_buf = quat::test::host_readback_buffer(g.allocator, n * 4);
    if (!depth_buf) return std::unexpected(depth_buf.error());
    const VkBuffer dst = depth_buf->handle();
    const rhi::ResourceHandle depth = targets->depth;
    (void)graph.add_pass("test_depth_readback", rhi::PassType::transfer)
        .reads(depth, rhi::ResourceUsage::transfer_src)
        .execute([=](rhi::PassContext& ctx) {
            VkBufferImageCopy region{};
            region.imageSubresource = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 0, 1};
            region.imageExtent = {k_extent.width, k_extent.height, 1};
            vkCmdCopyImageToBuffer(ctx.cmd(), ctx.resolve(depth).image,
                                   VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst, 1, &region);
        });
    // The velocity target last: render_to_host compiles and runs the graph.
    const rhi::ResourceHandle velocity = targets->velocity;
    const rhi::ResourceHandle mat = targets->material;
    auto mat_buf = quat::test::host_readback_buffer(g.allocator, n * 4);
    if (!mat_buf) return std::unexpected(mat_buf.error());
    const VkBuffer mat_dst = mat_buf->handle();
    (void)graph.add_pass("test_material_readback", rhi::PassType::transfer)
        .reads(mat, rhi::ResourceUsage::transfer_src)
        .execute([=](rhi::PassContext& ctx) {
            VkBufferImageCopy region{};
            region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            region.imageExtent = {k_extent.width, k_extent.height, 1};
            vkCmdCopyImageToBuffer(ctx.cmd(), ctx.resolve(mat).image,
                                   VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, mat_dst, 1, &region);
        });
    const rhi::ResourceHandle alb = targets->albedo;
    auto alb_buf = quat::test::host_readback_buffer(g.allocator, n * 4);
    if (!alb_buf) return std::unexpected(alb_buf.error());
    const VkBuffer alb_dst = alb_buf->handle();
    (void)graph.add_pass("test_albedo_readback", rhi::PassType::transfer)
        .reads(alb, rhi::ResourceUsage::transfer_src)
        .execute([=](rhi::PassContext& ctx) {
            VkBufferImageCopy region{};
            region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            region.imageExtent = {k_extent.width, k_extent.height, 1};
            vkCmdCopyImageToBuffer(ctx.cmd(), ctx.resolve(alb).image,
                                   VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, alb_dst, 1, &region);
        });
    auto vel = quat::test::render_to_host(g, graph, velocity, k_extent, 4);
    if (!vel) return std::unexpected(vel.error());
    if (auto inv = depth_buf->invalidate_mapped(); !inv) return std::unexpected(inv.error());
    if (auto inv = mat_buf->invalidate_mapped(); !inv) return std::unexpected(inv.error());
    if (auto inv = alb_buf->invalidate_mapped(); !inv) return std::unexpected(inv.error());

    Frame out;
    out.relief_pipelines = pass->relief_pipelines_ready();
    out.depth.resize(n);
    std::memcpy(out.depth.data(), depth_buf->mapped(), n * 4);
    out.velocity.resize(n);
    out.material.resize(n);
    const auto* m = static_cast<const std::uint8_t*>(mat_buf->mapped());
    for (std::uint32_t y = 0; y < k_extent.height; ++y) {
        for (std::uint32_t x = 0; x < k_extent.width; ++x) {
            std::uint16_t h[2];
            std::memcpy(h, vel->at(x, y), sizeof(h));
            const std::size_t i = std::size_t{y} * k_extent.width + x;
            out.velocity[i] = {glm::unpackHalf1x16(h[0]), glm::unpackHalf1x16(h[1])};
            out.material[i] = {m[i * 4], m[i * 4 + 1], m[i * 4 + 2], m[i * 4 + 3]};
        }
    }
    out.albedo_a.resize(n);
    const auto* a = static_cast<const std::uint8_t*>(alb_buf->mapped());
    for (std::size_t i = 0; i < n; ++i) out.albedo_a[i] = a[i * 4 + 3];
    return out;
}

// The world point the depth buffer holds at pixel (x, y).
glm::vec3 unproject(const glm::mat4& view_proj, std::uint32_t x, std::uint32_t y, float depth) {
    const glm::vec4 ndc((static_cast<float>(x) + 0.5F) / static_cast<float>(k_extent.width) * 2.0F - 1.0F,
                        (static_cast<float>(y) + 0.5F) / static_cast<float>(k_extent.height) * 2.0F - 1.0F,
                        depth, 1.0F);
    const glm::vec4 w = glm::inverse(view_proj) * ndc;
    return glm::vec3(w) / w.w;
}

TEST(GpuParallax, GBufferDrawsTheReliefAtItsApparentDepth) {
    QUAT_REQUIRE_GPU(g);
    Rig rig;
    make_rig(*g, rig);
    ASSERT_OK(rig.quad);
    ASSERT_TRUE(rig.height.is_loaded());
    auto flat = render(*g, rig, 0.0F, true);
    ASSERT_OK(flat);
    auto relief = render(*g, rig, k_scale, true);
    ASSERT_OK(relief);

    const float depth_m = k_scale * k_quad_m; // 10 cm
    int covered = 0;
    int recessed = 0;
    int on_surface = 0;
    int velocity_ok = 0;
    for (std::uint32_t y = 8; y < k_extent.height - 8; ++y) {
        for (std::uint32_t x = 8; x < k_extent.width - 8; ++x) {
            const std::size_t i = std::size_t{y} * k_extent.width + x;
            const float d0 = flat->depth[i];
            const float d1 = relief->depth[i];
            if (d0 >= 1.0F) continue;
            const glm::vec3 polygon = unproject(rig.view_proj, x, y, d0);
            // Away from the quad's edges, where the displaced ray can leave it.
            if (std::abs(polygon.x) > 0.8F || std::abs(polygon.y) > 0.8F) continue;
            ++covered;
            // Conservative: never in front of the polygon.
            ASSERT_GE(d1, d0) << x << "," << y;
            const glm::vec3 p = unproject(rig.view_proj, x, y, d1);
            if (p.z < -0.01F) ++recessed;
            // On the height surface: z = -(1 - H(u)) x 10 cm at the hit's u.
            const float u = (p.x + 1.0F) * 0.5F;
            const float expected_z = -(1.0F - sampled_wave(u)) * depth_m;
            if (std::abs(p.z - expected_z) < 0.006F) ++on_surface;
            // Velocity is the displaced point's reprojection.
            const glm::vec2 v =
                r::surface_velocity(p, p, rig.view_proj, rig.prev_view_proj);
            if (glm::length(v - relief->velocity[i]) < 2e-3F) ++velocity_ok;
        }
    }
    ASSERT_GT(covered, 1000);
    EXPECT_GT(recessed, covered / 3) << "the relief is not drawn deeper than the polygon";
    EXPECT_GE(on_surface, covered * 95 / 100) << "of " << covered;
    EXPECT_GE(velocity_ok, covered * 98 / 100) << "of " << covered;
}

// No relief: scale 0, or no height map bound: exactly the flat quad (depth,
// velocity, and the material target's alpha 1: no self-shadow).
TEST(GpuParallax, WithoutReliefTheQuadDrawsFlat) {
    QUAT_REQUIRE_GPU(g);
    Rig rig;
    make_rig(*g, rig);
    ASSERT_OK(rig.quad);
    auto plain = render(*g, rig, 0.0F, false);
    ASSERT_OK(plain);
    auto zero = render(*g, rig, 0.0F, true);
    ASSERT_OK(zero);
    auto no_map = render(*g, rig, k_scale, false);
    ASSERT_OK(no_map);
    EXPECT_EQ(zero->depth, plain->depth);
    EXPECT_EQ(no_map->depth, plain->depth);
    EXPECT_EQ(no_map->velocity, plain->velocity);
    for (const glm::ivec4& m : plain->material) {
        if (m.a != 0) ASSERT_EQ(m.a, 255);
    }
}

// The parallax.enabled render setting off: a relief material draws exactly
// the flat quad (the plain pipeline: depth, velocity and alpha 1).
TEST(GpuParallax, ReliefSettingOffDrawsFlat) {
    QUAT_REQUIRE_GPU(g);
    Rig rig;
    make_rig(*g, rig);
    ASSERT_OK(rig.quad);
    auto plain = render(*g, rig, 0.0F, false);
    ASSERT_OK(plain);
    auto off = render(*g, rig, k_scale, true, glm::vec3(-1.0F, 0.0F, 0.25F), false);
    ASSERT_OK(off);
    EXPECT_EQ(off->depth, plain->depth);
    EXPECT_EQ(off->velocity, plain->velocity);
    for (const glm::ivec4& m : off->material) {
        if (m.a != 0) ASSERT_EQ(m.a, 255);
    }
    // The same material with the setting on draws its relief.
    auto on = render(*g, rig, k_scale, true, glm::vec3(-1.0F, 0.0F, 0.25F), true);
    ASSERT_OK(on);
    EXPECT_NE(on->depth, plain->depth);
}

// The relief's depth rides in the albedo's alpha (#459, relief_depth_encode):
// lighting weighs it against the cascade texel to fade the soft self-shadow.
// Flat surfaces write code 255 (no relief); relief pixels a code in
// 128..254 (coverage kept) decoding to the 10 cm relief, or a shallower one
// (255 once gone) where it fades out with the mip level.
TEST(GpuParallax, ReliefDepthRidesInTheAlbedoAlpha) {
    QUAT_REQUIRE_GPU(g);
    Rig rig;
    make_rig(*g, rig);
    ASSERT_OK(rig.quad);
    const auto decode = [](int code) {
        return 0.001F * std::exp2(static_cast<float>(code - 128) / 126.0F * std::log2(1000.0F));
    };
    auto plain = render(*g, rig, 0.0F, false);
    ASSERT_OK(plain);
    auto relief = render(*g, rig, k_scale, true);
    ASSERT_OK(relief);
    const float depth_m = k_scale * k_quad_m; // 10 cm
    std::size_t covered = 0;
    std::size_t full = 0;
    for (std::size_t i = 0; i < plain->albedo_a.size(); ++i) {
        if (plain->material[i].a != 0) ASSERT_EQ(plain->albedo_a[i], 255) << i;
        if (relief->material[i].a == 0) continue;
        ++covered;
        const int code = relief->albedo_a[i];
        ASSERT_GE(code, 128) << i;
        if (code == 255) continue; // faded out with the mip level: no relief
        ASSERT_LE(decode(code), depth_m * 1.03F) << i;
        if (std::abs(decode(code) / depth_m - 1.0F) < 0.03F) ++full;
    }
    ASSERT_GT(covered, 0U);
    EXPECT_GT(full, covered * 9 / 10) << "most of the quad marches the full 10 cm";
}

// A height map still loading (#459): the material draws flat, not relief
// marched against the 1x1 white fallback (which would shift it by the
// reference plane and swim until the map arrives), but its relief pipelines
// are already built, so the frame the map arrives does not compile them.
// Once the map has loaded, the same material draws its relief.
TEST(GpuParallax, PendingHeightMapDrawsFlat) {
    QUAT_REQUIRE_GPU(g);
    Rig rig;
    make_rig(*g, rig);
    ASSERT_OK(rig.quad);
    ASSERT_TRUE(rig.height.is_loaded());
    auto plain = render(*g, rig, 0.0F, false);
    ASSERT_OK(plain);
    EXPECT_FALSE(plain->relief_pipelines); // no relief material: never built

    const asset::AssetHandle<asset::TextureAsset> loaded = rig.height;
    auto slot = std::make_shared<asset::AssetSlot<asset::TextureAsset>>();
    slot->state.store(asset::AssetState::loading);
    rig.height = asset::AssetHandle<asset::TextureAsset>(slot);
    auto pending = render(*g, rig, k_scale, true);
    ASSERT_OK(pending);
    EXPECT_EQ(pending->depth, plain->depth);
    EXPECT_EQ(pending->velocity, plain->velocity);
    EXPECT_TRUE(pending->relief_pipelines);

    rig.height = loaded;
    auto relief = render(*g, rig, k_scale, true);
    ASSERT_OK(relief);
    EXPECT_NE(relief->depth, plain->depth);
}

// The self-shadow's alpha codec (lib/relief_shadow.slang): every shadow is
// written a quarter code above one of the codes 128..255, so any float ->
// UNORM rounding (nearest, truncation, either neighbour) stores a code >= 128
// and coverage (a >= 0.5) holds; full shadow is code 128. Every stored code
// decodes exactly: 128 -> 0, 255 -> 1, linear between.
TEST(GpuParallax, SelfShadowCodecStaysOnWholeCodes) {
    QUAT_REQUIRE_GPU(g);
    std::vector<glm::vec4> in;
    const int n_shadow = 1001;
    for (int i = 0; i < n_shadow; ++i) {
        in.emplace_back(static_cast<float>(i) / static_cast<float>(n_shadow - 1), 0.0F, 0.0F,
                        0.0F);
    }
    for (int code = 128; code <= 255; ++code) {
        in.emplace_back(0.0F, static_cast<float>(code) / 255.0F, 0.0F, 0.0F);
    }
    auto out = run_probe_entry(*g, "codec_main", in, in.size(), 1);
    ASSERT_OK(out);
    for (int i = 0; i < n_shadow; ++i) {
        const float stored = (*out)[static_cast<std::size_t>(i)].x; // encode(s) x 255
        const float s = in[static_cast<std::size_t>(i)].x;
        // The value written lies in [code, code + 0.5): neither neighbour of
        // it (code or code + 1, both >= 128) can break coverage.
        const float code = std::floor(stored);
        EXPECT_GE(code, 128.0F) << "shadow " << s;
        EXPECT_LE(stored, 255.0F) << "shadow " << s;
        if (code < 255.0F) {
            EXPECT_NEAR(stored - code, 0.25F, 1e-3F) << "shadow " << s;
        }
        // The shader's floor(x + 0.5): ties (s = 0.5 is 63.5) round up.
        EXPECT_EQ(code, 128.0F + std::floor(127.0F * s + 0.5F)) << "shadow " << s;
    }
    EXPECT_NEAR((*out)[0].x, 128.25F, 1e-3F); // full shadow: code 128
    for (int code = 128; code <= 255; ++code) {
        const float decoded = (*out)[static_cast<std::size_t>(n_shadow + code - 128)].y;
        EXPECT_NEAR(decoded, static_cast<float>(code - 128) / 127.0F, 1e-6F) << "code " << code;
    }
    EXPECT_EQ((*out)[static_cast<std::size_t>(n_shadow)].y, 0.0F);        // code 128
    EXPECT_EQ((*out)[static_cast<std::size_t>(n_shadow + 127)].y, 1.0F);  // code 255
}

// The self-shadow rides in the material target's alpha (lib/relief_shadow
// .slang): some relief pixels are shadowed by the wave crests under a grazing
// sun across the wave (14 degrees up), the deepest fully (code 128 + 1/4,
// stored as 128 or 129), and every covered pixel keeps alpha >= 128 (coverage). A
// high sun leaves the gentle wave unshadowed.
TEST(GpuParallax, SelfShadowStaysInTheCoverageChannel) {
    QUAT_REQUIRE_GPU(g);
    Rig rig;
    make_rig(*g, rig);
    ASSERT_OK(rig.quad);
    auto relief = render(*g, rig, k_scale, true, glm::vec3(-1.0F, 0.0F, 0.25F));
    ASSERT_OK(relief);
    auto high_sun = render(*g, rig, k_scale, true, glm::vec3(0.0F, 0.0F, 1.0F));
    ASSERT_OK(high_sun);
    for (std::size_t i = 0; i < high_sun->material.size(); ++i) {
        if (high_sun->depth[i] < 1.0F) ASSERT_GE(high_sun->material[i].a, 250);
    }
    int shadowed = 0;
    int full = 0;
    for (std::size_t i = 0; i < relief->material.size(); ++i) {
        if (relief->depth[i] >= 1.0F) continue;
        const int a = relief->material[i].a;
        ASSERT_GE(a, 128);
        shadowed += a < 250 ? 1 : 0;
        // Full shadow writes code 128 + 0.25: 128, or 129 on a driver that
        // rounds up.
        full += a <= 129 ? 1 : 0;
    }
    EXPECT_GT(shadowed, 50);
    EXPECT_GT(full, 0) << "no fully self-shadowed pixel: the code-128 case is untested";
}

} // namespace
