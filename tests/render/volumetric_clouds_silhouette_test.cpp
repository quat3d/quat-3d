// The quarter-resolution clouds at a silhouette (#157): a wall 300 m away
// covers the left of the view, a cloud deck kilometres behind it the rest.
// The composite's depth-aware upsample (lib/cloud_upsample.slang) must give
// the pixels along the silhouette what a full-resolution reference gives:
//  - sky pixels next to the wall: the clouds of the same view without the
//    wall (the deck does not depend on a wall in front of other pixels);
//  - wall pixels next to the sky: no cloud at all (the deck lies behind the
//    wall), i.e. the same view with the wall and no clouds.
// A bilinear upsample averages the sky pixels with the wall's texels (whose
// march stopped at the wall: no cloud, transmittance 1) and thins the deck
// in a band along the edge; that band is what this test measures.

#include <cmath>
#include <cstdint>
#include <cstdio>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "support/expect_ok.hpp"
#include "support/fog_scene.hpp"
#include "support/gpu_context.hpp"
#include "support/volumetrics_harness.hpp"

namespace {

using quat::test::HostImage;
using quat::test::VolumetricsHarness;
using quat::test::VolumetricsScene;

// The silhouette's columns: on a 2x2 block boundary (160: the sky pixels'
// bilinear taps reach the wall's texels, the thinned band) and inside a
// block (161: the block straddles the edge and marches to the sky, so the
// wall pixels' taps reach sky texels).
constexpr std::uint32_t k_edges[] = {160, 161};
// Pixels on each side of the edge that a bilinear upsample reaches (a
// quarter-resolution texel is 2 pixels wide; its bilinear footprint 4).
constexpr std::uint32_t k_band = 4;

[[nodiscard]] VolumetricsScene deck_behind_wall(std::uint32_t edge, bool wall, bool clouds) {
    VolumetricsScene s;
    s.clouds.coverage = clouds ? 0.9F : 0.0F;
    s.clouds.type = 0.5F;
    s.clouds.cirrus_coverage = 0.0F;
    s.camera = {0.0F, 2.0F, 0.0F};
    s.target = s.camera + glm::vec3(0.0F, 3.0F, -10.0F); // the deck's base ahead
    s.background = glm::vec4(0.3F, 0.5F, 1.0F, 1.0F);
    if (wall) {
        s.occluder_x = edge;
        s.occluder_depth = quat::test::depth_at(300.0F);
    }
    return s;
}

[[nodiscard]] HostImage render(quat::test::GpuContext& g, const VolumetricsScene& s) {
    auto h = VolumetricsHarness::create(g);
    EXPECT_TRUE(h.has_value());
    if (!h) return {};
    HostImage last;
    for (std::uint64_t f = 0; f < 8; ++f) {
        auto out = (*h)->render(s, f, 0.0F);
        EXPECT_TRUE(out.has_value());
        if (!out) return {};
        last = out->composite;
    }
    return last;
}

// Mean absolute difference over the band columns [x0, x1), relative to the
// reference's mean there.
[[nodiscard]] double band_error(const HostImage& got, const HostImage& want, std::uint32_t x0,
                                std::uint32_t x1) {
    double diff = 0.0;
    double ref = 0.0;
    for (std::uint32_t y = 0; y < got.extent.height; ++y) {
        for (std::uint32_t x = x0; x < x1; ++x) {
            const glm::vec3 a(got.rgba16f(x, y));
            const glm::vec3 b(want.rgba16f(x, y));
            diff += std::abs(a.r - b.r) + std::abs(a.g - b.g) + std::abs(a.b - b.b);
            ref += b.r + b.g + b.b;
        }
    }
    return diff / std::max(ref, 1e-9);
}

} // namespace

TEST(GpuVolumetricCloudsSilhouette, NoFringeAlongTheEdge) {
    QUAT_REQUIRE_GPU(g);
    for (const std::uint32_t edge : k_edges) {
        const HostImage test = render(*g, deck_behind_wall(edge, true, true));
        const HostImage open_sky = render(*g, deck_behind_wall(edge, false, true));
        const HostImage clear = render(*g, deck_behind_wall(edge, true, false));
        ASSERT_EQ(test.extent.width, 320U);
        // The deck is there to be thinned: along the edge the sky side
        // differs from the cloudless view by far more than the bounds below.
        ASSERT_GT(band_error(open_sky, clear, edge, edge + k_band), 0.2) << "no deck";
        const double sky_err = band_error(test, open_sky, edge, edge + k_band);
        const double wall_err = band_error(test, clear, edge - k_band, edge);
        std::printf("[silhouette] edge %u: sky band %.4f, wall band %.4f\n", edge, sky_err,
                    wall_err);
        EXPECT_LT(sky_err, 0.01) << "edge " << edge << ": the deck is thinned along it";
        EXPECT_LT(wall_err, 0.005) << "edge " << edge << ": cloud drawn over the wall";
    }
}

// The temporal pass rejects history of another depth class: when the wall
// moves left and uncovers sky, the uncovered texels' history (marched to the
// wall: no cloud) must not be blended into the clouds now behind them. One
// frame after the move the uncovered band is the current march alone, as a
// view with no history renders that frame.
TEST(GpuVolumetricCloudsSilhouette, UncoveredSkyDropsTheWallsHistory) {
    QUAT_REQUIRE_GPU(g);
    constexpr std::uint32_t k_before = 200;
    constexpr std::uint32_t k_after = 160;
    constexpr std::uint64_t k_frame = 8;
    auto moving = VolumetricsHarness::create(*g);
    ASSERT_OK(moving);
    for (std::uint64_t f = 0; f < k_frame; ++f) {
        ASSERT_OK((*moving)->render(deck_behind_wall(k_before, true, true), f, 0.0F));
    }
    auto moved = (*moving)->render(deck_behind_wall(k_after, true, true), k_frame, 0.0F);
    ASSERT_OK(moved);
    auto fresh = VolumetricsHarness::create(*g);
    ASSERT_OK(fresh);
    auto first = (*fresh)->render(deck_behind_wall(k_after, false, true), k_frame, 0.0F);
    ASSERT_OK(first);
    // The uncovered columns, away from the new edge's own upsample band.
    const double err = band_error(moved->composite, first->composite, k_after + k_band, k_before);
    const double cloud = band_error(first->composite, render(*g, deck_behind_wall(k_after, true, false)),
                                    k_after + k_band, k_before);
    std::printf("[silhouette] uncovered band %.4f (cloud vs none %.4f)\n", err, cloud);
    ASSERT_GT(cloud, 0.2) << "no deck behind the wall";
    EXPECT_LT(err, 0.01) << "the wall's history leaks into the uncovered sky";
}

// A history lookup half a cloud texel from the silhouette (#157 review): the
// view yaws by one full-resolution pixel, so the sky texel at the edge
// reprojects exactly between last frame's sky texel and the wall's (no
// cloud). Only the sky texel's history may count. Filtering the history
// bilinearly blends half of the wall's in (the nearest texel's class alone
// does not tell). The band must match the same camera path without the wall.
TEST(GpuVolumetricCloudsSilhouette, HistoryHalfATexelFromTheEdgeKeepsItsClass) {
    QUAT_REQUIRE_GPU(g);
    constexpr std::uint32_t k_edge = 160; // on a block boundary
    constexpr std::uint64_t k_frames = 8;
    // One full-resolution pixel at the image centre: the yaw that shifts the
    // view's content right by half a cloud texel.
    const VolumetricsScene base = deck_behind_wall(k_edge, true, true);
    const float tan_half_h = std::tan(glm::radians(base.fov_deg) * 0.5F) *
                             static_cast<float>(base.extent.width) /
                             static_cast<float>(base.extent.height);
    const float yaw = std::atan(2.0F * tan_half_h / static_cast<float>(base.extent.width));
    auto yawed = [&](VolumetricsScene s) {
        const glm::vec3 d = s.target - s.camera;
        const float c = std::cos(yaw);
        const float sn = std::sin(yaw);
        s.target = s.camera + glm::vec3(c * d.x + sn * d.z, d.y, -sn * d.x + c * d.z);
        return s;
    };
    auto run = [&](bool wall) -> HostImage {
        auto h = VolumetricsHarness::create(*g);
        EXPECT_TRUE(h.has_value());
        if (!h) return {};
        const VolumetricsScene s = deck_behind_wall(k_edge, wall, true);
        for (std::uint64_t f = 0; f < k_frames; ++f) {
            EXPECT_TRUE((*h)->render(s, f, 0.0F).has_value());
        }
        auto out = (*h)->render(yawed(s), k_frames, 0.0F);
        EXPECT_TRUE(out.has_value());
        return out ? out->composite : HostImage{};
    };
    const HostImage with_wall = run(true);
    const HostImage without = run(false);
    ASSERT_EQ(with_wall.extent.width, 320U);
    const double err = band_error(with_wall, without, k_edge, k_edge + k_band);
    std::printf("[silhouette] half-texel history band %.4f\n", err);
    // The class-matched history comes from the sky side of the lookup only,
    // where the reference interpolates across it: the remainder is the
    // deck's own gradient over half a texel (measured ~0.01). Blending the
    // wall's history in (the nearest-texel class gate) gives ~0.1.
    EXPECT_LT(err, 0.03) << "the wall's history blends into the sky beside it";
}

