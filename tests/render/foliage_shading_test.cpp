// The two-sided foliage shading model (R14.2): the GBuffer marks foliage
// pixels with their shading-model ID and back-lighting lobe
// (lib/shading_model.slang), and the lighting pass lights them from behind
// with an energy-conserving wrap and a normalised Henyey–Greenstein
// forward-scatter lobe (lib/diffuse_transmission.slang
// foliage_transmission).
//
// As in diffuse_transmission_test.cpp: a camera-facing clip-space triangle
// (identity view_proj, camera at +Z, normal +Z), a rough dielectric, no
// ambient and no sky, so the centre pixel is the direct light alone.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <expected>
#include <numbers>

#include <glm/glm.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/asset/material_asset.hpp"
#include "engine/asset/material_foliage.hpp"
#include "engine/asset/mesh_asset.hpp"
#include "engine/renderer/lighting_pass.hpp"
#include "engine/renderer/mesh_pass.hpp"
#include "engine/rhi/render_graph.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/render_readback.hpp"

namespace {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
namespace asset = engine::asset;
using engine::core::Error;
using quat::test::HostImage;

constexpr VkExtent2D k_extent{64, 64};
constexpr glm::vec3 k_albedo{0.2F, 0.6F, 0.4F}; // exact in 8-bit UNORM
constexpr float k_pi = std::numbers::pi_v<float>;
constexpr float k_max_g = 0.95F; // FOLIAGE_MAX_G

// CPU mirror of foliage_hg_norm(): 4 x the cosine-weighted forward-hemisphere
// integral of the HG phase function.
float hg_norm(float g) {
    if (g < 0.05F) return (1.0F + g) * (1.0F + g);
    const float bracket = (1.0F - g + g * g) - (1.0F - g) * std::sqrt(1.0F + g * g);
    return 2.0F * (1.0F + g) * bracket / (g * g);
}

// CPU reference of foliage_transmission().
glm::vec3 reference(glm::vec3 n, glm::vec3 v, glm::vec3 l, glm::vec3 albedo, float t, float g,
                    float wrap) {
    const float w1 = 1.0F + wrap;
    const float back = std::clamp((glm::dot(-n, l) + wrap) / (w1 * w1), 0.0F, 1.0F);
    if (t <= 0.0F || back <= 0.0F) return glm::vec3(0.0F);
    const float mu = glm::dot(v, -l);
    const float denom = std::max(1.0F + g * g - 2.0F * g * mu, 1e-6F);
    const float phase = (1.0F - g * g) / (denom * std::sqrt(denom));
    return t * albedo * (back * phase / (hg_norm(g) * k_pi));
}

struct Foliage {
    float transmission = 0.5F;
    float g = 0.6F;
    float wrap = 0.3F;
};

struct Rendered {
    HostImage hdr;
    HostImage material;  // RGBA8: a = coverage (and relief self-shadow)
    HostImage clearcoat; // RGBA8 shading-model target: the foliage lobe, a = model
    HostImage albedo;    // RGBA8: a = relief depth code (255: no relief)
};

// The lit triangle under a white sun toward `to_light` (no ambient), drawn
// with a foliage material (or a standard one when `foliage` is false).
std::expected<Rendered, Error> render(quat::test::GpuContext& g, const Foliage& f,
                                      glm::vec3 to_light, bool foliage = true) {
    std::array<asset::Vertex, 3> verts{};
    verts[0].position = {-0.8F, -0.8F, 0.0F};
    verts[1].position = {0.8F, -0.8F, 0.0F};
    verts[2].position = {0.0F, 0.8F, 0.0F};
    for (auto& v : verts) v.normal = {0.0F, 0.0F, 1.0F};
    const std::array<std::uint32_t, 3> indices{0, 1, 2};
    auto mesh = quat::test::upload_mesh(g, verts, indices);
    if (!mesh) return std::unexpected(mesh.error());
    asset::PbrMaterialParams params;
    params.base_color_factor = glm::vec4(k_albedo, 1.0F);
    params.metallic_factor = 0.0F;
    params.roughness_factor = 1.0F;
    params.diffuse_transmission = f.transmission;
    if (foliage) {
        asset::make_foliage(params);
        params.foliage.x = f.g;
        params.foliage.y = f.wrap;
    }
    auto material =
        asset::upload_material(params, asset::MaterialTextures{}, g.allocator, g.transfer);
    if (!material) return std::unexpected(material.error());
    auto mesh_pass = r::MeshPass::create(g.device, g.allocator, g.cache, g.transfer, g.shader_dir);
    if (!mesh_pass) return std::unexpected(mesh_pass.error());
    auto lighting = r::LightingPass::create(g.device, g.allocator, g.cache, g.shader_dir);
    if (!lighting) return std::unexpected(lighting.error());

    r::DirectionalLightParams light;
    light.direction = glm::vec4(glm::normalize(to_light), 0.0F);
    light.color = {1.0F, 1.0F, 1.0F, 1.0F};
    light.ambient = {0.0F, 0.0F, 0.0F, 0.0F};

    const r::DrawItem item{&*mesh, &*material, glm::mat4(1.0F)};
    Rendered out;
    for (int target = 0; target < 4; ++target) {
        rhi::TransientImagePool pool(g.device, g.allocator);
        rhi::RenderGraph graph(pool);
        auto t = mesh_pass->add_to_graph(graph, k_extent, glm::mat4(1.0F), {&item, 1});
        if (!t) return std::unexpected(t.error());
        if (target == 1) {
            auto img = quat::test::render_to_host(g, graph, t->material, k_extent, 4);
            if (!img) return std::unexpected(img.error());
            out.material = std::move(*img);
            continue;
        }
        if (target == 3) {
            auto img = quat::test::render_to_host(g, graph, t->albedo, k_extent, 4);
            if (!img) return std::unexpected(img.error());
            out.albedo = std::move(*img);
            continue;
        }
        if (target == 2) {
            auto img = quat::test::render_to_host(g, graph, t->clearcoat, k_extent, 4);
            if (!img) return std::unexpected(img.error());
            out.clearcoat = std::move(*img);
            continue;
        }
        auto hdr = lighting->add_to_graph(graph, *t, k_extent, light, glm::mat4(1.0F),
                                          glm::vec3(0.0F, 0.0F, 1.0F));
        if (!hdr) return std::unexpected(hdr.error());
        auto img = quat::test::render_to_host(g, graph, *hdr, k_extent, 8);
        if (!img) return std::unexpected(img.error());
        out.hdr = std::move(*img);
    }
    return out;
}

// The centre pixel's lit value and view vector (identity view_proj,
// surface depth 0, camera at +Z).
struct Centre {
    glm::vec3 rgb{0.0F};
    glm::vec3 view{0.0F, 0.0F, 1.0F};
};

Centre centre(const HostImage& hdr) {
    const glm::uvec2 c = hdr.centre();
    const float u = (static_cast<float>(c.x) + 0.5F) / static_cast<float>(k_extent.width);
    const float v = (static_cast<float>(c.y) + 0.5F) / static_cast<float>(k_extent.height);
    const glm::vec3 surface(u * 2.0F - 1.0F, v * 2.0F - 1.0F, 0.0F);
    return {glm::vec3(hdr.rgba16f(c.x, c.y)),
            glm::normalize(glm::vec3(0.0F, 0.0F, 1.0F) - surface)};
}

} // namespace

// The normalisation keeps the transmitted exitance at t x the back
// irradiance for light straight behind the leaf, for any anisotropy: the
// closed form matches a numerical integral of the lobe over the hemisphere.
TEST(FoliageShading, ForwardLobeConservesTheTransmittedEnergy) {
    for (float g : {0.0F, 0.02F, 0.2F, 0.5F, 0.8F, 0.95F}) {
        // Exit radiance over the front hemisphere, light along -N: the lobe
        // at mu = cos(theta), cosine-weighted.
        double sum = 0.0;
        constexpr int n = 20000;
        for (int i = 0; i < n; ++i) {
            const double mu = (i + 0.5) / n;
            const glm::vec3 v(static_cast<float>(std::sqrt(1.0 - mu * mu)), 0.0F,
                              static_cast<float>(mu));
            const glm::vec3 l(0.0F, 0.0F, -1.0F);
            const float radiance =
                reference({0.0F, 0.0F, 1.0F}, v, l, glm::vec3(1.0F), 1.0F, g, 0.0F).x;
            sum += static_cast<double>(radiance) * mu * 2.0 * std::numbers::pi / n;
        }
        EXPECT_NEAR(sum, 1.0, 2e-3) << "g " << g; // exitance / irradiance
    }
}

// The GBuffer's shading-model target marks foliage (model bits = 1) and holds its
// lobe and canopy extinction; standard materials keep a = 0 and their coat.
// The albedo and material alphas stay the relief's (255: no relief).
TEST(GpuFoliageShading, GBufferCarriesTheModelAndLobe) {
    QUAT_REQUIRE_GPU(g);
    const Foliage f{0.5F, 0.6F, 0.3F};
    auto leaf = render(*g, f, {0.0F, 0.0F, -1.0F});
    ASSERT_OK(leaf);
    auto plain = render(*g, f, {0.0F, 0.0F, -1.0F}, false);
    ASSERT_OK(plain);
    const glm::uvec2 c = leaf->material.centre();
    const std::uint8_t* lobe_px = leaf->clearcoat.at(c.x, c.y);
    const std::uint8_t* plain_px = plain->clearcoat.at(c.x, c.y);
    // The alpha byte: bits 0..1 the model, bit 2 no-decals (lib/shading_model.slang).
    EXPECT_EQ(lobe_px[3] & r::gbuffer_shading_model_mask, 1) << "foliage";
    EXPECT_EQ(plain_px[3] & r::gbuffer_shading_model_mask, 0) << "standard";
    EXPECT_EQ(lobe_px[3] & r::gbuffer_shading_no_decals, 0) << "foliage takes decals unless flagged";
    EXPECT_LE(lobe_px[2], 1) << "a thin leaf: no canopy extinction";
    EXPECT_EQ(leaf->albedo.rgba8(c.x, c.y).a, 255); // no relief
    EXPECT_EQ(plain->albedo.rgba8(c.x, c.y).a, 255);
    EXPECT_EQ(leaf->material.rgba8(c.x, c.y).a, 255); // coverage, no relief shadow
    EXPECT_EQ(plain->material.rgba8(c.x, c.y).a, 255);
    EXPECT_EQ(leaf->material.rgba8(0, 0).a, 0); // background
    const std::uint8_t* lobe = leaf->clearcoat.at(c.x, c.y);
    EXPECT_NEAR(lobe[0], std::lround(f.g / k_max_g * 255.0F), 1);
    EXPECT_NEAR(lobe[1], std::lround(f.wrap * 255.0F), 1);
}

// Backlit, the foliage pixel glows with the reference lobe, linear in the
// transmission share; with g = 0 and no wrap it is the plain Lambertian
// transmission.
TEST(GpuFoliageShading, BacklitLeafMatchesTheReference) {
    QUAT_REQUIRE_GPU(g);
    const glm::vec3 behind = glm::normalize(glm::vec3(0.3F, 0.15F, -1.0F));
    for (const Foliage f : {Foliage{1.0F, 0.6F, 0.3F}, Foliage{0.5F, 0.6F, 0.3F},
                            Foliage{1.0F, 0.0F, 0.0F}, Foliage{1.0F, 0.85F, 0.8F}}) {
        auto lit = render(*g, f, behind);
        ASSERT_OK(lit);
        const Centre px = centre(lit->hdr);
        // The GBuffer quantises g and wrap to 8 bits: shade with those.
        const float gq = std::round(f.g / k_max_g * 255.0F) / 255.0F * k_max_g;
        const float wq = std::round(f.wrap * 255.0F) / 255.0F;
        const glm::vec3 want = reference({0.0F, 0.0F, 1.0F}, px.view, behind, k_albedo,
                                         f.transmission, gq, wq);
        ASSERT_GT(want.g, 0.05F);
        for (int k = 0; k < 3; ++k) {
            EXPECT_NEAR(px.rgb[k], want[k], want[k] * 0.01F + 1e-3F)
                << "channel " << k << " g " << f.g << " wrap " << f.wrap << " t "
                << f.transmission;
        }
        if (f.g == 0.0F && f.wrap == 0.0F) {
            const float lambert = std::max(glm::dot(glm::vec3(0, 0, -1), behind), 0.0F) / k_pi;
            EXPECT_NEAR(px.rgb.g, k_albedo.g * lambert, 1e-3F);
        }
    }
}

// Looking into the light through the leaf it glows brighter than seen from
// the side: the forward-scatter lobe (a plain KHR transmission's lobe is
// much flatter).
TEST(GpuFoliageShading, ForwardScatterGlowsTowardTheLight) {
    QUAT_REQUIRE_GPU(g);
    const Foliage f{0.5F, 0.8F, 0.3F};
    auto into = render(*g, f, glm::normalize(glm::vec3(0.0F, 0.0F, -1.0F)));
    ASSERT_OK(into);
    auto side = render(*g, f, glm::normalize(glm::vec3(1.0F, 0.0F, -0.35F)));
    ASSERT_OK(side);
    const Centre a = centre(into->hdr);
    const Centre b = centre(side->hdr);
    EXPECT_GT(a.rgb.g, 3.0F * b.rgb.g);
    EXPECT_GT(b.rgb.g, 0.0F); // the wrap still lets grazing back light through
}
