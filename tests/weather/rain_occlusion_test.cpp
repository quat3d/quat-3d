// Rain-occlusion map geometry and splash placement (R13.2).

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/weather/rain_occlusion.hpp"

namespace {

namespace w = engine::weather;

TEST(RainOcclusion, FallDirectionTiltsWithTheWindAndIsQuantised) {
    EXPECT_EQ(w::precipitation_fall_direction({0.0F, 0.0F}, 6.0F), glm::vec3(0.0F, -1.0F, 0.0F));
    const glm::vec3 d = w::precipitation_fall_direction({3.0F, 0.0F}, 6.0F);
    EXPECT_NEAR(glm::length(d), 1.0F, 1e-5F);
    EXPECT_GT(d.x, 0.3F); // leans downwind (~26.6 deg -> 27.5)
    EXPECT_NEAR(glm::degrees(std::acos(-d.y)), 27.5F, 1e-3F);
    // Snow in a gale: limited to the maximum tilt.
    const glm::vec3 s = w::precipitation_fall_direction({15.0F, 0.0F}, 1.0F);
    EXPECT_NEAR(glm::degrees(std::acos(-s.y)), w::k_fall_max_tilt_deg, 1e-3F);
    // A wavering wind gives the same direction.
    EXPECT_EQ(w::precipitation_fall_direction({3.0F, 0.05F}, 6.0F), d);
}

TEST(RainOcclusion, MapRoundTripsAndMatchesItsViewProjection) {
    const glm::vec3 fall = w::precipitation_fall_direction({4.0F, -2.0F}, 5.0F);
    const w::RainOcclusionFrame f = w::rain_occlusion_frame({123.4F, 17.0F, -987.6F}, fall);
    EXPECT_NEAR(glm::dot(f.axis_u, f.axis_v), 0.0F, 1e-5F);
    EXPECT_NEAR(glm::dot(f.axis_u, f.fall), 0.0F, 1e-5F);
    EXPECT_NEAR(f.axis_v.y, 0.0F, 1e-6F);
    const glm::mat4 vp = f.view_proj();
    for (float t = -40.0F; t < 40.0F; t += 7.1F) {
        const glm::vec3 p(120.0F + t, 10.0F + 0.2F * t, -990.0F - t);
        const glm::vec3 m = f.to_map(p);
        EXPECT_NEAR(glm::length(f.from_map(m) - p), 0.0F, 2e-3F);
        const glm::vec4 clip = vp * glm::vec4(p, 1.0F);
        EXPECT_NEAR(clip.x * 0.5F + 0.5F, m.x, 1e-4F);
        EXPECT_NEAR(clip.y * 0.5F + 0.5F, m.y, 1e-4F);
        EXPECT_NEAR(clip.z, m.z, 1e-4F);
        EXPECT_NEAR(clip.w, 1.0F, 1e-6F);
    }
    // The camera is inside the map, below its top plane.
    const glm::vec3 cam = f.to_map({123.4F, 17.0F, -987.6F});
    EXPECT_NEAR(cam.x, 0.5F, 0.01F);
    EXPECT_NEAR(cam.y, 0.5F, 0.01F);
    EXPECT_GT(cam.z, 0.3F);
    EXPECT_LT(cam.z, 0.45F);
}

TEST(RainOcclusion, MapIsSnappedToTexels) {
    const glm::vec3 fall(0.0F, -1.0F, 0.0F);
    const w::RainOcclusionFrame a = w::rain_occlusion_frame({10.0F, 2.0F, 3.0F}, fall);
    const w::RainOcclusionFrame b = w::rain_occlusion_frame({10.05F, 2.0F, 3.04F}, fall);
    // A sub-texel move keeps the map exactly where it was.
    EXPECT_EQ(a.origin, b.origin);
    const w::RainOcclusionFrame c = w::rain_occlusion_frame({12.0F, 2.0F, 3.0F}, fall);
    const float moved = glm::dot(c.origin - a.origin, a.axis_u) / a.texel_m();
    EXPECT_NEAR(moved, std::round(moved), 1e-3F);
}

TEST(RainOcclusion, UnderCoverMeansDeeperThanTheFirstSurface) {
    const w::RainOcclusionFrame f = w::rain_occlusion_frame({0.0F, 1.7F, 0.0F}, {0.0F, -1.0F, 0.0F});
    // A roof at y = 3 m over the camera: its map depth.
    const float roof = f.to_map({0.0F, 3.0F, 0.0F}).z;
    EXPECT_TRUE(w::rain_occluded(f, {0.2F, 1.0F, -0.3F}, roof));   // under it
    EXPECT_FALSE(w::rain_occluded(f, {0.2F, 3.4F, -0.3F}, roof));  // above it
    EXPECT_FALSE(w::rain_occluded(f, {0.2F, 3.0F, -0.3F}, roof));  // on it (bias)
    EXPECT_FALSE(w::rain_occluded(f, {500.0F, 1.0F, 0.0F}, roof)); // outside the map
}

TEST(Splashes, SlotsCoverTheWindowExactlyOnce) {
    const glm::ivec2 base = w::splash_base_cell({13.3F, -7.9F});
    std::set<std::pair<int, int>> cells;
    for (std::uint32_t s = 0; s < w::k_splash_slots; ++s) {
        const glm::ivec2 c = w::splash_cell(s, base);
        EXPECT_GE(c.x, base.x);
        EXPECT_LT(c.x, base.x + static_cast<int>(w::k_splash_grid));
        EXPECT_GE(c.y, base.y);
        EXPECT_LT(c.y, base.y + static_cast<int>(w::k_splash_grid));
        cells.insert({c.x, c.y});
    }
    EXPECT_EQ(cells.size(), w::k_splash_slots);
}

TEST(Splashes, CellsKeepTheirSlotAndSplashAsTheCameraMoves) {
    // The camera walks 3 m: every cell that stays in the window keeps its
    // slot, and its splash (a hash of the world cell) is unchanged.
    const glm::ivec2 a = w::splash_base_cell({0.0F, 0.0F});
    const glm::ivec2 b = w::splash_base_cell({3.0F, 1.2F});
    w::SplashParams p;
    p.rate = 0.6F;
    p.cycles = 1234.37F;
    int shared = 0;
    for (std::uint32_t s = 0; s < w::k_splash_slots; ++s) {
        const glm::ivec2 ca = w::splash_cell(s, a);
        const glm::ivec2 cb = w::splash_cell(s, b);
        const bool in_b = ca.x >= b.x && ca.x < b.x + static_cast<int>(w::k_splash_grid) &&
                          ca.y >= b.y && ca.y < b.y + static_cast<int>(w::k_splash_grid);
        if (in_b) {
            EXPECT_EQ(ca, cb) << s;
            ++shared;
        }
    }
    EXPECT_GT(shared, static_cast<int>(w::k_splash_slots) * 3 / 4);
    const w::Splash s1 = w::splash_of({5, -3}, p);
    const w::Splash s2 = w::splash_of({5, -3}, p);
    EXPECT_EQ(s1.point_xz, s2.point_xz);
    EXPECT_EQ(s1.age, s2.age);
}

TEST(Splashes, PlacedInsideTheirCellAtTheRequestedRate) {
    w::SplashParams p;
    p.rate = 0.35F;
    p.cycles = 77.5F;
    int active = 0;
    int n = 0;
    for (int x = -30; x < 30; ++x) {
        for (int z = -30; z < 30; ++z) {
            const w::Splash s = w::splash_of({x, z}, p);
            const glm::vec2 lo = glm::vec2(static_cast<float>(x), static_cast<float>(z)) * w::k_splash_cell_m;
            EXPECT_GE(s.point_xz.x, lo.x);
            EXPECT_LE(s.point_xz.x, lo.x + w::k_splash_cell_m);
            EXPECT_GE(s.point_xz.y, lo.y);
            EXPECT_LE(s.point_xz.y, lo.y + w::k_splash_cell_m);
            EXPECT_GE(s.age, 0.0F);
            EXPECT_LT(s.age, 1.0F);
            active += s.active;
            ++n;
        }
    }
    EXPECT_NEAR(static_cast<double>(active) / n, 0.35, 0.03);
}

TEST(Splashes, LandOnTheMapsFirstSurface) {
    // Rain slanting downwind onto a flat roof at y = 4: the map's ray
    // through the lattice point hits the roof where the frame says, so the
    // splash sits on the roof's top (from_map of the depth there).
    const glm::vec3 fall = w::precipitation_fall_direction({3.0F, 1.0F}, 6.0F);
    const w::RainOcclusionFrame f = w::rain_occlusion_frame({2.0F, 1.7F, -1.0F}, fall);
    const glm::vec2 point(1.3F, -0.6F);
    const glm::vec2 uv = w::splash_map_uv(f, point);
    // Depth of the plane y = 4 along that ray: origin + ... + fall * d.
    const glm::vec3 top = f.from_map({uv.x, uv.y, 0.0F});
    const float t = (4.0F - top.y) / fall.y; // metres along the fall
    const glm::vec3 hit = f.from_map({uv.x, uv.y, t / f.depth_m});
    EXPECT_NEAR(hit.y, 4.0F, 1e-3F);
    // The ray passes through the lattice point at height 0.
    const glm::vec3 ground = f.from_map({uv.x, uv.y, (0.0F - top.y) / fall.y / f.depth_m});
    EXPECT_NEAR(ground.x, point.x, 1e-3F);
    EXPECT_NEAR(ground.z, point.y, 1e-3F);
    // Hit upwind of the ground point (rain arrives slanted from upwind).
    EXPECT_LT(hit.x, ground.x);
}

// ---- The splash window's fade (review of #169) ------------------------------

TEST(SplashWindow, CellsOnTheWindowEdgeAreInvisible) {
    const glm::ivec2 base(-40, 17);
    const int g = static_cast<int>(w::k_splash_grid);
    for (int i = 0; i < g; ++i) {
        // Every cell of the outer ring.
        EXPECT_EQ(w::splash_window_fade(base + glm::ivec2(i, 0), base), 0.0F);
        EXPECT_EQ(w::splash_window_fade(base + glm::ivec2(i, g - 1), base), 0.0F);
        EXPECT_EQ(w::splash_window_fade(base + glm::ivec2(0, i), base), 0.0F);
        EXPECT_EQ(w::splash_window_fade(base + glm::ivec2(g - 1, i), base), 0.0F);
    }
    EXPECT_EQ(w::splash_window_fade(base + glm::ivec2(g / 2, g / 2), base), 1.0F);
}

[[nodiscard]] bool in_window(glm::ivec2 cell, glm::ivec2 base) {
    const int g = static_cast<int>(w::k_splash_grid);
    return cell.x >= base.x && cell.x < base.x + g && cell.y >= base.y && cell.y < base.y + g;
}

// As the window follows the camera by a cell, no cell's opacity jumps: the
// row that enters and the row that leaves are both invisible.
TEST(SplashWindow, MovingByACellPopsNothing) {
    const glm::ivec2 a = w::splash_base_cell({0.2F, 0.3F});
    const glm::ivec2 b = a + glm::ivec2(1, 0);
    const int g = static_cast<int>(w::k_splash_grid);
    float worst = 0.0F;
    for (int z = a.y - 2; z < a.y + g + 2; ++z) {
        for (int x = a.x - 2; x < a.x + g + 3; ++x) {
            const glm::ivec2 c(x, z);
            const float fa = in_window(c, a) ? w::splash_window_fade(c, a) : 0.0F;
            const float fb = in_window(c, b) ? w::splash_window_fade(c, b) : 0.0F;
            worst = std::max(worst, std::abs(fa - fb));
        }
    }
    EXPECT_LT(worst, 0.2F) << "largest opacity change of one cell when the window steps";
}

// The window is centred on its focus (the near layer's centre, ahead of the
// camera), not left behind it.
TEST(SplashWindow, IsCentredOnItsFocus) {
    const glm::vec2 focus(12.3F, -45.6F);
    const glm::ivec2 base = w::splash_base_cell(focus);
    const glm::vec2 centre = (glm::vec2(base) + static_cast<float>(w::k_splash_grid) * 0.5F) * w::k_splash_cell_m;
    EXPECT_LT(glm::length(centre - focus), w::k_splash_cell_m * 1.5F);
}

// The splash field thins out radially (#668): cells as far from the window's
// centre fade alike in any direction (no square on the ground), and the
// fade falls monotonically from the centre to the edge.
TEST(SplashWindow, ThinsOutRadially) {
    const glm::ivec2 base(-40, 17);
    const float half = static_cast<float>(w::k_splash_grid) * 0.5F;
    const auto fade_at = [&](glm::vec2 offset) {
        const glm::ivec2 cell = base + glm::ivec2(glm::floor(offset + half));
        return w::splash_window_fade(cell, base);
    };
    float previous = 1.0F;
    for (float d = 0.0F; d < half; d += 1.0F) {
        const float axis = fade_at({d, 0.0F});
        const float diag = fade_at({d * 0.70710678F, d * 0.70710678F});
        EXPECT_NEAR(axis, diag, 0.08F) << d << " cells out"; // cell quantisation
        EXPECT_LE(axis, previous + 1e-6F) << d << " cells out";
        previous = axis;
    }
    // Thinning starts well inside the window and has ended at its edge.
    EXPECT_EQ(fade_at({0.0F, 0.0F}), 1.0F);
    EXPECT_EQ(fade_at({half * w::k_splash_fade_end + 1.0F, 0.0F}), 0.0F);
    EXPECT_LT(fade_at({half * 0.6F, 0.0F}), 1.0F);
}

} // namespace
