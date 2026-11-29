// The dithered shadow pipelines on the GPU (R9.4.2): a caster inside the last
// metres of its shadow_distance draws through the cascades' fading bucket
// with the screen-door dither (shadow.slang vertex_dithered /
// fragment_dithered), so it writes about `fade` of the shadow-map texels it
// covers; a caster short of the band writes all of them, one past
// shadow_distance none; and the app's frame number steps the dither mask.
// A seasonal caster (R25.2) in the band composes the fade with its leaf drop
// (shadow_material.slang fragment_seasonal_dithered): it writes only texels
// its leaf drop keeps, about `fade` of them.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <expected>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/asset/asset_manager.hpp"
#include "engine/asset/alpha_coverage.hpp"
#include "engine/asset/material_asset.hpp"
#include "engine/asset/texture_asset.hpp"
#include "engine/renderer/csm.hpp"
#include "engine/renderer/draw_batching.hpp"
#include "engine/renderer/instance_cull.hpp"
#include "engine/renderer/shadow_pass.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/render_graph.hpp"
#include "render/instance_cull_fixtures.hpp"
#include "render/mip_alpha_fixture.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"
#include "support/render_readback.hpp"

namespace {

using namespace quat::test::cull; // NOLINT(google-build-using-namespace)

constexpr float k_shadow_distance = 40.0F; // fade band: its last 4 m

// Copies cascade 0's depth layer of `map` into a host buffer at the end of
// `graph`.
std::expected<rhi::GpuBuffer, Error> read_layer(quat::test::GpuContext& g,
                                                rhi::RenderGraph& graph, rhi::ResourceHandle map,
                                                std::uint32_t texel_bytes) {
    const VkDeviceSize bytes =
        VkDeviceSize{r::shadow_map_size} * r::shadow_map_size * texel_bytes;
    auto host = quat::test::host_readback_buffer(g.allocator, bytes);
    if (!host) return std::unexpected(host.error());
    const VkBuffer dst = host->handle();
    (void)graph.add_pass("test_shadow_layer", rhi::PassType::transfer)
        .reads(map, rhi::ResourceUsage::transfer_src)
        .execute([=](rhi::PassContext& ctx) {
            VkBufferImageCopy region{};
            region.imageSubresource = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 0, 1};
            region.imageExtent = {r::shadow_map_size, r::shadow_map_size, 1};
            vkCmdCopyImageToBuffer(ctx.cmd(), ctx.resolve(map).image,
                                   VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst, 1, &region);
        });
    return host;
}

// Texels of the layer a caster wrote (depth below the clear value, 1).
std::vector<bool> written_texels(const rhi::GpuBuffer& host, VkFormat format) {
    const std::size_t n = std::size_t{r::shadow_map_size} * r::shadow_map_size;
    std::vector<bool> out(n);
    (void)host.invalidate_mapped();
    const auto* bytes = static_cast<const unsigned char*>(host.mapped());
    for (std::size_t i = 0; i < n; ++i) {
        if (format == VK_FORMAT_D16_UNORM) {
            std::uint16_t d = 0;
            std::memcpy(&d, bytes + i * 2, sizeof(d));
            out[i] = d < 0xFFFFU;
        } else {
            float d = 0.0F;
            std::memcpy(&d, bytes + i * 4, sizeof(d));
            out[i] = d < 1.0F;
        }
    }
    return out;
}

std::size_t count(const std::vector<bool>& texels) {
    std::size_t c = 0;
    for (bool t : texels) c += t ? 1U : 0U;
    return c;
}

// One slab caster rendered into cascade 0, read back as the set of texels
// it wrote.
struct SlabCaster {
    quat::test::GpuContext& g;
    r::ShadowPass&          shadow;
    const asset::MeshAsset& slab;
    VkFormat                format;
    const occ::Camera       cam = occ::look_at(k_eye, k_target, 60.0F, 1.0F, 0.1F, 150.0F);
    const glm::vec3         half{6.0F, 0.1F, 6.0F};

    // The cull's sphere: the unit box's (half its diagonal) times the
    // largest axis scale (instance_cull.cpp world_sphere).
    [[nodiscard]] float radius() const {
        return 0.5F * std::sqrt(3.0F) * 2.0F * std::max(half.x, half.z);
    }

    // The slab on the ground straight ahead, its sphere's near edge `edge`
    // metres from the eye, casting up to `shadow_distance` (0: no limit).
    std::expected<std::vector<bool>, Error> render(const asset::MaterialAsset& material,
                                                   float edge, float shadow_distance,
                                                   std::uint32_t frame) {
        const glm::vec3 forward = glm::normalize(k_target - k_eye);
        const glm::vec3 ground_fwd = glm::normalize(glm::vec3(forward.x, 0.0F, forward.z));
        const float reach = edge + radius();
        const float flat = std::sqrt(std::max(0.0F, reach * reach - k_eye.y * k_eye.y));
        const glm::vec3 centre = glm::vec3(k_eye.x, 0.0F, k_eye.z) + ground_fwd * flat;
        r::InstancedDrawList list;
        list.instances.push_back(r::make_instance_data(
            glm::scale(glm::translate(glm::mat4(1.0F), centre), 2.0F * half)));
        r::InstancedDraw draw;
        draw.mesh = &slab;
        draw.material = &material;
        draw.instance_count = 1;
        draw.shadow_distance = shadow_distance;
        list.draws.push_back(draw);

        r::CsmSettings csm = cpu_fit_settings();
        csm.cascade_count = 1; // one layer covers the slab wherever it sits
        shadow.set_lod(r::LodSettings{}, 0, 720.0F, frame);
        rhi::TransientImagePool pool(g.device, g.allocator);
        rhi::RenderGraph graph(pool);
        auto out = shadow.add_to_graph(graph, csm_view(cam), csm, nullptr, list);
        if (!out) return std::unexpected(out.error());
        const std::uint32_t texel_bytes = format == VK_FORMAT_D16_UNORM ? 2U : 4U;
        auto host = read_layer(g, graph, out->shadow_map, texel_bytes);
        if (!host) return std::unexpected(host.error());
        if (auto r = run(g, graph); !r) return std::unexpected(r.error());
        return written_texels(*host, format);
    }
};

// The shadow_distance that puts a caster whose edge is `edge` metres away
// `share` of the way into its fade (shadow_fade_band: 10 % of the distance
// for these distances).
float distance_for_share(float edge, float share) {
    return edge / (1.0F - share * r::shadow_fade_fraction);
}

TEST(GpuShadowDither, CasterFadeWritesItsShareOfTexels) {
    QUAT_REQUIRE_GPU(g);
    if (!g->device.indirect_caps().first_instance) GTEST_SKIP() << "no drawIndirectFirstInstance";
    auto slab = unit_box(*g, false);
    ASSERT_OK(slab);
    auto grey = occ::upload_grey(*g);
    ASSERT_OK(grey);
    auto shadow = r::ShadowPass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(shadow);
    SlabCaster caster{*g, *shadow, *slab, shadow->shared().format()};
    const auto render = [&](float edge, std::uint32_t frame) {
        return caster.render(*grey, edge, k_shadow_distance, frame);
    };

    // Short of the band: every texel the slab covers.
    auto solid = render(30.0F, 0);
    ASSERT_OK(solid);
    const std::size_t full = count(*solid);
    ASSERT_GT(full, 5000U) << "the slab should cover a good patch of cascade 0";

    // Half-way (fade 0.5) and a quarter of the way (fade 0.25) through the
    // band: about that share of the texels, all inside the solid footprint.
    for (const float share : {0.5F, 0.25F}) {
        const float edge = k_shadow_distance - share * r::shadow_fade_band(k_shadow_distance);
        auto faded = render(edge, 0);
        ASSERT_OK(faded);
        // One CPU-fitted cascade: the slab's footprint has the same texel
        // count wherever it sits inside it.
        const float fraction = static_cast<float>(count(*faded)) / static_cast<float>(full);
        EXPECT_NEAR(fraction, share, 0.1F) << "fade " << share;
    }

    // Past shadow_distance: nothing.
    auto gone = render(k_shadow_distance + 1.0F, 0);
    ASSERT_OK(gone);
    EXPECT_EQ(count(*gone), 0U);

    // The frame number steps the dither: consecutive frames write different
    // texels at the same fade (the TAA-resolved crossfade relies on it).
    const float edge = k_shadow_distance - 0.5F * r::shadow_fade_band(k_shadow_distance);
    auto f0 = render(edge, 0);
    ASSERT_OK(f0);
    auto f1 = render(edge, 1);
    ASSERT_OK(f1);
    std::size_t differ = 0;
    for (std::size_t i = 0; i < f0->size(); ++i) differ += (*f0)[i] != (*f1)[i] ? 1U : 0U;
    EXPECT_GT(differ, count(*f0) / 4) << "frames 0 and 1 dither the same mask";
}


// A seasonal caster (R25.2) inside its fade band: the dither and the leaf
// drop compose. Held still (the leaf hash follows the instance position), it
// fades by its shadow_distance: half-way into the band it writes only texels
// its leaf drop keeps at full strength, and about half of them.
TEST(GpuShadowDither, SeasonalCasterFadeKeepsTheLeafDrop) {
    QUAT_REQUIRE_GPU(g);
    if (!g->device.indirect_caps().first_instance) GTEST_SKIP() << "no drawIndirectFirstInstance";
    auto slab = unit_box(*g, false);
    ASSERT_OK(slab);
    auto grey = occ::upload_grey(*g);
    ASSERT_OK(grey);
    asset::PbrMaterialParams params;
    params.flags = asset::material_seasonal;
    params.season_ramp.fill(glm::vec4(1.0F, 1.0F, 1.0F, 0.5F)); // half the leaves all year
    auto leaves = asset::upload_material(params, {}, g->allocator, g->transfer);
    ASSERT_OK(leaves);
    auto shadow = r::ShadowPass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(shadow);
    shadow->set_season_phase(0.375F); // summer
    SlabCaster caster{*g, *shadow, *slab, shadow->shared().format()};
    constexpr float edge = 30.0F;

    auto whole = caster.render(*grey, edge, 0.0F, 0);
    ASSERT_OK(whole);
    auto kept = caster.render(*leaves, edge, 0.0F, 0);
    ASSERT_OK(kept);
    const std::size_t n_whole = count(*whole);
    const std::size_t n_kept = count(*kept);
    ASSERT_GT(n_whole, 5000U);
    // Some cells dropped (object-space cells: a unit box has few, so the
    // kept share is noisy around the density).
    EXPECT_GT(n_kept, n_whole / 10);
    EXPECT_LT(n_kept, 19 * n_whole / 20) << "the leaf drop keeps only part of the slab";

    auto faded = caster.render(*leaves, edge, distance_for_share(edge, 0.5F), 0);
    ASSERT_OK(faded);
    std::size_t outside = 0;
    for (std::size_t i = 0; i < faded->size(); ++i) {
        outside += (*faded)[i] && !(*kept)[i] ? 1U : 0U;
    }
    EXPECT_EQ(outside, 0U) << "the fade drew a texel the leaf drop hides";
    const float fraction = static_cast<float>(count(*faded)) / static_cast<float>(n_kept);
    EXPECT_NEAR(fraction, 0.5F, 0.1F);
}


// A textured MASK caster whose coverage depends on its mip
// (render/mip_alpha_fixture.hpp) half-way into its fade band: the fade only
// thins its solid coverage. With the dither discarding first and `discard`
// lowered to OpKill, quads with a dithered-out texel sampled arbitrary mips
// and the caster drew texels its solid self cuts out; the dither now runs
// after the sampling and demotes (assets/shaders/lib/demote.slang).
TEST(GpuShadowDither, MipDependentMaskedCasterFadeKeepsItsCoverage) {
    QUAT_REQUIRE_GPU(g);
    if (!g->device.indirect_caps().first_instance) GTEST_SKIP() << "no drawIndirectFirstInstance";
    auto slab = unit_box(*g, false);
    ASSERT_OK(slab);
    auto grey = occ::upload_grey(*g);
    ASSERT_OK(grey);
    asset::AssetManager assets;
    auto masked = quat::test::mip_alpha::mip_cut_material(*g, assets);
    ASSERT_OK(masked);
    auto shadow = r::ShadowPass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(shadow);
    SlabCaster caster{*g, *shadow, *slab, shadow->shared().format()};
    constexpr float edge = 30.0F;

    auto whole = caster.render(*grey, edge, 0.0F, 0);
    ASSERT_OK(whole);
    auto solid = caster.render(*masked, edge, 0.0F, 0);
    ASSERT_OK(solid);
    const std::size_t n_solid = count(*solid);
    ASSERT_GT(n_solid, 9 * count(*whole) / 10) << "the slab should sample mips 0-1 and cast whole";

    for (const std::uint32_t frame : {0U, 1U, 2U}) {
        auto faded = caster.render(*masked, edge, distance_for_share(edge, 0.5F), frame);
        ASSERT_OK(faded);
        std::size_t outside = 0;
        for (std::size_t i = 0; i < faded->size(); ++i) {
            outside += (*faded)[i] && !(*solid)[i] ? 1U : 0U;
        }
        EXPECT_EQ(outside, 0U) << "frame " << frame << ": the fade drew texels the mask cuts out";
        const float fraction = static_cast<float>(count(*faded)) / static_cast<float>(n_solid);
        EXPECT_NEAR(fraction, 0.5F, 0.1F) << "frame " << frame;
    }
}

// A cut-out "leaf" texture (about 45 % opaque texels, coverage-preserving
// mips) far finer than the shadow map, so cascades sample it minified and
// the hashed test (R26.3) keeps a different texel set than the plain cutoff.
asset::TextureData fine_leaves() {
    constexpr std::uint32_t n = 1024;
    asset::TextureData t;
    t.width = n;
    t.height = n;
    t.color_space = asset::TextureColorSpace::srgb;
    t.pixels = asset::PixelBuffer::allocate(std::size_t{n} * n * 4);
    for (std::uint32_t y = 0; y < n; ++y) {
        for (std::uint32_t x = 0; x < n; ++x) {
            const std::uint32_t h = (x * 73856093U) ^ (y * 19349663U);
            std::byte* p = t.pixels.data() + (std::size_t{y} * n + x) * 4;
            p[0] = p[1] = p[2] = std::byte{255};
            p[3] = (h % 100U) < 45U ? std::byte{255} : std::byte{0};
        }
    }
    EXPECT_TRUE(asset::apply_alpha_tested_mips(t, 0.5F));
    return t;
}

// A hashed alpha-tested caster (R26.3) inside its fade band (R9.4.2): the
// fading pipeline (fragment_masked_dithered) runs the same hashed test as
// the solid one, then the dither. Half-way into the band it writes only
// texels the solid hashed caster writes, about half of them; a fading
// pipeline that fell back to the plain cutoff would write texels only the
// plain test keeps.
TEST(GpuShadowDither, HashedMaskedCasterFadeKeepsItsHashedCoverage) {
    QUAT_REQUIRE_GPU(g);
    if (!g->device.indirect_caps().first_instance) GTEST_SKIP() << "no drawIndirectFirstInstance";
    auto slab = unit_box(*g, false);
    ASSERT_OK(slab);
    asset::AssetManager assets;
    const auto texture = assets.load<asset::TextureAsset>("test/fine_leaves", [&](const auto&) {
        return asset::upload_texture_data(fine_leaves(), g->allocator, g->transfer);
    });
    ASSERT_TRUE(texture.is_loaded());
    asset::PbrMaterialParams params;
    params.alpha_cutoff = 0.5F;
    params.flags = asset::material_has_base_color | asset::material_alpha_mask;
    asset::MaterialTextures textures;
    textures.base_color = texture;
    auto leaves = asset::upload_material(params, std::move(textures), g->allocator, g->transfer);
    ASSERT_OK(leaves);
    auto shadow = r::ShadowPass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(shadow);
    SlabCaster caster{*g, *shadow, *slab, shadow->shared().format()};
    constexpr float edge = 30.0F;

    shadow->set_alpha_hash(false);
    auto plain = caster.render(*leaves, edge, 0.0F, 0);
    ASSERT_OK(plain);
    shadow->set_alpha_hash(true);
    auto hashed = caster.render(*leaves, edge, 0.0F, 0);
    ASSERT_OK(hashed);
    std::size_t plain_only = 0;
    for (std::size_t i = 0; i < hashed->size(); ++i) {
        plain_only += (*plain)[i] && !(*hashed)[i] ? 1U : 0U;
    }
    ASSERT_GT(count(*hashed), 2000U);
    ASSERT_GT(plain_only, 200U) << "the hash must keep a different set for the test to tell";

    auto faded = caster.render(*leaves, edge, distance_for_share(edge, 0.5F), 0);
    ASSERT_OK(faded);
    std::size_t outside = 0;
    for (std::size_t i = 0; i < faded->size(); ++i) {
        outside += (*faded)[i] && !(*hashed)[i] ? 1U : 0U;
    }
    EXPECT_EQ(outside, 0U) << "the fading caster drew a texel its hashed test hides";
    const float fraction = static_cast<float>(count(*faded)) / static_cast<float>(count(*hashed));
    EXPECT_NEAR(fraction, 0.5F, 0.1F);
}

} // namespace
