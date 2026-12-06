// Deferred decals (R24.1): the CPU reference of the projection, fades,
// normal re-orientation, texture-LOD footprint and screen-space cull that
// lib/decal.slang / decal_cull.slang mirror, and the frame's selection.

#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include "engine/renderer/decal.hpp"

namespace {

namespace r = engine::renderer;

constexpr float k_pi = 3.14159265358979323846F;

[[nodiscard]] r::DecalGpu decal(const glm::mat4& world, r::DecalLook look = {}) {
    auto d = r::make_decal_gpu(world, look);
    EXPECT_TRUE(d.has_value());
    return d.value_or(r::DecalGpu{});
}

// A decal box of `size` (x width, y depth, z height) centred at `centre`.
[[nodiscard]] glm::mat4 box(glm::vec3 centre, glm::vec3 size) {
    return glm::scale(glm::translate(glm::mat4(1.0F), centre), size);
}

[[nodiscard]] glm::vec3 tilted(float degrees) {
    const float a = degrees * k_pi / 180.0F;
    return {std::sin(a), std::cos(a), 0.0F};
}

// Straight down over x, z in [-half, half] (as the wet-GBuffer fixture).
[[nodiscard]] glm::mat4 top_down(float half) {
    glm::mat4 m(0.0F);
    m[0] = {1.0F / half, 0.0F, 0.0F, 0.0F};
    m[1] = {0.0F, 0.0F, 0.01F, 0.0F};
    m[2] = {0.0F, 1.0F / half, 0.0F, 0.0F};
    m[3] = {0.0F, 0.0F, 0.5F, 1.0F};
    return m;
}

[[nodiscard]] glm::mat4 perspective_at(glm::vec3 eye, glm::vec3 target) {
    glm::mat4 proj = glm::perspective(glm::radians(60.0F), 1.0F, 0.1F, 200.0F);
    proj[1][1] *= -1.0F;
    return proj * glm::lookAt(eye, target, glm::vec3(0.0F, 1.0F, 0.0F));
}

void expect_vec3_near(const glm::vec3& a, const glm::vec3& b, float tol = 1e-4F) {
    EXPECT_NEAR(a.x, b.x, tol);
    EXPECT_NEAR(a.y, b.y, tol);
    EXPECT_NEAR(a.z, b.z, tol);
}

} // namespace

TEST(Decal, RejectsDegenerateAndNonAffineBoxes) {
    EXPECT_FALSE(r::make_decal_gpu(box({0, 0, 0}, {1, 0, 1}), {}).has_value());
    glm::mat4 projective(1.0F);
    projective[2][3] = 0.5F;
    EXPECT_FALSE(r::make_decal_gpu(projective, {}).has_value());
    glm::mat4 nan(1.0F);
    nan[3][0] = std::nanf("");
    EXPECT_FALSE(r::make_decal_gpu(nan, {}).has_value());
    EXPECT_TRUE(r::make_decal_gpu(box({0, 0, 0}, {1, 1, 1}), {}).has_value());
}

TEST(Decal, ClampsLookAndRecordsChannelsAndMirroring) {
    r::DecalLook look;
    look.color = {2.0F, -1.0F, 0.5F, std::nanf("")};
    look.roughness = 3.0F;
    look.angle_fade_start_deg = 70.0F;
    look.angle_fade_end_deg = 30.0F; // before the start: clamped to it
    look.channels = 0xFFFFFFFFU;
    look.albedo_slot = 3;
    const r::DecalGpu d = decal(box({0, 0, 0}, {-1, 1, 1}), look);
    EXPECT_EQ(d.color, glm::vec4(1.0F, 0.0F, 0.5F, 1.0F));
    EXPECT_EQ(d.surface.x, 1.0F);
    EXPECT_FLOAT_EQ(d.fade.x, d.fade.y);
    EXPECT_EQ(d.textures.x, 3U);
    EXPECT_EQ(d.textures.y, r::decal_no_texture);
    EXPECT_EQ(d.textures.w, r::decal_channel_mask | r::decal_flag_mirrored);
    EXPECT_EQ(decal(box({0, 0, 0}, {1, 1, 1})).textures.w & r::decal_flag_mirrored, 0U);
}

// R24.3: the emissive radiance is clamped non-negative, bad values become 0,
// and the record is the 176 bytes the shader reads.
TEST(Decal, RecordsEmissiveRadiance) {
    static_assert(sizeof(r::DecalGpu) == 176);
    r::DecalLook look;
    look.channels = r::decal_channel_emissive;
    look.emissive = {2.5F, -1.0F, std::numeric_limits<float>::quiet_NaN()};
    const r::DecalGpu d = decal(box({0, 0, 0}, {1, 1, 1}), look);
    EXPECT_EQ(d.emissive, glm::vec4(2.5F, 0.0F, 0.0F, 0.0F));
    EXPECT_EQ(d.textures.w & r::decal_channel_emissive, r::decal_channel_emissive);
    EXPECT_EQ(decal(box({0, 0, 0}, {1, 1, 1})).emissive, glm::vec4(0.0F));
}

TEST(Decal, ProjectsWorldPointsIntoTheBoxAndItsTexture) {
    // 2 m wide (x), 0.5 m deep (y), 4 m tall (z), at (1, 0, 2).
    const r::DecalGpu d = decal(box({1, 0, 2}, {2, 0.5F, 4}));
    const glm::vec3 q = r::decal_local(d, {1.5F, 0.1F, 1.0F});
    expect_vec3_near(q, {0.25F, 0.2F, -0.25F});
    EXPECT_TRUE(r::decal_inside(q));
    const glm::vec2 uv = r::decal_uv(q);
    EXPECT_NEAR(uv.x, 0.75F, 1e-5F);
    EXPECT_NEAR(uv.y, 0.25F, 1e-5F); // the image's top edge lies toward -Z
    EXPECT_FALSE(r::decal_inside(r::decal_local(d, {1.0F, 0.3F, 2.0F}))); // above the box
    EXPECT_FALSE(r::decal_inside(r::decal_local(d, {2.1F, 0.0F, 2.0F}))); // beside it
    expect_vec3_near(r::decal_axis_u(d), {1, 0, 0});
    expect_vec3_near(r::decal_axis_n(d), {0, 1, 0});
}

TEST(Decal, RotatedBoxProjectsAlongItsOwnAxis) {
    // Rotated onto a wall facing +Z: the box's +Y now points along +Z.
    const glm::mat4 world =
        glm::rotate(glm::translate(glm::mat4(1.0F), {0, 1, 0}), k_pi / 2.0F, {1, 0, 0}) *
        glm::scale(glm::mat4(1.0F), {1.0F, 0.2F, 1.0F});
    const r::DecalGpu d = decal(world);
    expect_vec3_near(r::decal_axis_n(d), {0, 0, 1});
    EXPECT_TRUE(r::decal_inside(r::decal_local(d, {0.3F, 1.2F, 0.05F})));
    EXPECT_FALSE(r::decal_inside(r::decal_local(d, {0.3F, 1.2F, 0.2F})));
    EXPECT_NEAR(r::decal_angle_fade(d, {0, 0, 1}), 1.0F, 1e-6F);
    EXPECT_EQ(r::decal_angle_fade(d, {0, 1, 0}), 0.0F); // the floor below the wall
}

TEST(Decal, AngleFadeFollowsTheSurfaceTilt) {
    r::DecalLook look;
    look.angle_fade_start_deg = 40.0F;
    look.angle_fade_end_deg = 70.0F;
    const r::DecalGpu d = decal(box({0, 0, 0}, {1, 1, 1}), look);
    EXPECT_FLOAT_EQ(r::decal_angle_fade(d, tilted(0.0F)), 1.0F);
    EXPECT_FLOAT_EQ(r::decal_angle_fade(d, tilted(39.0F)), 1.0F);
    const float mid = r::decal_angle_fade(d, tilted(55.0F));
    EXPECT_GT(mid, 0.1F);
    EXPECT_LT(mid, 0.9F);
    EXPECT_GT(r::decal_angle_fade(d, tilted(50.0F)), r::decal_angle_fade(d, tilted(60.0F)));
    EXPECT_EQ(r::decal_angle_fade(d, tilted(71.0F)), 0.0F);
    EXPECT_EQ(r::decal_angle_fade(d, {0, -1, 0}), 0.0F); // facing away
}

TEST(Decal, EdgeFadeThinsTowardTheBoxFaces) {
    r::DecalLook look;
    look.edge_fade = 0.2F;
    const r::DecalGpu d = decal(box({0, 0, 0}, {1, 1, 1}), look);
    EXPECT_EQ(r::decal_edge_fade(d, 0.0F), 1.0F);
    EXPECT_EQ(r::decal_edge_fade(d, 0.39F), 1.0F);
    EXPECT_GT(r::decal_edge_fade(d, 0.45F), 0.0F);
    EXPECT_LT(r::decal_edge_fade(d, 0.45F), 1.0F);
    EXPECT_EQ(r::decal_edge_fade(d, -0.5F), 0.0F);
    look.edge_fade = 0.0F;
    EXPECT_EQ(r::decal_edge_fade(decal(box({0, 0, 0}, {1, 1, 1}), look), 0.5F), 1.0F);
}

TEST(Decal, DistanceFadeMeasuresToTheNearestPointOfTheBox) {
    r::DecalLook look;
    look.fade_distance = 20.0F;
    look.fade_length = 5.0F;
    const r::DecalGpu d = decal(box({0, 0, 0}, {10, 1, 10}), look);
    // 14 m past the box's +X face (at x = 5): fully drawn.
    EXPECT_EQ(r::decal_distance_fade(d, {19.0F, 0.0F, 0.0F}), 1.0F);
    const float mid = r::decal_distance_fade(d, {22.5F, 0.0F, 0.0F});
    EXPECT_GT(mid, 0.0F);
    EXPECT_LT(mid, 1.0F);
    EXPECT_EQ(r::decal_distance_fade(d, {26.0F, 0.0F, 0.0F}), 0.0F);
    EXPECT_EQ(r::decal_distance_fade(decal(box({0, 0, 0}, {1, 1, 1})), {1e4F, 0, 0}), 1.0F);
}

TEST(Decal, ReorientsItsNormalOntoTheSurface) {
    const r::DecalGpu d = decal(box({0, 0, 0}, {1, 1, 1}));
    // On flat ground: tangent +X, bitangent -Z (the image's up), normal +Y.
    expect_vec3_near(r::decal_reorient_normal(d, {0, 1, 0}, {0, 0, 1}), {0, 1, 0});
    expect_vec3_near(r::decal_reorient_normal(d, {0, 1, 0}, {1, 0, 0}), {1, 0, 0});
    expect_vec3_near(r::decal_reorient_normal(d, {0, 1, 0}, {0, 1, 0}), {0, 0, -1});
    // On a surface tilted toward +X (its own normal map, say): the decal's
    // flat normal is the surface's, and a tilt stays perpendicular-relative.
    const glm::vec3 n = tilted(30.0F);
    expect_vec3_near(r::decal_reorient_normal(d, n, {0, 0, 1}), n);
    const glm::vec3 ts = glm::normalize(glm::vec3(0.3F, -0.2F, 0.9F));
    const glm::vec3 out = r::decal_reorient_normal(d, n, ts);
    EXPECT_NEAR(glm::dot(out, n), ts.z, 1e-5F);
    EXPECT_NEAR(glm::length(out), 1.0F, 1e-5F);
    // A mirrored box keeps its image's up along -Z.
    const r::DecalGpu m = decal(box({0, 0, 0}, {-1, 1, 1}));
    expect_vec3_near(r::decal_reorient_normal(m, {0, 1, 0}, {0, 1, 0}), {0, 0, -1});
    expect_vec3_near(r::decal_reorient_normal(m, {0, 1, 0}, {1, 0, 0}), {-1, 0, 0});
}

TEST(Decal, UvFootprintIsTheRayDifferentialOnTheSurfacePlane) {
    // Top-down view over 16 m at 64 px: 0.25 m per pixel. A 2 m x 4 m decal
    // steps 1/8 of its width per pixel along x and 1/16 of its height
    // along y (clip y follows +z here).
    const glm::mat4 vp = top_down(8.0F);
    const glm::mat4 inv = glm::inverse(vp);
    const r::DecalGpu d = decal(box({0, 0, 0}, {2, 1, 4}));
    const r::DecalUvGradients g =
        r::decal_uv_gradients(d, inv, {32, 32}, {64, 64}, {0.125F, 0.0F, 0.125F}, {0, 1, 0});
    EXPECT_NEAR(g.ddx.x, 0.125F, 1e-4F);
    EXPECT_NEAR(g.ddx.y, 0.0F, 1e-4F);
    EXPECT_NEAR(g.ddy.x, 0.0F, 1e-4F);
    EXPECT_NEAR(g.ddy.y, 0.0625F, 1e-4F);

    // Perspective: the footprint is the difference of the neighbours' hits
    // on the plane, whatever geometry those neighbours actually see.
    const glm::vec3 eye(0.0F, 3.0F, 6.0F);
    const glm::mat4 pvp = perspective_at(eye, {0.0F, 0.0F, 0.0F});
    const glm::mat4 pinv = glm::inverse(pvp);
    const glm::vec4 c = pvp * glm::vec4(0.0F, 0.0F, 0.0F, 1.0F);
    const glm::vec2 pixel = glm::floor((glm::vec2(c) / c.w * 0.5F + 0.5F) * 256.0F);
    const glm::vec2 centre_ndc = (pixel + 0.5F) / 256.0F * 2.0F - 1.0F;
    const auto ground_hit = [&](glm::vec2 ndc) {
        glm::vec4 a = pinv * glm::vec4(ndc, 0.0F, 1.0F);
        glm::vec4 b = pinv * glm::vec4(ndc, 1.0F, 1.0F);
        const glm::vec3 o = glm::vec3(a) / a.w;
        const glm::vec3 dir = glm::vec3(b) / b.w - o;
        return o + dir * (-o.y / dir.y);
    };
    const glm::vec3 p = ground_hit(centre_ndc);
    const glm::vec3 px = ground_hit(centre_ndc + glm::vec2(2.0F / 256.0F, 0.0F));
    const r::DecalUvGradients pg =
        r::decal_uv_gradients(d, pinv, pixel, {256, 256}, p, {0, 1, 0});
    EXPECT_NEAR(pg.ddx.x, (px.x - p.x) / 2.0F, 1e-4F);
    EXPECT_NEAR(pg.ddx.y, (px.z - p.z) / 4.0F, 1e-4F);
    EXPECT_GT(pg.ddy.y, 0.0F);
    // At grazing incidence the footprint is limited.
    const r::DecalUvGradients graze =
        r::decal_uv_gradients(d, pinv, pixel, {256, 256}, p, glm::normalize(eye - p), 0.25F);
    EXPECT_LE(glm::length(graze.ddx), 0.25F + 1e-6F);
    const r::DecalUvGradients edge =
        r::decal_uv_gradients(d, pinv, pixel, {256, 256}, p, glm::normalize(glm::cross(eye - p, {1, 0, 0})), 0.25F);
    EXPECT_LE(glm::length(edge.ddy), 0.25F + 1e-6F);
}

TEST(Decal, ScreenBoundsCoverTheProjectedBoxAndCullTheRest) {
    const glm::vec3 eye(0.0F, 2.0F, 8.0F);
    const glm::mat4 vp = perspective_at(eye, {0.0F, 0.0F, 0.0F});
    const glm::vec2 extent(320.0F, 240.0F);
    const r::DecalGpu d = decal(box({0, 0, 0}, {2, 1, 2}));
    const r::DecalBoundsGpu b = r::decal_screen_bounds(d, vp, extent, eye);
    ASSERT_FALSE(r::decal_bounds_empty(b));
    // Every point of the box projects inside the rectangle and depth range.
    for (const glm::vec3 p : {glm::vec3(0, 0, 0), glm::vec3(1, 0.5F, 1), glm::vec3(-1, -0.5F, -1),
                              glm::vec3(1, -0.5F, -1)}) {
        const glm::vec4 c = vp * glm::vec4(p, 1.0F);
        const glm::vec3 ndc = glm::vec3(c) / c.w;
        const glm::vec2 px = (glm::vec2(ndc) * 0.5F + 0.5F) * extent;
        EXPECT_GE(px.x, b.rect.x);
        EXPECT_LE(px.x, b.rect.z + 1.0F);
        EXPECT_GE(px.y, b.rect.y);
        EXPECT_LE(px.y, b.rect.w + 1.0F);
        EXPECT_GE(ndc.z, b.depth.x - 1e-6F);
        EXPECT_LE(ndc.z, b.depth.y + 1e-6F);
    }
    EXPECT_EQ(b.depth.z, 1.0F);
    // Behind the camera, and beside the frustum: culled.
    EXPECT_TRUE(r::decal_bounds_empty(r::decal_screen_bounds(decal(box({0, 0, 20}, {2, 1, 2})), vp, extent, eye)));
    EXPECT_TRUE(r::decal_bounds_empty(r::decal_screen_bounds(decal(box({60, 0, 0}, {2, 1, 2})), vp, extent, eye)));
    // Around the camera: the whole screen, from the near plane.
    const r::DecalBoundsGpu around =
        r::decal_screen_bounds(decal(box(eye, {4, 4, 4})), vp, extent, eye);
    EXPECT_EQ(around.rect, glm::vec4(0.0F, 0.0F, 319.0F, 239.0F));
    EXPECT_EQ(around.depth.x, 0.0F);
    // Past its fade distance: culled.
    r::DecalLook near_only;
    near_only.fade_distance = 3.0F;
    near_only.fade_length = 1.0F;
    EXPECT_TRUE(r::decal_bounds_empty(r::decal_screen_bounds(decal(box({0, 0, 0}, {2, 1, 2}), near_only), vp, extent, eye)));
}

TEST(Decal, SelectionSortsByOrderThenSceneOrderAndKeepsTheNearest) {
    const auto at = [](float x, std::int32_t order, std::uint32_t seq, float fade = 0.0F) {
        r::DecalLook look;
        look.fade_distance = fade;
        look.fade_length = 0.0F;
        return r::DecalCandidate{decal(box({x, 0, 0}, {1, 1, 1}), look), order, seq};
    };
    const std::vector<r::DecalCandidate> c{at(1, 2, 0), at(2, -1, 1), at(3, 2, 2), at(4, 0, 3),
                                           at(50, 0, 4, 10.0F)};
    const std::vector<std::uint32_t> all = r::select_decals(c, {0, 0, 0});
    // The last is past its fade distance.
    EXPECT_EQ(all, (std::vector<std::uint32_t>{1, 3, 0, 2}));
    // The two nearest, still in draw order.
    EXPECT_EQ(r::select_decals(c, {0, 0, 0}, 2), (std::vector<std::uint32_t>{1, 0}));
}

// With the view, the cap is spent on decals that can be seen: 1100 decals
// behind the camera are nearer than the 400 in front of it, so the nearest
// 1024 would all be behind it.
TEST(Decal, FrustumCullsBeforeTheCap) {
    const glm::mat4 view = glm::lookAt(glm::vec3(0.0F), glm::vec3(0.0F, 0.0F, -1.0F),
                                       glm::vec3(0.0F, 1.0F, 0.0F));
    glm::mat4 proj = glm::perspective(glm::radians(60.0F), 1.0F, 0.1F, 100.0F);
    proj[1][1] *= -1.0F;
    const r::DecalView decal_view{proj * view, glm::vec2(64.0F)};
    std::vector<r::DecalCandidate> c;
    for (std::uint32_t i = 0; i < 1500; ++i) {
        const bool behind = i < 1100;
        const float x = static_cast<float>(i % 20) * 0.5F - 5.0F;
        const float z = behind ? 5.0F + static_cast<float>(i) * 0.01F
                               : -20.0F - static_cast<float>(i - 1100) * 0.1F;
        c.push_back({decal(box({x, 0.0F, z}, {1, 1, 1})), 0, i});
    }
    const std::vector<std::uint32_t> blind = r::select_decals(c, {0, 0, 0});
    ASSERT_EQ(blind.size(), std::size_t{r::decal_max_count});
    EXPECT_LT(blind.back(), 1100U) << "without the view the budget goes to decals behind the camera";
    const std::vector<std::uint32_t> seen =
        r::select_decals(c, {0, 0, 0}, r::decal_max_count, &decal_view);
    ASSERT_EQ(seen.size(), std::size_t{400});
    for (const std::uint32_t i : seen) EXPECT_GE(i, 1100U);
}

TEST(Decal, ViewDropsOnlyWhatTheGpuCullWould) {
    const glm::mat4 view = glm::lookAt(glm::vec3(0.0F, 0.0F, 10.0F), glm::vec3(0.0F),
                                       glm::vec3(0.0F, 1.0F, 0.0F));
    glm::mat4 proj = glm::perspective(glm::radians(60.0F), 1.0F, 0.1F, 100.0F);
    proj[1][1] *= -1.0F;
    const r::DecalView decal_view{proj * view, glm::vec2(64.0F)};
    const std::vector<r::DecalCandidate> c{
        {decal(box({0, 0, 0}, {2, 2, 2})), 0, 0},
        {decal(box({500, 0, 0}, {2, 2, 2})), 0, 1},  // far to the side
        {decal(box({0, 0, 40}, {2, 2, 2})), 0, 2}};  // behind the camera
    EXPECT_EQ(r::select_decals(c, {0, 0, 10}, r::decal_max_count, &decal_view),
              (std::vector<std::uint32_t>{0}));
    EXPECT_EQ(r::select_decals(c, {0, 0, 10}).size(), 3U) << "no view: only the cap and the fade";
    for (const r::DecalCandidate& cand : c) {
        const bool kept = !r::decal_bounds_empty(
            r::decal_screen_bounds(cand.gpu, decal_view.view_proj, decal_view.extent, {0, 0, 10}));
        EXPECT_EQ(kept, cand.sequence == 0U);
    }
}
