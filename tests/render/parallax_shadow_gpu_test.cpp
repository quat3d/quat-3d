// The parallax occlusion shadow casters on the GPU (R28,
// shadow_material.slang fragment_parallax / fragment_parallax_dithered,
// ShadowPass CasterKind::relief): the wave quad (render/parallax_fixture.hpp)
// rendered into one CPU-fitted cascade under a sun across the wave.
//
//  - Every texel's depth is the relief's: never nearer the sun than the flat
//    caster's, and it unprojects to a point on the height surface (the
//    march along the light ray, checked against the CPU's filtered wave).
//  - With the parallax.enabled setting off (ShadowPass::set_relief(false))
//    or a height scale of 0, the cascade is bit-identical to the flat caster.
//  - A MASK relief material is cut out at the displaced uv, not the
//    polygon's.
//  - A caster in its shadow_distance fade draws with the dithered twin: a
//    subset of the full relief's texels, at the same depths.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <expected>
#include <memory>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/asset/asset_manager.hpp"
#include "engine/asset/material_asset.hpp"
#include "engine/asset/material_parallax.hpp"
#include "engine/asset/texture_asset.hpp"
#include "engine/renderer/csm.hpp"
#include "engine/renderer/draw_batching.hpp"
#include "engine/renderer/instance_cull.hpp"
#include "engine/renderer/instance_lod.hpp"
#include "engine/renderer/shadow_pass.hpp"
#include "engine/rhi/render_graph.hpp"
#include "render/parallax_fixture.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"
#include "support/render_readback.hpp"

namespace {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
namespace asset = engine::asset;
namespace px = quat::test::parallax;
using engine::core::Error;

constexpr float k_scale = 0.05F;                      // uv units: 10 cm of relief
constexpr float k_depth_m = k_scale * px::k_quad_m;   // 0.1 m
// Toward the sun: 33 degrees off the quad's normal, across the wave (along
// -x, so the march runs along u) and a little up.
const glm::vec3 k_to_light = glm::normalize(glm::vec3(-0.55F, 0.15F, 0.82F));
// A lower sun (about 60 degrees off the normal) for the MASK test: the
// displaced uv lands up to ~0.08 uv from the polygon's, a good part of a
// stripe.
const glm::vec3 k_low_sun = glm::normalize(glm::vec3(-0.85F, 0.1F, 0.5F));
const glm::vec3 k_eye(0.4F, 0.3F, 3.0F);

struct Cascade {
    std::vector<float> depth; // cascade 0, row-major; 1 = not written
    glm::mat4 view_proj{1.0F};
    float depth_range = 0.0F; // world distance spanned by depth 0..1
    bool relief_casters = false; // the pass built its relief caster pipelines
};

struct Scene {
    explicit Scene(quat::test::GpuContext& context) : g(context) {}

    quat::test::GpuContext& g;
    asset::AssetManager assets;
    asset::MeshAsset quad;
    asset::AssetHandle<asset::TextureAsset> height;
    asset::AssetHandle<asset::TextureAsset> stripes;

    [[nodiscard]] std::expected<asset::MaterialAsset, Error>
    material(float scale, bool with_height, bool masked) {
        asset::PbrMaterialParams params;
        params.base_color_factor = {0.6F, 0.5F, 0.4F, 1.0F};
        asset::MaterialTextures textures;
        if (with_height) {
            params.flags |= asset::material_has_height;
            textures.height = height;
        }
        if (masked) {
            params.flags |= asset::material_alpha_mask | asset::material_has_base_color;
            params.alpha_cutoff = 0.5F;
            textures.base_color = stripes;
        }
        params.parallax = {scale, 0.0F, 0.0F, 0.0F};
        return asset::upload_material(params, textures, g.allocator, g.transfer);
    }

    // The quad cast into one cascade, relief on or off, drawn up to
    // `shadow_distance` (0: no limit).
    [[nodiscard]] std::expected<Cascade, Error>
    render(const asset::MaterialAsset& mat, bool relief, float shadow_distance = 0.0F,
           glm::vec3 to_light = k_to_light) {
        auto shadow = r::ShadowPass::create(g.device, g.allocator, g.cache, g.shader_dir);
        if (!shadow) return std::unexpected(shadow.error());
        shadow->set_relief(relief);
        shadow->set_lod(r::LodSettings{}, 0, 720.0F, 0);
        r::CsmSettings csm;
        csm.gpu_depth_bounds = false; // CPU-fitted: the cascade is read back below
        csm.cascade_count = 1;
        csm.max_distance = 8.0F;
        csm.caster_distance = 10.0F;
        const r::CsmView view{glm::lookAt(k_eye, glm::vec3(0.0F), glm::vec3(0.0F, 1.0F, 0.0F)),
                              glm::perspective(glm::radians(50.0F), 1.0F, 0.1F, 20.0F),
                              to_light};
        const r::DrawItem item{&quad, &mat, glm::mat4(1.0F)};
        r::InstancedDrawList list = r::batch_draws({&item, 1});
        for (r::InstancedDraw& d : list.draws) d.shadow_distance = shadow_distance;

        rhi::TransientImagePool pool(g.device, g.allocator);
        rhi::RenderGraph graph(pool);
        auto out = shadow->add_to_graph(graph, view, csm, nullptr, list);
        if (!out) return std::unexpected(out.error());
        const VkFormat format = shadow->shared().format();
        const std::uint32_t texel_bytes = format == VK_FORMAT_D16_UNORM ? 2U : 4U;
        const std::size_t n = std::size_t{r::shadow_map_size} * r::shadow_map_size;
        auto map_host = quat::test::host_readback_buffer(g.allocator, n * texel_bytes);
        if (!map_host) return std::unexpected(map_host.error());
        auto cascades_host = quat::test::host_readback_buffer(g.allocator, sizeof(r::GpuCascades));
        if (!cascades_host) return std::unexpected(cascades_host.error());
        const VkBuffer map_dst = map_host->handle();
        const VkBuffer cascades_dst = cascades_host->handle();
        const rhi::ResourceHandle map = out->shadow_map;
        const rhi::ResourceHandle cascades = out->cascades;
        (void)graph.add_pass("test_relief_cascade", rhi::PassType::transfer)
            .reads(map, rhi::ResourceUsage::transfer_src)
            .reads(cascades, rhi::ResourceUsage::transfer_src)
            .execute([=](rhi::PassContext& ctx) {
                VkBufferImageCopy region{};
                region.imageSubresource = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 0, 1};
                region.imageExtent = {r::shadow_map_size, r::shadow_map_size, 1};
                vkCmdCopyImageToBuffer(ctx.cmd(), ctx.resolve(map).image,
                                       VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, map_dst, 1, &region);
                const VkBufferCopy copy{0, 0, sizeof(r::GpuCascades)};
                vkCmdCopyBuffer(ctx.cmd(), ctx.resolve(cascades).buffer, cascades_dst, 1, &copy);
            });
        if (auto c = graph.compile(); !c) return std::unexpected(c.error());
        auto done = quat::test::submit_and_wait(g.device, [&](VkCommandBuffer cmd) {
            graph.execute(cmd);
            quat::test::transfer_to_host_barrier(cmd);
        });
        if (!done) return std::unexpected(done.error());

        Cascade c;
        c.relief_casters = shadow->relief_casters_ready();
        (void)map_host->invalidate_mapped();
        (void)cascades_host->invalidate_mapped();
        r::GpuCascades fitted;
        std::memcpy(&fitted, cascades_host->mapped(), sizeof(fitted));
        c.view_proj = fitted.view_proj[0];
        c.depth_range = fitted.depth_range.x;
        c.depth.resize(n);
        const auto* bytes = static_cast<const unsigned char*>(map_host->mapped());
        for (std::size_t i = 0; i < n; ++i) {
            if (format == VK_FORMAT_D16_UNORM) {
                std::uint16_t d = 0;
                std::memcpy(&d, bytes + i * 2, sizeof(d));
                c.depth[i] = static_cast<float>(d) / 65535.0F;
            } else {
                std::memcpy(&c.depth[i], bytes + i * 4, sizeof(float));
            }
        }
        return c;
    }
};

// The world point of cascade texel `i` at depth `d`.
glm::vec3 unproject(const Cascade& c, std::size_t i, float d) {
    const auto size = static_cast<float>(r::shadow_map_size);
    const float x = static_cast<float>(i % r::shadow_map_size);
    const float y = static_cast<float>(i / r::shadow_map_size);
    const glm::vec4 ndc((x + 0.5F) / size * 2.0F - 1.0F, (y + 0.5F) / size * 2.0F - 1.0F, d,
                        1.0F);
    const glm::vec4 w = glm::inverse(c.view_proj) * ndc;
    return glm::vec3(w) / w.w;
}

// Inside the quad, away from its edges (where a displaced ray can leave it).
bool interior(const glm::vec3& p) { return std::abs(p.x) < 0.8F && std::abs(p.y) < 0.8F; }

// Where the light ray toward `to_light` through `p` crosses the polygon (z = 0).
glm::vec3 polygon_point(const glm::vec3& p, const glm::vec3& to_light) {
    return p + to_light * (-p.z / to_light.z);
}

std::expected<std::unique_ptr<Scene>, Error> make_scene(quat::test::GpuContext& g) {
    auto scene = std::make_unique<Scene>(g);
    auto quad = px::upload_wave_quad(g);
    if (!quad) return std::unexpected(quad.error());
    scene->quad = std::move(*quad);
    scene->height = scene->assets.load<asset::TextureAsset>("test/parallax_wave", [&](const auto&) {
        return asset::upload_texture_data(px::wave_texture(), g.allocator, g.transfer);
    });
    scene->stripes =
        scene->assets.load<asset::TextureAsset>("test/parallax_stripes", [&](const auto&) {
            return asset::upload_texture_data(px::stripe_texture(), g.allocator, g.transfer);
        });
    return scene;
}

// (a) never nearer the sun than the flat caster, (b) on the height surface
// along the light ray.
TEST(GpuParallaxShadow, CasterDepthLiesOnTheReliefAlongTheLight) {
    QUAT_REQUIRE_GPU(g);
    if (!g->device.indirect_caps().first_instance) GTEST_SKIP() << "no drawIndirectFirstInstance";
    auto scene = make_scene(*g);
    ASSERT_OK(scene);
    auto flat_mat = (*scene)->material(0.0F, false, false);
    ASSERT_OK(flat_mat);
    auto relief_mat = (*scene)->material(k_scale, true, false);
    ASSERT_OK(relief_mat);
    auto flat = (*scene)->render(*flat_mat, true);
    ASSERT_OK(flat);
    auto relief = (*scene)->render(*relief_mat, true);
    ASSERT_OK(relief);
    // One depth code of D16 over the cascade's range, plus the march's own
    // (linear search + secant) error.
    const float tolerance = 0.006F + 2.0F * relief->depth_range / 65535.0F;
    int covered = 0;
    int on_surface = 0;
    int recessed = 0;
    for (std::size_t i = 0; i < flat->depth.size(); ++i) {
        const float d0 = flat->depth[i];
        if (d0 >= 1.0F) continue;
        const glm::vec3 polygon = unproject(*flat, i, d0);
        if (!interior(polygon)) continue;
        // The flat caster lies on the polygon (the unprojection is right).
        ASSERT_NEAR(polygon.z, 0.0F, tolerance) << "texel " << i;
        const float d1 = relief->depth[i];
        ASSERT_LT(d1, 1.0F) << "the relief caster left texel " << i << " empty";
        ++covered;
        ASSERT_GE(d1, d0) << "texel " << i << " nearer the sun than the polygon";
        const glm::vec3 p = unproject(*relief, i, d1);
        if (p.z < -0.01F) ++recessed;
        const float u = (p.x + 1.0F) * 0.5F;
        const float expected_z = -(1.0F - px::sampled_wave(u)) * k_depth_m;
        if (std::abs(p.z - expected_z) < tolerance) ++on_surface;
    }
    ASSERT_GT(covered, 1000);
    EXPECT_GT(recessed, covered / 3) << "the relief does not cast deeper than the polygon";
    EXPECT_GE(on_surface, covered * 95 / 100) << "of " << covered;
}

// (c) relief off (the parallax.enabled setting) or scale 0: the flat caster,
// bit for bit.
TEST(GpuParallaxShadow, WithoutReliefTheCasterIsFlat) {
    QUAT_REQUIRE_GPU(g);
    if (!g->device.indirect_caps().first_instance) GTEST_SKIP() << "no drawIndirectFirstInstance";
    auto scene = make_scene(*g);
    ASSERT_OK(scene);
    auto flat_mat = (*scene)->material(0.0F, false, false);
    ASSERT_OK(flat_mat);
    auto zero_mat = (*scene)->material(0.0F, true, false);
    ASSERT_OK(zero_mat);
    auto relief_mat = (*scene)->material(k_scale, true, false);
    ASSERT_OK(relief_mat);
    auto flat = (*scene)->render(*flat_mat, true);
    ASSERT_OK(flat);
    auto zero = (*scene)->render(*zero_mat, true);
    ASSERT_OK(zero);
    auto off = (*scene)->render(*relief_mat, false);
    ASSERT_OK(off);
    auto on = (*scene)->render(*relief_mat, true);
    ASSERT_OK(on);
    EXPECT_EQ(zero->depth, flat->depth);
    EXPECT_EQ(off->depth, flat->depth);
    EXPECT_NE(on->depth, flat->depth);
}

// (d) A MASK relief material is cut out where the alpha at the displaced uv
// is below the cutoff: every texel it writes is opaque there, while the
// polygon's own uv would have cut many of them out.
TEST(GpuParallaxShadow, MaskIsTestedAtTheDisplacedUv) {
    QUAT_REQUIRE_GPU(g);
    if (!g->device.indirect_caps().first_instance) GTEST_SKIP() << "no drawIndirectFirstInstance";
    auto scene = make_scene(*g);
    ASSERT_OK(scene);
    auto masked_mat = (*scene)->material(k_scale, true, true);
    ASSERT_OK(masked_mat);
    auto masked = (*scene)->render(*masked_mat, true, 0.0F, k_low_sun);
    ASSERT_OK(masked);
    // Away from a stripe edge by more than the bilinear filter's reach.
    const float margin = 1.5F / static_cast<float>(px::k_tex);
    int written = 0;
    int opaque_displaced = 0;
    int judged_at_polygon = 0;
    int cut_at_polygon = 0;
    for (std::size_t i = 0; i < masked->depth.size(); ++i) {
        const float d = masked->depth[i];
        if (d >= 1.0F) continue;
        const glm::vec3 p = unproject(*masked, i, d);
        if (!interior(p)) continue;
        const float u = (p.x + 1.0F) * 0.5F;
        if (px::stripe_edge_distance(u) >= margin) {
            ++written;
            opaque_displaced += px::stripe_opaque(u) ? 1 : 0;
        }
        const float u_polygon = (polygon_point(p, k_low_sun).x + 1.0F) * 0.5F;
        if (px::stripe_edge_distance(u_polygon) >= margin) {
            ++judged_at_polygon;
            cut_at_polygon += px::stripe_opaque(u_polygon) ? 0 : 1;
        }
    }
    ASSERT_GT(written, 500);
    EXPECT_GE(opaque_displaced, written * 99 / 100) << "of " << written;
    EXPECT_GT(cut_at_polygon, judged_at_polygon / 10)
        << "the displacement is too small to tell the displaced uv from the polygon's";
}

// A height map still loading (#459): the caster is flat (as the GBuffer
// draws it), but its relief caster pipelines are already built, so the frame
// the map arrives does not compile them. A scene without relief never builds
// them.
TEST(GpuParallaxShadow, PendingHeightMapCastsFlat) {
    QUAT_REQUIRE_GPU(g);
    auto scene = make_scene(*g);
    ASSERT_OK(scene);
    Scene& s = **scene;
    auto flat_mat = s.material(0.0F, false, false);
    ASSERT_OK(flat_mat);
    auto flat = s.render(*flat_mat, true);
    ASSERT_OK(flat);
    EXPECT_FALSE(flat->relief_casters);

    auto slot = std::make_shared<asset::AssetSlot<asset::TextureAsset>>();
    slot->state.store(asset::AssetState::loading);
    s.height = asset::AssetHandle<asset::TextureAsset>(slot);
    auto pending_mat = s.material(k_scale, true, false);
    ASSERT_OK(pending_mat);
    auto pending = s.render(*pending_mat, true);
    ASSERT_OK(pending);
    EXPECT_EQ(pending->depth, flat->depth);
    EXPECT_TRUE(pending->relief_casters);
}

// A caster in its shadow_distance fade band draws with the dithered twin
// (fragment_parallax_dithered): a strict subset of the full relief's
// texels, each at the full relief's depth.
TEST(GpuParallaxShadow, FadingCasterDithersTheRelief) {
    QUAT_REQUIRE_GPU(g);
    if (!g->device.indirect_caps().first_instance) GTEST_SKIP() << "no drawIndirectFirstInstance";
    auto scene = make_scene(*g);
    ASSERT_OK(scene);
    auto relief_mat = (*scene)->material(k_scale, true, false);
    ASSERT_OK(relief_mat);
    auto full = (*scene)->render(*relief_mat, true);
    ASSERT_OK(full);
    // The quad's bounding sphere (centre 0, half its bounds' diagonal)
    // starts about `edge` metres from the eye; a shadow_distance that puts
    // it inside the fade band (the exact share depends on the cull's
    // distance metric, so only a partial share is asserted).
    const float edge = glm::length(k_eye) - std::sqrt(2.0F);
    const float distance = edge / (1.0F - 0.5F * r::shadow_fade_fraction);
    auto faded = (*scene)->render(*relief_mat, true, distance);
    ASSERT_OK(faded);
    int full_count = 0;
    int faded_count = 0;
    for (std::size_t i = 0; i < full->depth.size(); ++i) {
        if (full->depth[i] < 1.0F) ++full_count;
        if (faded->depth[i] >= 1.0F) continue;
        ++faded_count;
        ASSERT_EQ(faded->depth[i], full->depth[i]) << "texel " << i;
    }
    ASSERT_GT(full_count, 1000);
    const float share = static_cast<float>(faded_count) / static_cast<float>(full_count);
    EXPECT_GT(share, 0.02F) << "the fading caster wrote nothing";
    EXPECT_LT(share, 0.98F) << "the fading caster did not dither";
}

} // namespace
