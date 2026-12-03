// Clustered decals for forward-shaded surfaces (R24.2): the CPU reference of
// the cluster binning (decal_cluster_cull.slang) and of the forward apply
// (lib/forward_decal.slang).

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <random>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include "engine/renderer/decal_clusters.hpp"

namespace {

namespace r = engine::renderer;

[[nodiscard]] r::DecalGpu decal(const glm::mat4& world, r::DecalLook look = {}) {
    auto d = r::make_decal_gpu(world, look);
    EXPECT_TRUE(d.has_value());
    return d.value_or(r::DecalGpu{});
}

// A box whose columns are `edges` (full edge vectors) around `centre`.
[[nodiscard]] glm::mat4 frame(glm::vec3 centre, glm::vec3 e0, glm::vec3 e1, glm::vec3 e2) {
    glm::mat4 m(1.0F);
    m[0] = glm::vec4(e0, 0.0F);
    m[1] = glm::vec4(e1, 0.0F);
    m[2] = glm::vec4(e2, 0.0F);
    m[3] = glm::vec4(centre, 1.0F);
    return m;
}

// Brute force: the largest gap between the two boxes' corner projections
// on the given unit axes.
[[nodiscard]] float corner_gap(const r::DecalViewBox& b, const r::ClusterAabb& a,
                               const std::vector<glm::vec3>& axes) {
    float best = -std::numeric_limits<float>::infinity();
    for (const glm::vec3& l : axes) {
        float blo = std::numeric_limits<float>::infinity();
        float bhi = -blo;
        float alo = blo;
        float ahi = -blo;
        for (int i = 0; i < 8; ++i) {
            const float sx = (i & 1) != 0 ? 0.5F : -0.5F;
            const float sy = (i & 2) != 0 ? 0.5F : -0.5F;
            const float sz = (i & 4) != 0 ? 0.5F : -0.5F;
            const glm::vec3 corner =
                b.centre + b.edges[0] * sx + b.edges[1] * sy + b.edges[2] * sz;
            const float pb = glm::dot(corner, l);
            const glm::vec3 ca((i & 1) != 0 ? a.max.x : a.min.x, (i & 2) != 0 ? a.max.y : a.min.y,
                               (i & 4) != 0 ? a.max.z : a.min.z);
            const float pa = glm::dot(ca, l);
            blo = std::min(blo, pb);
            bhi = std::max(bhi, pb);
            alo = std::min(alo, pa);
            ahi = std::max(ahi, pa);
        }
        best = std::max(best, std::max(alo - bhi, blo - ahi));
    }
    return best;
}

[[nodiscard]] std::vector<glm::vec3> face_axes(const r::DecalViewBox& b) {
    std::vector<glm::vec3> out{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    out.push_back(glm::normalize(glm::cross(b.edges[1], b.edges[2])));
    out.push_back(glm::normalize(glm::cross(b.edges[2], b.edges[0])));
    out.push_back(glm::normalize(glm::cross(b.edges[0], b.edges[1])));
    return out;
}

[[nodiscard]] std::vector<glm::vec3> all_axes(const r::DecalViewBox& b) {
    std::vector<glm::vec3> out = face_axes(b);
    for (const glm::vec3& e : b.edges) {
        for (const glm::vec3 a : {glm::vec3(1, 0, 0), glm::vec3(0, 1, 0), glm::vec3(0, 0, 1)}) {
            const glm::vec3 c = glm::cross(e, a);
            if (glm::dot(c, c) > 1e-10F * glm::dot(e, e)) out.push_back(glm::normalize(c));
        }
    }
    return out;
}

const r::ClusterAabb k_unit{glm::vec3(-1.0F), glm::vec3(1.0F)};

TEST(DecalClusters, SeparationMatchesTheCornerProjectionsOnEveryAxis) {
    std::mt19937 rng(7);
    std::uniform_real_distribution<float> u(-1.0F, 1.0F);
    for (int i = 0; i < 200; ++i) {
        const glm::vec3 centre(u(rng) * 3.0F, u(rng) * 3.0F, u(rng) * 3.0F);
        // Sheared and mirrored frames included: the test is exact for parallelepipeds.
        const glm::vec3 e0(u(rng) * 2.0F, u(rng), u(rng));
        const glm::vec3 e1(u(rng), u(rng) * 2.0F, u(rng));
        const glm::vec3 e2(u(rng), u(rng), u(rng) * 2.0F);
        if (std::abs(glm::determinant(glm::mat3(e0, e1, e2))) < 1e-3F) continue;
        const r::DecalViewBox b =
            r::decal_view_box(decal(frame(centre, e0, e1, e2)), glm::mat4(1.0F));
        EXPECT_NEAR(r::decal_box_separation(b, k_unit), corner_gap(b, k_unit, all_axes(b)), 1e-4F)
            << "box " << i;
    }
}

TEST(DecalClusters, AnEdgeCrossAxisSeparatesWhatTheFaceAxesCannot) {
    // A thin rod along (1, -1, 1) passing the AABB's +x +y edge: every face
    // normal of either box sees overlapping intervals, only cross(rod, z)
    // = (1, 1, 0) separates them (Ericson 4.4.1's edge-edge case).
    const glm::vec3 d = glm::normalize(glm::vec3(1.0F, -1.0F, 1.0F));
    const glm::vec3 n = glm::normalize(glm::vec3(1.0F, 1.0F, 0.0F));
    const glm::vec3 w = glm::cross(d, n);
    const float c30 = std::cos(0.5236F);
    const float s30 = std::sin(0.5236F);
    const glm::vec3 a = c30 * n + s30 * w; // cross-section axes turned off (1, 1, 0)
    const glm::vec3 b = -s30 * n + c30 * w;
    const glm::vec3 centre = n * (std::sqrt(2.0F) + 0.15F);
    const r::DecalViewBox rod = r::decal_view_box(
        decal(frame(centre, d * 6.0F, a * 0.05F, b * 0.05F)), glm::mat4(1.0F));
    ASSERT_LT(corner_gap(rod, k_unit, face_axes(rod)), 0.0F) << "the fixture needs a cross axis";
    EXPECT_GT(r::decal_box_separation(rod, k_unit), 0.1F);
    EXPECT_FALSE(r::decal_box_overlaps(rod, k_unit));

    // Moved onto the edge, it touches.
    const r::DecalViewBox touching = r::decal_view_box(
        decal(frame(n * std::sqrt(2.0F), d * 6.0F, a * 0.05F, b * 0.05F)), glm::mat4(1.0F));
    EXPECT_TRUE(r::decal_box_overlaps(touching, k_unit));
}

TEST(DecalClusters, BinsADecalOnlyIntoTheClustersItsBoxTouches) {
    const glm::mat4 view = glm::lookAt(glm::vec3(0.0F, 2.0F, 6.0F), glm::vec3(0.0F, 0.0F, 0.0F),
                                       glm::vec3(0.0F, 1.0F, 0.0F));
    glm::mat4 proj = glm::perspective(glm::radians(60.0F), 16.0F / 9.0F, 0.1F, 100.0F);
    proj[1][1] *= -1.0F;
    auto params = r::make_cluster_params(view, proj, 0);
    ASSERT_TRUE(params.has_value());

    // A long, thin, rotated strip: its bounding sphere would cover far more.
    const glm::mat4 world = glm::scale(
        glm::rotate(glm::translate(glm::mat4(1.0F), glm::vec3(0.5F, 0.0F, 0.0F)), 0.6F,
                    glm::vec3(0.0F, 1.0F, 0.0F)),
        glm::vec3(4.0F, 0.2F, 0.3F));
    const std::array<r::DecalGpu, 3> decals{decal(world), decal(world), decal(world)};
    r::DecalBoundsGpu visible;
    visible.rect = {0.0F, 0.0F, 10.0F, 10.0F};
    visible.depth = {0.0F, 1.0F, 1.0F, 0.0F};
    r::DecalBoundsGpu culled; // empty rect
    r::DecalBoundsGpu faded = visible;
    faded.depth.z = 0.0F;
    const std::array<r::DecalBoundsGpu, 3> bounds{visible, culled, faded};

    const auto lists = r::assign_decals_to_clusters(*params, decals, bounds);
    ASSERT_EQ(lists.size(), r::cluster_count);
    const r::DecalViewBox box = r::decal_view_box(decals[0], view);
    const float radius = 0.5F * glm::length(box.edges[0] + box.edges[1] + box.edges[2]);
    std::uint32_t hit = 0;
    std::uint32_t sphere_hit = 0;
    for (std::uint32_t c = 0; c < r::cluster_count; ++c) {
        const glm::uvec3 g(c % r::cluster_grid_x, (c / r::cluster_grid_x) % r::cluster_grid_y,
                           c / (r::cluster_grid_x * r::cluster_grid_y));
        const r::ClusterAabb aabb = r::cluster_aabb(*params, g);
        const bool sphere = r::sphere_overlaps_aabb(aabb, box.centre, radius);
        sphere_hit += sphere ? 1U : 0U;
        if (lists[c].empty()) continue;
        ++hit;
        EXPECT_EQ(lists[c], std::vector<std::uint32_t>{0U})
            << "culled and faded decals bin nowhere";
        EXPECT_TRUE(sphere) << "cluster " << c << " is outside the box's bounding sphere";
    }
    // The cluster holding the box's centre has it.
    const glm::uvec3 centre_cluster = r::cluster_of_view_position(*params, box.centre);
    EXPECT_FALSE(lists[r::cluster_index(centre_cluster)].empty());
    EXPECT_GT(hit, 0U);
    EXPECT_LT(hit * 2U, sphere_hit) << "the SAT should bin a thin strip far tighter than a sphere";
}

TEST(DecalClusters, KeepsTheDrawOrderInEveryCluster) {
    const glm::mat4 view = glm::lookAt(glm::vec3(0.0F, 0.0F, 5.0F), glm::vec3(0.0F),
                                       glm::vec3(0.0F, 1.0F, 0.0F));
    glm::mat4 proj = glm::perspective(glm::radians(70.0F), 1.0F, 0.1F, 50.0F);
    proj[1][1] *= -1.0F;
    auto params = r::make_cluster_params(view, proj, 0);
    ASSERT_TRUE(params.has_value());
    std::vector<r::DecalGpu> decals;
    for (int i = 0; i < 5; ++i) {
        decals.push_back(decal(glm::scale(
            glm::translate(glm::mat4(1.0F), glm::vec3(0.2F * static_cast<float>(i), 0.0F, 0.0F)),
            glm::vec3(1.0F))));
    }
    r::DecalBoundsGpu visible;
    visible.rect = {0.0F, 0.0F, 1.0F, 1.0F};
    visible.depth = {0.0F, 1.0F, 1.0F, 0.0F};
    const std::vector<r::DecalBoundsGpu> bounds(decals.size(), visible);
    const auto lists = r::assign_decals_to_clusters(*params, decals, bounds);
    std::size_t total = 0;
    for (const auto& l : lists) {
        EXPECT_TRUE(std::is_sorted(l.begin(), l.end()));
        total += l.size();
    }
    EXPECT_GT(total, 0U);
}

// ---- forward apply ----------------------------------------------------------

// A 2 m x 2 m decal, 1 m deep, projecting straight down onto y = 0.
[[nodiscard]] r::DecalGpu floor_decal(r::DecalLook look = {}) {
    return decal(glm::scale(glm::mat4(1.0F), glm::vec3(2.0F, 1.0F, 2.0F)), look);
}

TEST(DecalClusters, ForwardOpacityFadesAndRespectsTwoSidedSurfaces) {
    r::DecalLook look;
    look.color = {1.0F, 0.0F, 0.0F, 0.8F};
    look.edge_fade = 0.0F;
    const r::DecalGpu d = floor_decal(look);
    const glm::vec3 up(0.0F, 1.0F, 0.0F);
    EXPECT_FLOAT_EQ(r::forward_decal_opacity(d, 1.0F, glm::vec3(0.0F), up, false), 0.8F);
    EXPECT_FLOAT_EQ(r::forward_decal_opacity(d, 0.5F, glm::vec3(0.0F), up, false), 0.4F);
    EXPECT_EQ(r::forward_decal_opacity(d, 1.0F, glm::vec3(1.5F, 0.0F, 0.0F), up, false), 0.0F)
        << "outside the box";
    // A face looking away from the projector: one-sided surfaces take
    // nothing, a two-sided pane takes it on the face toward the projector.
    EXPECT_EQ(r::forward_decal_opacity(d, 1.0F, glm::vec3(0.0F), -up, false), 0.0F);
    EXPECT_FLOAT_EQ(r::forward_decal_opacity(d, 1.0F, glm::vec3(0.0F), -up, true), 0.8F);
}

TEST(DecalClusters, AlbedoPaintsAnOpaqueLayerOverTheSurface) {
    r::DecalLook look;
    look.color = {1.0F, 0.0F, 0.0F, 1.0F};
    look.channels = r::decal_channel_albedo;
    const r::DecalGpu d = floor_decal(look);

    // Half-transparent blue glass under a fully opaque red decal: red, opaque,
    // and no longer transmitting.
    r::ForwardDecalSurface glass;
    glass.albedo = {0.0F, 0.0F, 1.0F};
    glass.alpha = 0.5F;
    glass.transmission = 1.0F;
    ASSERT_TRUE(r::apply_forward_decal(glass, d, 1.0F, {}, false));
    EXPECT_FLOAT_EQ(glass.alpha, 1.0F);
    EXPECT_NEAR(glass.albedo.r, 1.0F, 1e-6F);
    EXPECT_NEAR(glass.albedo.b, 0.0F, 1e-6F);
    EXPECT_FLOAT_EQ(glass.transmission, 0.0F);

    // Half opacity over a half-covered surface: Porter-Duff "over".
    r::ForwardDecalSurface s;
    s.albedo = {0.0F, 0.0F, 1.0F};
    s.alpha = 0.5F;
    s.transmission = 0.8F;
    ASSERT_TRUE(r::apply_forward_decal(s, d, 0.5F, {}, false));
    EXPECT_FLOAT_EQ(s.alpha, 0.75F);
    EXPECT_NEAR(s.albedo.r, 0.5F / 0.75F, 1e-6F); // (1 * 0.5) / 0.75
    EXPECT_NEAR(s.albedo.b, 0.25F / 0.75F, 1e-6F);
    EXPECT_FLOAT_EQ(s.transmission, 0.4F);

    // The albedo texture's alpha scales the opacity; zero changes nothing.
    r::ForwardDecalSurface clear = s;
    r::ForwardDecalSamples transparent_texel;
    transparent_texel.albedo = glm::vec4(1.0F, 1.0F, 1.0F, 0.0F);
    EXPECT_FALSE(r::apply_forward_decal(clear, d, 1.0F, transparent_texel, false));
    EXPECT_EQ(clear.alpha, s.alpha);

    // On an opaque surface it is the deferred pass's lerp.
    r::ForwardDecalSurface opaque;
    opaque.albedo = glm::vec3(0.2F);
    ASSERT_TRUE(r::apply_forward_decal(opaque, d, 0.25F, {}, false));
    EXPECT_FLOAT_EQ(opaque.alpha, 1.0F);
    EXPECT_NEAR(opaque.albedo.r, 0.2F + (1.0F - 0.2F) * 0.25F, 1e-6F);
}

TEST(DecalClusters, SurfaceChannelsLeaveCoverageAlone) {
    r::DecalLook look;
    look.channels = r::decal_channel_roughness | r::decal_channel_metallic;
    look.roughness = 0.1F;
    look.metallic = 1.0F;
    const r::DecalGpu d = floor_decal(look);
    r::ForwardDecalSurface s;
    s.alpha = 0.3F;
    s.roughness = 0.9F;
    s.metallic = 0.0F;
    s.transmission = 1.0F;
    r::ForwardDecalSamples orm;
    orm.orm = {1.0F, 0.5F, 0.5F, 1.0F};
    ASSERT_TRUE(r::apply_forward_decal(s, d, 0.5F, orm, false));
    EXPECT_FLOAT_EQ(s.alpha, 0.3F);
    EXPECT_FLOAT_EQ(s.transmission, 1.0F) << "a scratch on glass still lets light through";
    EXPECT_NEAR(s.roughness, 0.9F + (0.05F - 0.9F) * 0.5F, 1e-6F);
    EXPECT_NEAR(s.metallic, 0.25F, 1e-6F);
}

TEST(DecalClusters, NormalFollowsTheFaceTowardTheProjector) {
    r::DecalLook look;
    look.channels = r::decal_channel_normal;
    look.normal_slot = 0; // has a normal texture
    const r::DecalGpu d = floor_decal(look);
    const glm::vec3 bump = glm::normalize(glm::vec3(0.5F, 0.0F, 1.0F)); // tilted toward +u
    r::ForwardDecalSamples samples;
    samples.normal_ts = bump;

    r::ForwardDecalSurface front;
    ASSERT_TRUE(r::apply_forward_decal(front, d, 1.0F, samples, false));
    EXPECT_NEAR(front.normal.x, bump.x, 1e-5F);
    EXPECT_GT(front.normal.y, 0.0F);

    // The back face of a two-sided pane: the bump is applied on the face
    // toward the projector and the normal keeps facing down.
    r::ForwardDecalSurface back;
    back.normal = {0.0F, -1.0F, 0.0F};
    ASSERT_TRUE(r::apply_forward_decal(back, d, 1.0F, samples, true));
    EXPECT_NEAR(back.normal.x, -bump.x, 1e-5F);
    EXPECT_LT(back.normal.y, 0.0F);
    EXPECT_NEAR(glm::length(back.normal), 1.0F, 1e-5F);

    // Without a normal texture the channel does nothing.
    r::DecalLook flat = look;
    flat.normal_slot = r::decal_no_texture;
    r::ForwardDecalSurface s;
    EXPECT_FALSE(r::apply_forward_decal(s, floor_decal(flat), 1.0F, samples, false));
}

TEST(DecalClusters, UvGradientsAreTheSurfaceDerivativesInTheBox) {
    const r::DecalGpu d = floor_decal();
    // One pixel step = 1 cm along x, 2 cm along z: u spans the 2 m box width.
    const r::DecalUvGradients g = r::forward_decal_uv_gradients(
        d, glm::vec3(0.01F, 0.0F, 0.0F), glm::vec3(0.0F, 0.0F, 0.02F));
    EXPECT_NEAR(g.ddx.x, 0.005F, 1e-7F);
    EXPECT_NEAR(g.ddx.y, 0.0F, 1e-7F);
    EXPECT_NEAR(g.ddy.y, 0.01F, 1e-7F);
    // A grazing surface is limited to the footprint.
    const r::DecalUvGradients wide =
        r::forward_decal_uv_gradients(d, glm::vec3(100.0F, 0.0F, 0.0F), glm::vec3(0.0F), 1.0F);
    EXPECT_NEAR(glm::length(wide.ddx), 1.0F, 1e-6F);
}

} // namespace
