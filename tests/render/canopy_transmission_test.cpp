// Thick-canopy transmission (R14.2, engine/renderer/foliage_shading.hpp): a
// foliage surface with a canopy extinction, lit from behind, gets the sun
// through the casters between it and the sun, attenuated by Beer-Lambert over
// the thickness the shadow map holds (lib/csm.slang csm_transmittance).
//
// The scene is a slab of crown: a sun-side top quad (normal +y) over a
// camera-side bottom quad (normal -y), the sun at 45 degrees above +x, the
// camera below looking up at the bottom quad, which is lit from behind. The
// sun reaches a bottom point at x through the top quad at x + d (d its height
// above the bottom), over a path of d * sqrt 2 = 2 m. Where that path misses
// the top quad (its silhouette), the sun arrives whole.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <expected>
#include <numbers>
#include <span>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/asset/material_asset.hpp"
#include "engine/asset/material_foliage.hpp"
#include "engine/asset/mesh_asset.hpp"
#include "engine/renderer/foliage_shading.hpp"
#include "render/shadow_scene_fixture.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"

namespace {

namespace r = engine::renderer;
namespace asset = engine::asset;
namespace ss = quat::test::shadow_scene;
using engine::core::Error;
using quat::test::HostImage;

constexpr float k_sigma = 0.5F;                                  // 1/m: a broadleaf crown
constexpr float k_bottom_y = 2.0F;                               // the camera-side face
constexpr float k_depth = std::numbers::sqrt2_v<float>;          // top quad above it (m)
constexpr float k_path = k_depth * std::numbers::sqrt2_v<float>; // 2 m toward the sun
constexpr float k_top_max_x = 1.0F;                              // the top quad's sun-side edge

// A horizontal quad at height `y` over x in [x0, x1], z in [-2, 2], facing +y
// (`up`) or -y.
std::expected<asset::MeshAsset, Error> upload_slab_face(quat::test::GpuContext& g, float y,
                                                        float x0, float x1, bool up) {
    std::vector<asset::Vertex> verts;
    const std::array<glm::vec2, 4> uv{{{0, 0}, {1, 0}, {1, 1}, {0, 1}}};
    for (const glm::vec2& t : uv) {
        asset::Vertex v;
        v.position = {x0 + t.x * (x1 - x0), y, -2.0F + t.y * 4.0F};
        v.normal = {0.0F, up ? 1.0F : -1.0F, 0.0F};
        v.uv = t;
        v.tangent = {1.0F, 0.0F, 0.0F, 1.0F};
        verts.push_back(v);
    }
    const std::vector<std::uint32_t> indices = up ? std::vector<std::uint32_t>{0, 2, 1, 0, 3, 2}
                                                  : std::vector<std::uint32_t>{0, 1, 2, 0, 2, 3};
    return quat::test::upload_mesh(g, verts, indices);
}

asset::PbrMaterialParams leaf(float sigma) {
    asset::PbrMaterialParams p;
    p.base_color_factor = glm::vec4(0.4F, 0.6F, 0.2F, 1.0F);
    p.metallic_factor = 0.0F;
    p.roughness_factor = 1.0F;
    p.diffuse_transmission = 0.5F;
    asset::make_foliage(p);
    p.foliage_canopy.x = sigma;
    return p;
}

// The camera below the slab, looking up at the bottom quad.
quat::test::occlusion::Camera under_camera() {
    return quat::test::occlusion::look_at({-3.0F, -1.0F, 0.0F}, {0.5F, k_bottom_y, 0.0F}, 60.0F,
                                          1.0F, 0.1F, 60.0F);
}

struct Slab {
    asset::MeshAsset top;
    asset::MeshAsset bottom;
};

std::expected<Slab, Error> upload_slab(quat::test::GpuContext& g) {
    auto top = upload_slab_face(g, k_bottom_y + k_depth, -4.0F, k_top_max_x, true);
    if (!top) return std::unexpected(top.error());
    auto bottom = upload_slab_face(g, k_bottom_y, -2.0F, 2.0F, false);
    if (!bottom) return std::unexpected(bottom.error());
    return Slab{std::move(*top), std::move(*bottom)};
}

// The bottom quad's lit luminance at x, z = 0 (3x3 mean).
float luma_at(const HostImage& img, const quat::test::occlusion::Camera& cam, float x) {
    return ss::luma(ss::mean_rgb(img, cam, {x, k_bottom_y, 0.0F}));
}

TEST(FoliageCanopy, TransmittanceIsBeerLambert) {
    EXPECT_FLOAT_EQ(r::foliage_canopy_transmittance(0.0F, 0.5F), 1.0F);
    EXPECT_NEAR(r::foliage_canopy_transmittance(2.0F, 0.5F), std::exp(-1.0F), 1e-6F);
    EXPECT_FLOAT_EQ(r::foliage_canopy_transmittance(3.0F, 0.0F), 1.0F);
    EXPECT_FLOAT_EQ(r::foliage_canopy_transmittance(-1.0F, 0.5F), 1.0F);
    EXPECT_FLOAT_EQ(r::foliage_canopy_transmittance(NAN, 0.5F), 1.0F);
}

TEST(FoliageCanopy, GBufferEncodingRoundTrips) {
    // Vulkan may store a float's either neighbouring 8-bit code: check both.
    const auto stored = [](float alpha, int up) {
        return (std::floor(alpha * 255.0F) + static_cast<float>(up)) / 255.0F;
    };
    EXPECT_FALSE(r::foliage_albedo_is_foliage(1.0F)); // every other surface
    for (const float sigma : {0.0F, 0.25F, 0.5F, 1.0F, 4.0F, r::k_max_canopy_extinction, 100.0F}) {
        const float alpha = r::foliage_albedo_alpha(sigma);
        const float want = std::min(sigma, r::k_max_canopy_extinction);
        // One code: d(sigma)/d(code) = 2 sqrt(sigma * max) / 125; the
        // encoding rounds by half a code and the store adds up to one.
        const float step =
            2.0F * std::sqrt(std::max(want, 0.01F) * r::k_max_canopy_extinction) / 125.0F;
        for (const int up : {0, 1}) {
            const float a = stored(alpha, up);
            EXPECT_TRUE(r::foliage_albedo_is_foliage(a)) << sigma << " +" << up;
            EXPECT_GE(a, 128.0F / 255.0F) << "the alpha stays >= 0.5 on geometry";
            EXPECT_NEAR(r::foliage_canopy_unpack(a), want, step * 1.6F) << sigma << " +" << up;
        }
    }
    EXPECT_FLOAT_EQ(r::foliage_canopy_unpack(stored(r::foliage_albedo_alpha(0.0F), 0)), 0.0F);
    EXPECT_FLOAT_EQ(r::foliage_canopy_unpack(stored(r::foliage_albedo_alpha(0.0F), 1)), 0.0F);
}

TEST(GpuFoliageCanopy, SunCrossesTheCrownByBeerLambert) {
    QUAT_REQUIRE_GPU(g);
    auto passes = ss::make_passes(*g);
    ASSERT_OK(passes);
    auto slab = upload_slab(*g);
    ASSERT_OK(slab);
    auto canopy = ss::upload_params(*g, leaf(k_sigma));
    ASSERT_OK(canopy);
    auto thin = ss::upload_params(*g, leaf(0.0F));
    ASSERT_OK(thin);
    const auto cam = under_camera();

    const auto render = [&](const asset::MaterialAsset& bottom_material, bool with_top) {
        const r::DrawItem bottom{&slab->bottom, &bottom_material, glm::mat4(1.0F)};
        const r::DrawItem top{&slab->top, &*canopy, glm::mat4(1.0F)};
        const std::array<r::DrawItem, 2> draws{bottom, top};
        const std::span<const r::DrawItem> used(draws.data(), with_top ? 2 : 1);
        return ss::render_lit(*g, *passes, cam, std::span<const r::DrawItem>(draws.data(), 1),
                              used);
    };
    // The sun on the open face, through the crown, and through it as a thin
    // leaf (the ordinary shadow: the ambient alone remains).
    auto open = render(*canopy, false);
    ASSERT_OK(open);
    auto crown = render(*canopy, true);
    ASSERT_OK(crown);
    auto shadowed = render(*thin, true);
    ASSERT_OK(shadowed);

    // Inside: the sun's path from x = -1 crosses the top quad at x = 0.41.
    // Outside: from x = 1.5 it passes the top quad's edge (x = 1) at 2.9.
    constexpr float k_inside = -1.0F;
    constexpr float k_outside = 1.5F;
    const float ambient = luma_at(*shadowed, cam, k_inside);
    const float sun = luma_at(*open, cam, k_inside) - ambient;
    ASSERT_GT(sun, 0.05F); // the bottom face is lit from behind at all
    EXPECT_LT(ambient, 0.25F * luma_at(*open, cam, k_inside)) << "thin leaves stay shadowed";

    const float inside = (luma_at(*crown, cam, k_inside) - ambient) / sun;
    EXPECT_NEAR(inside, r::foliage_canopy_transmittance(k_path, k_sigma), 0.02F)
        << "2 m of crown at 0.5 /m passes e^-1";

    const float open_outside = luma_at(*open, cam, k_outside) - ambient;
    const float outside = (luma_at(*crown, cam, k_outside) - ambient) / open_outside;
    EXPECT_NEAR(outside, 1.0F, 0.05F) << "the silhouette is lit whole";
}

} // namespace
