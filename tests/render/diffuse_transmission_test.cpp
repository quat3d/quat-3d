// Diffuse transmission (#164, KHR_materials_diffuse_transmission): the
// material factor travels through the GBuffer (emissive.a) to the deferred
// lighting pass, which lets thin surfaces be lit from behind
// (lib/diffuse_transmission.slang, Barré-Brisebois & Bouchard 2011) and takes
// the transmitted share out of the reflected diffuse lobe.
//
// A camera-facing clip-space triangle (identity view_proj, camera at +Z,
// normal +Z), a rough dielectric, no ambient and no sky: the centre pixel's
// HDR value is the direct light alone. The environment case turns the normal
// and the camera to +Y and lights the triangle with the baked sky alone.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <expected>

#include <glm/glm.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/asset/material_asset.hpp"
#include "engine/asset/mesh_asset.hpp"
#include "engine/renderer/ibl_pass.hpp"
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
// On 8-bit UNORM steps, so the GBuffer stores them exactly.
constexpr glm::vec3 k_albedo{0.2F, 0.6F, 0.4F};

// lib/diffuse_transmission.slang constants (mirrored for the reference).
constexpr float k_pi = 3.14159265358979F;
constexpr float k_distortion = 0.3F;
constexpr float k_power = 4.0F;
constexpr std::uint32_t k_up_face = 2;   // +Y cube face
constexpr std::uint32_t k_down_face = 3; // -Y cube face
constexpr float k_forward_share = 0.5F;

// CPU reference of diffuse_transmission() for one pixel.
glm::vec3 reference(glm::vec3 n, glm::vec3 v, glm::vec3 l, glm::vec3 albedo, float t) {
    const float back = std::clamp(glm::dot(-n, l), 0.0F, 1.0F);
    if (t <= 0.0F || back <= 0.0F) return glm::vec3(0.0F);
    const glm::vec3 h = glm::normalize(l + n * k_distortion);
    const float forward =
        std::pow(std::clamp(glm::dot(v, -h), 0.0F, 1.0F), k_power) * (k_power + 2.0F) * 0.5F;
    const float exitance = 1.0F + (forward - 1.0F) * k_forward_share;
    return t * albedo * (back * exitance / k_pi);
}

// One lighting setup for the triangle.
struct LitSetup {
    float     transmission = 0.0F;
    glm::vec3 albedo = k_albedo;
    glm::vec3 normal{0.0F, 0.0F, 1.0F};
    glm::vec3 camera{0.0F, 0.0F, 1.0F};
    glm::vec3 to_light{0.0F, 0.0F, 1.0F};
    float     sun_intensity = 1.0F;
    r::IblViewSet ibl{}; // the environment (sky on) when valid
    r::WeatherSurfaces weather{}; // wet / snowy surface layers
};

// The lit HDR image of the triangle under a white directional light toward
// `to_light` (no ambient), and the environment when given.
std::expected<HostImage, Error> render(quat::test::GpuContext& g, const LitSetup& s) {
    std::array<asset::Vertex, 3> verts{};
    verts[0].position = {-0.8F, -0.8F, 0.0F};
    verts[1].position = {0.8F, -0.8F, 0.0F};
    verts[2].position = {0.0F, 0.8F, 0.0F};
    for (auto& v : verts) v.normal = s.normal;
    const std::array<std::uint32_t, 3> indices{0, 1, 2};
    auto mesh = quat::test::upload_mesh(g, verts, indices);
    if (!mesh) return std::unexpected(mesh.error());
    asset::PbrMaterialParams params;
    params.base_color_factor = glm::vec4(s.albedo, 1.0F);
    params.metallic_factor = 0.0F;
    params.roughness_factor = 1.0F;
    params.diffuse_transmission = s.transmission;
    auto material =
        asset::upload_material(params, asset::MaterialTextures{}, g.allocator, g.transfer);
    if (!material) return std::unexpected(material.error());
    auto mesh_pass = r::MeshPass::create(g.device, g.allocator, g.cache, g.transfer, g.shader_dir);
    if (!mesh_pass) return std::unexpected(mesh_pass.error());
    auto lighting = r::LightingPass::create(g.device, g.allocator, g.cache, g.shader_dir);
    if (!lighting) return std::unexpected(lighting.error());

    r::DirectionalLightParams light;
    light.direction = glm::vec4(glm::normalize(s.to_light), 0.0F);
    light.color = {1.0F, 1.0F, 1.0F, s.sun_intensity};
    light.ambient = {0.0F, 0.0F, 0.0F, 0.0F};

    rhi::TransientImagePool pool(g.device, g.allocator);
    rhi::RenderGraph graph(pool);
    const r::DrawItem item{&*mesh, &*material, glm::mat4(1.0F)};
    auto targets = mesh_pass->add_to_graph(graph, k_extent, glm::mat4(1.0F), {&item, 1});
    if (!targets) return std::unexpected(targets.error());
    r::LightingTuning tuning;
    tuning.weather = s.weather;
    auto hdr = lighting->add_to_graph(graph, *targets, k_extent, light, glm::mat4(1.0F), s.camera,
                                      {}, {}, s.ibl.valid(), s.ibl, VK_NULL_HANDLE,
                                      VK_NULL_HANDLE, {}, tuning);
    if (!hdr) return std::unexpected(hdr.error());
    return quat::test::render_to_host(g, graph, *hdr, k_extent, 8);
}

std::expected<HostImage, Error> render(quat::test::GpuContext& g, float t, glm::vec3 to_light) {
    LitSetup s;
    s.transmission = t;
    s.to_light = to_light;
    return render(g, s);
}

// The centre pixel's lit value and its view vector, reconstructed as the
// lighting shader does (identity view_proj, surface depth 0, camera at +Z).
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

// Lit from behind, an opaque surface is black (no ambient, no sky); a
// transmitting one glows with the reference's backlit lobe, linear in t.
TEST(GpuDiffuseTransmission, BacklitThinSurfaceMatchesTheReference) {
    QUAT_REQUIRE_GPU(g);
    const glm::vec3 behind(0.2F, 0.1F, -1.0F); // toward the light, behind the triangle
    auto opaque = render(*g, 0.0F, behind);
    ASSERT_OK(opaque);
    auto half = render(*g, 0.5F, behind);
    ASSERT_OK(half);
    auto full = render(*g, 1.0F, behind);
    ASSERT_OK(full);

    const Centre o = centre(*opaque);
    const Centre h = centre(*half);
    const Centre f = centre(*full);
    for (int k = 0; k < 3; ++k) EXPECT_NEAR(o.rgb[k], 0.0F, 1e-4F) << "channel " << k;

    const glm::vec3 n(0.0F, 0.0F, 1.0F);
    const glm::vec3 expected = reference(n, f.view, glm::normalize(behind), k_albedo, 1.0F);
    ASSERT_GT(expected.g, 0.1F);
    for (int k = 0; k < 3; ++k) {
        EXPECT_NEAR(f.rgb[k], expected[k], expected[k] * 0.01F + 1e-3F) << "channel " << k;
        EXPECT_NEAR(h.rgb[k], 0.5F * f.rgb[k], f.rgb[k] * 0.01F + 1e-3F) << "channel " << k;
    }
    // The transmitted light is tinted by the albedo.
    EXPECT_GT(f.rgb.g, f.rgb.b);
    EXPECT_GT(f.rgb.b, f.rgb.r);
}

// Lit from the front, the transmitted share leaves the reflected diffuse
// lobe (energy split of KHR_materials_diffuse_transmission) and nothing is
// transmitted: lit(t) = specular + (1 - t) * diffuse.
TEST(GpuDiffuseTransmission, FrontLitDiffuseLosesTheTransmittedShare) {
    QUAT_REQUIRE_GPU(g);
    const glm::vec3 front(0.3F, 0.2F, 1.0F);
    auto opaque = render(*g, 0.0F, front);
    ASSERT_OK(opaque);
    auto half = render(*g, 0.5F, front);
    ASSERT_OK(half);
    auto full = render(*g, 1.0F, front);
    ASSERT_OK(full);
    const glm::vec3 lit0 = centre(*opaque).rgb;
    const glm::vec3 lit_half = centre(*half).rgb;
    const glm::vec3 lit1 = centre(*full).rgb; // specular only
    for (int k = 0; k < 3; ++k) {
        const float diffuse = lit0[k] - lit1[k];
        EXPECT_GT(diffuse, 0.05F) << "channel " << k;
        EXPECT_NEAR(lit_half[k], lit1[k] + 0.5F * diffuse, 2e-3F) << "channel " << k;
    }
    // What remains at t = 1 is the achromatic dielectric specular.
    EXPECT_NEAR(lit1.r, lit1.g, 2e-3F);
    EXPECT_NEAR(lit1.g, lit1.b, 2e-3F);
}

// The image-based diffuse splits the same way (#165 review): the transmitted
// share is lit by the irradiance behind the surface. An up-facing surface
// seen from above, lit by the baked sky alone: its diffuse part (the lit value
// minus that of a black surface, which keeps the identical specular) goes from
// albedo * E(up) at t = 0 to albedo * E(down) at t = 1, linearly in between.
TEST(GpuDiffuseTransmission, EnvironmentDiffuseSeesTheIrradianceBehind) {
    QUAT_REQUIRE_GPU(g);
    auto baker = r::IblBaker::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(baker);
    auto maps = baker->bake(glm::normalize(glm::vec3(0.3F, 1.0F, 0.3F)));
    ASSERT_OK(maps);
    const auto face = [&](std::uint32_t f) -> glm::vec3 {
        auto texels = quat::test::read_rgba16f(*g, maps->irradiance.handle(), 0, f,
                                               r::ibl_irradiance_size, r::ibl_irradiance_size);
        if (!texels) return glm::vec3(-1.0F);
        // Mean of the four texels around the face centre (what a lookup along
        // the face axis filters).
        const std::uint32_t n = r::ibl_irradiance_size;
        glm::vec3 sum(0.0F);
        for (std::uint32_t y = n / 2 - 1; y <= n / 2; ++y) {
            for (std::uint32_t x = n / 2 - 1; x <= n / 2; ++x) {
                sum += glm::vec3((*texels)[static_cast<std::size_t>(y) * n + x]);
            }
        }
        return sum * 0.25F;
    };
    const glm::vec3 e_up = face(k_up_face);
    const glm::vec3 e_down = face(k_down_face);
    ASSERT_GT(e_up.b, 0.0F);
    ASSERT_GT(e_down.g, 0.0F);
    // A two-tone environment: sky above, darker ground below.
    ASSERT_GT(e_up.b, 1.2F * e_down.b);

    LitSetup s;
    s.normal = {0.0F, 1.0F, 0.0F};
    s.camera = {0.0F, 10.0F, 0.0F}; // straight above the centre: N = V
    s.sun_intensity = 0.0F;
    s.ibl = maps->views();
    const auto diffuse = [&](float t) -> glm::vec3 {
        s.transmission = t;
        s.albedo = k_albedo;
        auto lit = render(*g, s);
        s.albedo = glm::vec3(0.0F);
        auto black = render(*g, s);
        if (!lit || !black) return glm::vec3(-1.0F);
        return centre(*lit).rgb - centre(*black).rgb;
    };
    const glm::vec3 d0 = diffuse(0.0F);
    const glm::vec3 d_half = diffuse(0.5F);
    const glm::vec3 d1 = diffuse(1.0F);
    for (int k = 0; k < 3; ++k) {
        ASSERT_GT(d0[k], 1e-3F) << "channel " << k;
        // Same diffuse weight, irradiance from the other side.
        EXPECT_NEAR(d1[k] / d0[k], e_down[k] / e_up[k], 0.05F * e_down[k] / e_up[k])
            << "channel " << k;
        EXPECT_NEAR(d_half[k], 0.5F * (d0[k] + d1[k]), 0.02F * d0[k] + 1e-3F) << "channel " << k;
    }
}

// Snow is optically thick next to a leaf or a blade (lib/weather_surface.slang):
// a snow-covered thin surface lit from behind transmits nothing, so winter
// grass under snow does not glow green. An up-facing surface seen from above,
// the sun below it: bare, it glows with the backlit lobe; under full snow
// cover (no ambient, no sky) it is black, as an opaque surface would be.
TEST(GpuDiffuseTransmission, SnowCoverStopsTheTransmission) {
    QUAT_REQUIRE_GPU(g);
    LitSetup s;
    s.transmission = 1.0F;
    s.normal = {0.0F, 1.0F, 0.0F};
    s.camera = {0.0F, 10.0F, 0.0F};
    s.to_light = {0.2F, -1.0F, 0.1F}; // below the surface: behind it
    auto bare = render(*g, s);
    ASSERT_OK(bare);
    s.weather.snow = 1.0F;
    auto snowy = render(*g, s);
    ASSERT_OK(snowy);
    const glm::vec3 b = centre(*bare).rgb;
    const glm::vec3 w = centre(*snowy).rgb;
    ASSERT_GT(b.g, 0.05F);
    for (int k = 0; k < 3; ++k) EXPECT_LT(w[k], 1e-3F) << "channel " << k;
}
