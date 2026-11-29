// Seasonal foliage on the GPU (R25.2): a MATERIAL_SEASONAL quad drawn by the
// GBuffer's fragment_seasonal and the shadow casters' fragment_seasonal
// matches the CPU reference (engine/asset/material_season.hpp) — the colour
// ramp at the phase and the leaf drop cell by cell — is bare in mid-winter
// in both the GBuffer and the shadow map, and keeps its base look when the
// scene has no season. The shadow casters drop the same cells as the
// GBuffer, and both passes keep the material's glTF alpha mode.

#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/asset/material_asset.hpp"
#include "engine/asset/material_season.hpp"
#include "render/shadow_scene_fixture.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"

namespace {

namespace a = engine::asset;
namespace r = engine::renderer;
namespace occ = quat::test::occlusion;
namespace ss = quat::test::shadow_scene;

constexpr float k_autumn = 0.625F;
constexpr float k_winter = 0.875F;
constexpr float k_summer = 0.375F;

struct FoliageScene {
    a::MeshAsset     floor;
    a::MeshAsset     quad;
    a::MaterialAsset floor_mat;
    a::MaterialAsset leaves;
};

// A red floor and, 1 m above it, a green seasonal quad spanning x, z in
// [-1, 1], whose ramp is `ramp` (spring, summer, autumn, winter). The quad's
// base-colour alpha is `alpha`; `flags` adds to material_seasonal.
void make_scene(quat::test::GpuContext& g, FoliageScene& s, const std::array<glm::vec4, 4>& ramp,
                float alpha = 1.0F, std::uint32_t flags = 0) {
    auto floor = occ::upload_box(g, {-8.0F, -0.5F, -8.0F}, {8.0F, 0.0F, 8.0F});
    ASSERT_OK(floor);
    s.floor = std::move(*floor);
    auto quad = ss::upload_quad(g, 1.0F, 1.0F);
    ASSERT_OK(quad);
    s.quad = std::move(*quad);
    a::PbrMaterialParams red;
    red.base_color_factor = {0.8F, 0.1F, 0.1F, 1.0F};
    red.metallic_factor = 0.0F;
    red.roughness_factor = 1.0F;
    auto floor_mat = ss::upload_params(g, red);
    ASSERT_OK(floor_mat);
    s.floor_mat = std::move(*floor_mat);
    a::PbrMaterialParams green = red;
    green.base_color_factor = {0.1F, 0.4F, 0.1F, alpha};
    green.flags = a::material_seasonal | flags;
    green.season_ramp = ramp;
    auto leaves = ss::upload_params(g, green);
    ASSERT_OK(leaves);
    s.leaves = std::move(*leaves);
}

std::vector<r::DrawItem> draws(const FoliageScene& s) {
    return {{&s.floor, &s.floor_mat, glm::mat4(1.0F)}, {&s.quad, &s.leaves, glm::mat4(1.0F)}};
}

const occ::Camera& top_camera() {
    static const occ::Camera cam = occ::look_at({0.0F, 6.0F, 0.01F}, {0.0F, 0.0F, 0.0F});
    return cam;
}

// Albedo at world point `w` seen from above.
glm::ivec4 albedo_at(const quat::test::HostImage& img, glm::vec3 w) {
    const glm::uvec2 px = occ::project(top_camera().view_proj, w, ss::k_extent);
    return img.rgba8(px.x, px.y);
}

[[nodiscard]] bool is_leaf(glm::ivec4 c) { return c.g > 2 * c.r; }

// Every leaf cell over the quad: drawn exactly where the CPU reference keeps
// it (density 0.5 all year, so half the cells are gone).
TEST(GpuSeasonalFoliage, LeafDropMatchesTheCpuReferenceCellByCell) {
    QUAT_REQUIRE_GPU(g);
    FoliageScene s;
    const glm::vec4 half(1.0F, 1.0F, 1.0F, 0.5F);
    make_scene(*g, s, {half, half, half, half});
    auto p = ss::make_passes(*g);
    ASSERT_OK(p);
    p->mesh.set_season_phase(k_summer);
    auto albedo = ss::render_albedo(*g, *p, top_camera(), draws(s));
    ASSERT_OK(albedo);

    const float tree = a::seasonal_instance_hash(glm::vec3(0.0F)); // identity transform
    int kept = 0;
    int cells = 0;
    const float cell = a::k_leaf_cell_m;
    for (int ix = -6; ix < 6; ++ix) {
        for (int iz = -6; iz < 6; ++iz) {
            // Cell centres: well away from the cell borders.
            const glm::vec3 w((static_cast<float>(ix) + 0.5F) * cell, 1.0F,
                              (static_cast<float>(iz) + 0.5F) * cell);
            const bool want = a::seasonal_leaf_kept(0.5F, w, tree);
            EXPECT_EQ(is_leaf(albedo_at(*albedo, w)), want) << "cell " << ix << ", " << iz;
            kept += want ? 1 : 0;
            ++cells;
        }
    }
    EXPECT_GT(kept, cells / 4);
    EXPECT_LT(kept, 3 * cells / 4);
}

// The ramp's colour at the phase: autumn's key multiplies red by 3 here,
// summer's leaves the base colour; the ratio is the reference's.
TEST(GpuSeasonalFoliage, ColourRampFollowsThePhase) {
    QUAT_REQUIRE_GPU(g);
    FoliageScene s;
    const std::array<glm::vec4, 4> ramp{glm::vec4(1.0F), glm::vec4(1.0F),
                                        glm::vec4(3.0F, 1.0F, 1.0F, 1.0F), glm::vec4(1.0F)};
    make_scene(*g, s, ramp);
    auto p = ss::make_passes(*g);
    ASSERT_OK(p);
    const glm::vec3 centre(0.3F, 1.0F, 0.3F);
    p->mesh.set_season_phase(k_summer);
    auto summer = ss::render_albedo(*g, *p, top_camera(), draws(s));
    ASSERT_OK(summer);
    p->mesh.set_season_phase(k_autumn);
    auto autumn = ss::render_albedo(*g, *p, top_camera(), draws(s));
    ASSERT_OK(autumn);
    const glm::ivec4 cs = albedo_at(*summer, centre);
    const glm::ivec4 ca = albedo_at(*autumn, centre);
    a::PbrMaterialParams params;
    params.season_ramp = ramp;
    const float want = a::seasonal_look(params, k_autumn).tint.r; // spread 0: the phase itself
    EXPECT_NEAR(static_cast<float>(ca.r) / static_cast<float>(cs.r), want, 0.15F);
    EXPECT_NEAR(ca.g, cs.g, 2) << "green unchanged";
}

// Mid-winter: density 0, nothing of the quad is drawn; without a season in
// the scene it is drawn whole in its base colour.
TEST(GpuSeasonalFoliage, BareInWinterFullWithoutASeason) {
    QUAT_REQUIRE_GPU(g);
    FoliageScene s;
    make_scene(*g, s, {glm::vec4(1.0F), glm::vec4(1.0F), glm::vec4(1.0F), glm::vec4(1.0F, 1.0F, 1.0F, 0.0F)});
    auto p = ss::make_passes(*g);
    ASSERT_OK(p);
    p->mesh.set_season_phase(k_winter);
    auto winter = ss::render_albedo(*g, *p, top_camera(), draws(s));
    ASSERT_OK(winter);
    p->mesh.set_season_phase(std::nullopt);
    auto none = ss::render_albedo(*g, *p, top_camera(), draws(s));
    ASSERT_OK(none);
    for (int ix = -3; ix <= 3; ++ix) {
        for (int iz = -3; iz <= 3; ++iz) {
            const glm::vec3 w(0.27F * static_cast<float>(ix), 1.0F, 0.27F * static_cast<float>(iz));
            EXPECT_FALSE(is_leaf(albedo_at(*winter, w))) << ix << ", " << iz;
            EXPECT_TRUE(is_leaf(albedo_at(*none, w))) << ix << ", " << iz;
        }
    }
}

// Bare branches cast no leaf shadow: the floor under the quad's shadow is
// shadowed in summer and lit in mid-winter.
TEST(GpuSeasonalFoliage, FallenLeavesCastNoShadow) {
    QUAT_REQUIRE_GPU(g);
    FoliageScene s;
    make_scene(*g, s, {glm::vec4(1.0F), glm::vec4(1.0F), glm::vec4(1.0F), glm::vec4(1.0F, 1.0F, 1.0F, 0.0F)});
    auto p = ss::make_passes(*g);
    ASSERT_OK(p);
    const occ::Camera cam = ss::shadow_camera();
    // Only the floor in the GBuffer, so the camera sees the floor itself;
    // the leaves cast.
    const std::vector<r::DrawItem> floor_only{{&s.floor, &s.floor_mat, glm::mat4(1.0F)}};
    const auto casters = draws(s);
    const glm::vec3 shade(-1.0F, 0.0F, 0.0F); // the quad's shadow (sun at 45 degrees from +x)
    const glm::vec3 open(-1.5F, 0.0F, 2.2F);
    for (const auto& [phase, shadowed] : {std::pair{k_summer, true}, std::pair{k_winter, false}}) {
        p->mesh.set_season_phase(phase);
        p->shadow.set_season_phase(phase);
        auto hdr = ss::render_lit(*g, *p, cam, floor_only, casters);
        ASSERT_OK(hdr);
        const float lit = ss::luma(ss::mean_rgb(*hdr, cam, open));
        ASSERT_GT(lit, 0.1F);
        const float under = ss::luma(ss::mean_rgb(*hdr, cam, shade));
        if (shadowed) {
            EXPECT_LT(under, 0.3F * lit) << "summer canopy shades the floor";
        } else {
            EXPECT_GT(under, 0.85F * lit) << "the bare winter quad lets the sun through";
        }
    }
}

// The shadow casters drop the same cells as the GBuffer: at density 0.5 the
// floor is shadowed exactly under the cells the CPU reference keeps. The sun
// is 45 degrees from +x, so the cell at (x, 1, z) shadows (x - 1, 0, z).
TEST(GpuSeasonalFoliage, ShadowLeafDropMatchesTheCpuReferenceCellByCell) {
    QUAT_REQUIRE_GPU(g);
    FoliageScene s;
    const glm::vec4 half(1.0F, 1.0F, 1.0F, 0.5F);
    make_scene(*g, s, {half, half, half, half});
    auto p = ss::make_passes(*g);
    ASSERT_OK(p);
    p->mesh.set_season_phase(k_summer);
    p->shadow.set_season_phase(k_summer);
    const std::vector<r::DrawItem> floor_only{{&s.floor, &s.floor_mat, glm::mat4(1.0F)}};
    auto hdr = ss::render_lit(*g, *p, top_camera(), floor_only, draws(s));
    ASSERT_OK(hdr);
    const float lit = ss::luma(ss::mean_rgb(*hdr, top_camera(), {1.5F, 0.0F, 1.5F}));
    ASSERT_GT(lit, 0.1F);

    const float tree = a::seasonal_instance_hash(glm::vec3(0.0F));
    const float cell = a::k_leaf_cell_m;
    int kept = 0;
    int cells = 0;
    for (int ix = -5; ix < 5; ++ix) {
        for (int iz = -5; iz < 5; ++iz) {
            const glm::vec3 w((static_cast<float>(ix) + 0.5F) * cell, 1.0F,
                              (static_cast<float>(iz) + 0.5F) * cell);
            const bool want = a::seasonal_leaf_kept(0.5F, w, tree);
            const float under = ss::luma(ss::mean_rgb(*hdr, top_camera(), w - glm::vec3(1.0F, 1.0F, 0.0F)));
            if (want) {
                EXPECT_LT(under, 0.5F * lit) << "kept cell " << ix << ", " << iz << " casts";
            } else {
                EXPECT_GT(under, 0.7F * lit) << "dropped cell " << ix << ", " << iz << " casts nothing";
            }
            kept += want ? 1 : 0;
            ++cells;
        }
    }
    EXPECT_GT(kept, cells / 4);
    EXPECT_LT(kept, 3 * cells / 4);
}

// A seasonal material keeps its glTF alpha mode in both passes: OPAQUE
// ignores a base-colour alpha below the cutoff (drawn and casting whole),
// MASK cuts it out of the GBuffer and the shadow map alike.
TEST(GpuSeasonalFoliage, AlphaModeIsTheSameInBothPasses) {
    QUAT_REQUIRE_GPU(g);
    const glm::vec4 full(1.0F);
    const occ::Camera cam = ss::shadow_camera();
    const glm::vec3 shade(-1.0F, 0.0F, 0.0F);
    const glm::vec3 open(-1.5F, 0.0F, 2.2F);
    for (const bool masked : {false, true}) {
        FoliageScene s;
        make_scene(*g, s, {full, full, full, full}, 0.3F, masked ? a::material_alpha_mask : 0U);
        auto p = ss::make_passes(*g);
        ASSERT_OK(p);
        p->mesh.set_season_phase(k_summer);
        p->shadow.set_season_phase(k_summer);
        auto albedo = ss::render_albedo(*g, *p, top_camera(), draws(s));
        ASSERT_OK(albedo);
        EXPECT_EQ(is_leaf(albedo_at(*albedo, {0.3F, 1.0F, 0.3F})), !masked)
            << (masked ? "MASK cuts alpha 0.3 out" : "OPAQUE ignores alpha");
        const std::vector<r::DrawItem> floor_only{{&s.floor, &s.floor_mat, glm::mat4(1.0F)}};
        auto hdr = ss::render_lit(*g, *p, cam, floor_only, draws(s));
        ASSERT_OK(hdr);
        const float lit = ss::luma(ss::mean_rgb(*hdr, cam, open));
        ASSERT_GT(lit, 0.1F);
        const float under = ss::luma(ss::mean_rgb(*hdr, cam, shade));
        if (masked) {
            EXPECT_GT(under, 0.85F * lit) << "the cut-out quad casts nothing";
        } else {
            EXPECT_LT(under, 0.3F * lit) << "the opaque quad casts whole";
        }
    }
}

} // namespace
