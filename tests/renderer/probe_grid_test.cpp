// R15.1: CPU reference of the tier-0 radiance cache's probe grid — placement
// and scrolling, toroidal storage, the scroll-in test, octahedral encoding
// and its tile borders, the ray set, and the voxel volume's extent.

#include <cmath>
#include <cstdint>
#include <set>
#include <tuple>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/renderer/gi_settings.hpp"
#include "engine/renderer/probe_grid.hpp"

namespace {

namespace r = engine::renderer;

r::GiSettings settings(int xz, int y, float spacing) {
    r::GiSettings s;
    s.probes_xz = xz;
    s.probes_y = y;
    s.probe_spacing_m = spacing;
    return s;
}

TEST(ProbeGrid, CentresTheVolumeOnTheCamera) {
    const r::GiSettings s = settings(16, 8, 2.0F);
    const glm::vec3 camera(10.3F, 1.7F, -33.9F);
    const r::ProbeGrid g = r::probe_grid_around(s, camera);
    EXPECT_EQ(g.counts, glm::ivec3(16, 8, 16));
    const glm::vec3 centre = g.min_corner() + g.extent() * 0.5F;
    for (int a = 0; a < 3; ++a) EXPECT_LE(std::abs(centre[a] - camera[a]), 0.5F * g.spacing);
    // Probes sit on the world lattice.
    EXPECT_EQ(r::probe_position(g, {0, 0, 0}), glm::vec3(g.base) * 2.0F);
    EXPECT_EQ(r::probe_position(g, {3, 1, 2}) - r::probe_position(g, {0, 0, 0}),
              glm::vec3(6.0F, 2.0F, 4.0F));
}

TEST(ProbeGrid, ScrollsOnlyPastTheHysteresisBand) {
    const r::GiSettings s = settings(8, 4, 1.0F);
    // 8 probes: the centre lies halfway between probes 3 and 4.
    const r::ProbeGrid g0 = r::probe_grid_around(s, {0.5F, 0.0F, 0.0F});
    // Back and forth across a cell boundary within the band: no scroll.
    const r::ProbeGrid g1 = r::probe_grid_around(s, {1.1F, 0.0F, 0.0F}, &g0);
    EXPECT_EQ(g1.base, g0.base);
    const r::ProbeGrid g2 = r::probe_grid_around(s, {0.9F, 0.0F, 0.0F}, &g1);
    EXPECT_EQ(g2.base, g0.base);
    // Past it: the volume follows by whole spacings, along that axis only.
    const r::ProbeGrid g3 = r::probe_grid_around(s, {2.4F, 0.0F, 0.0F}, &g2);
    EXPECT_EQ(g3.base - g0.base, glm::ivec3(2, 0, 0));
    // A shape change re-places the volume outright.
    const r::ProbeGrid g4 = r::probe_grid_around(settings(8, 4, 2.0F), {1.9F, 0.0F, 0.0F}, &g3);
    EXPECT_EQ(g4.spacing, 2.0F);
}

TEST(ProbeGrid, StorageIsToroidalAndStableUnderScrolling) {
    const r::GiSettings s = settings(4, 2, 1.0F);
    r::ProbeGrid g = r::probe_grid_around(s, {0.0F, 0.0F, 0.0F});
    // Every probe has its own slot.
    std::set<std::tuple<int, int, int>> slots;
    for (int z = 0; z < 4; ++z) {
        for (int y = 0; y < 2; ++y) {
            for (int x = 0; x < 4; ++x) {
                const glm::ivec3 st = r::probe_storage(g, {x, y, z});
                ASSERT_TRUE(glm::all(glm::greaterThanEqual(st, glm::ivec3(0))));
                ASSERT_TRUE(glm::all(glm::lessThan(st, g.counts)));
                slots.insert({st.x, st.y, st.z});
            }
        }
    }
    EXPECT_EQ(slots.size(), 32U);
    // After a scroll by one spacing (negative coordinates included), a probe
    // still inside the volume keeps its slot; the one entering takes the slot
    // of the one that left.
    const r::ProbeGrid before = g;
    g.base += glm::ivec3(-1, 0, 0);
    EXPECT_EQ(r::probe_storage(g, {1, 0, 0}), r::probe_storage(before, {0, 0, 0}));
    EXPECT_EQ(r::probe_storage(g, {0, 1, 3}), r::probe_storage(before, {3, 1, 3}));
    EXPECT_TRUE(r::probe_scrolled_in(g, before.base, {0, 1, 3}));
    EXPECT_FALSE(r::probe_scrolled_in(g, before.base, {1, 1, 3}));
    EXPECT_FALSE(r::probe_scrolled_in(g, before.base, {3, 0, 0}));
}

TEST(ProbeGrid, LinearIndexAndTilesCoverTheAtlas) {
    const glm::ivec3 counts(5, 3, 4);
    std::set<std::uint32_t> rows;
    std::set<std::pair<int, int>> tiles;
    for (int z = 0; z < counts.z; ++z) {
        for (int y = 0; y < counts.y; ++y) {
            for (int x = 0; x < counts.x; ++x) {
                rows.insert(r::probe_linear_index(counts, {x, y, z}));
                const glm::ivec2 t = r::probe_tile(counts, {x, y, z});
                tiles.insert({t.x, t.y});
            }
        }
    }
    EXPECT_EQ(rows.size(), 60U);
    EXPECT_EQ(*rows.rbegin(), 59U);
    EXPECT_EQ(tiles.size(), 60U);
    EXPECT_EQ(r::probe_atlas_extent(counts, r::k_irradiance_texels), glm::ivec2(15 * 8, 4 * 8));
}

TEST(ProbeGrid, OctahedralRoundTrip) {
    for (std::uint32_t i = 0; i < 500; ++i) {
        const glm::vec3 d = r::spherical_fibonacci(i, 500);
        const glm::vec2 uv = r::oct_encode(d);
        EXPECT_LE(std::abs(uv.x), 1.0F);
        EXPECT_LE(std::abs(uv.y), 1.0F);
        const glm::vec3 back = r::oct_decode(uv);
        EXPECT_GT(glm::dot(back, d), 0.99999F) << i;
    }
    EXPECT_GT(glm::dot(r::oct_decode(r::oct_encode({0.0F, 0.0F, -1.0F})),
                       glm::vec3(0.0F, 0.0F, -1.0F)),
              0.9999F);
}

// Each border texel copies the interior texel whose direction continues the
// octahedron across that edge: the copied direction is (nearly) the one the
// border texel's own position extrapolates to, and much closer to it than an
// unmirrored copy of its nearest interior neighbour would be in general.
TEST(ProbeGrid, BorderTexelsMirrorAcrossTheFold) {
    for (const int n : {r::k_irradiance_texels, r::k_visibility_texels}) {
        const float texel_angle = 3.2F / static_cast<float>(n); // ~ a texel's angular size, rad
        for (int y = 0; y < n + 2; ++y) {
            for (int x = 0; x < n + 2; ++x) {
                const glm::ivec2 t(x, y);
                const glm::ivec2 src = r::oct_border_source(t, n);
                ASSERT_TRUE(src.x >= 1 && src.x <= n && src.y >= 1 && src.y <= n);
                const bool interior = x >= 1 && x <= n && y >= 1 && y <= n;
                if (interior) {
                    EXPECT_EQ(src, t);
                    continue;
                }
                // The border texel's centre, clamped onto the tile's edge,
                // decodes to a direction on the fold; its mirror source must
                // lie within about a texel of it.
                const glm::vec2 uv = (glm::vec2(t - 1) + 0.5F) / static_cast<float>(n) * 2.0F - 1.0F;
                const glm::vec3 edge = r::oct_decode(glm::clamp(uv, -1.0F, 1.0F));
                const glm::vec3 copied = r::oct_texel_direction(src - 1, n);
                EXPECT_LT(std::acos(std::min(1.0F, glm::dot(edge, copied))), texel_angle)
                    << "n " << n << " texel " << x << "," << y;
            }
        }
        // Corners copy the diagonally opposite interior corner.
        EXPECT_EQ(r::oct_border_source({0, 0}, n), glm::ivec2(n, n));
        EXPECT_EQ(r::oct_border_source({n + 1, n + 1}, n), glm::ivec2(1, 1));
        EXPECT_EQ(r::oct_border_source({n + 1, 0}, n), glm::ivec2(1, n));
        EXPECT_EQ(r::oct_border_source({0, n + 1}, n), glm::ivec2(n, 1));
        // Edges copy the mirrored texel of the first interior row / column.
        EXPECT_EQ(r::oct_border_source({2, 0}, n), glm::ivec2(n - 1, 1));
        EXPECT_EQ(r::oct_border_source({n + 1, 3}, n), glm::ivec2(n, n - 2));
    }
}

TEST(ProbeGrid, FibonacciRaysCoverTheSphereEvenly) {
    constexpr std::uint32_t n = 128;
    glm::vec3 mean(0.0F);
    int upper = 0;
    float min_neighbour = 10.0F;
    for (std::uint32_t i = 0; i < n; ++i) {
        const glm::vec3 d = r::spherical_fibonacci(i, n);
        EXPECT_NEAR(glm::length(d), 1.0F, 1e-5F);
        mean += d;
        upper += d.z > 0.0F ? 1 : 0;
        for (std::uint32_t j = 0; j < i; ++j) {
            min_neighbour = std::min(min_neighbour, glm::distance(d, r::spherical_fibonacci(j, n)));
        }
    }
    EXPECT_LT(glm::length(mean / static_cast<float>(n)), 0.02F);
    EXPECT_EQ(upper, 64);
    // No two rays bunch up: the closest pair is at least half the spacing of
    // an ideal packing (sqrt(4 pi / n)).
    EXPECT_GT(min_neighbour, 0.5F * std::sqrt(4.0F * 3.14159265F / static_cast<float>(n)));
}

TEST(ProbeGrid, RandomRotationsAreProperAndVary) {
    const glm::mat3 a = r::random_rotation(1);
    const glm::mat3 b = r::random_rotation(2);
    EXPECT_NEAR(glm::determinant(a), 1.0F, 1e-4F);
    const glm::mat3 i = glm::transpose(a) * a;
    for (int c = 0; c < 3; ++c) {
        for (int k = 0; k < 3; ++k) EXPECT_NEAR(i[c][k], c == k ? 1.0F : 0.0F, 1e-4F);
    }
    EXPECT_LT(glm::dot(a[2], b[2]), 0.999F);
    EXPECT_EQ(r::random_rotation(7), r::random_rotation(7)); // deterministic
}

TEST(ProbeGrid, VoxelVolumeCoversTheProbesWithAMargin) {
    const r::ProbeGrid g = r::probe_grid_around(settings(16, 8, 1.5F), {3.0F, 2.0F, -7.0F});
    const r::VoxelVolume v = r::voxel_volume_for(g);
    EXPECT_FLOAT_EQ(v.voxel_size, 0.5F);
    EXPECT_EQ(v.dims, glm::ivec3(96, 48, 96));
    const glm::vec3 lo = v.min_corner();
    const glm::vec3 hi = lo + glm::vec3(v.dims) * v.voxel_size;
    const glm::vec3 plo = g.min_corner();
    const glm::vec3 phi = plo + g.extent();
    for (int a = 0; a < 3; ++a) {
        // At least a third of the probe extent beyond the outer probes.
        EXPECT_LE(lo[a], plo[a] - g.extent()[a] / 3.0F);
        EXPECT_GE(hi[a], phi[a] + g.extent()[a] / 3.0F);
    }
    // Large grids grow the voxels instead of the voxel count.
    const r::ProbeGrid big = r::probe_grid_around(settings(32, 16, 4.0F), {0.0F, 0.0F, 0.0F});
    const r::VoxelVolume vb = r::voxel_volume_for(big);
    EXPECT_TRUE(glm::all(glm::lessThanEqual(vb.dims, r::k_voxel_dims_max)));
    EXPECT_GE(static_cast<float>(vb.dims.x) * vb.voxel_size, 2.0F * 32.0F * 4.0F - vb.voxel_size);
}

TEST(ProbeGrid, CascadeLevelsDoubleTheSpacingAroundTheCamera) {
    r::GiSettings s = settings(16, 8, 1.5F);
    s.cascades = 3;
    const glm::vec3 camera(7.0F, 1.7F, -3.0F);
    const r::ProbeCascade c = r::probe_cascade_around(s, camera);
    ASSERT_EQ(c.count, 3);
    for (int l = 0; l < 3; ++l) {
        const r::ProbeGrid& g = c.levels[static_cast<std::size_t>(l)];
        EXPECT_FLOAT_EQ(g.spacing, 1.5F * static_cast<float>(1 << l));
        EXPECT_EQ(g.counts, c.finest().counts);
        const glm::vec3 centre = g.min_corner() + g.extent() * 0.5F;
        for (int a = 0; a < 3; ++a) EXPECT_LE(std::abs(centre[a] - camera[a]), 0.5F * g.spacing);
    }
    EXPECT_EQ(c.probe_count(), 3 * 16 * 8 * 16);
    // Levels follow one another in the linear index and the atlas rows.
    EXPECT_EQ(r::probe_linear_index(c.finest().counts, {0, 0, 0}, 2), 2U * 2048U);
    EXPECT_EQ(r::probe_tile(c.finest().counts, {1, 2, 3}, 1), glm::ivec2(1 + 16 * 2, 3 + 16));
    EXPECT_EQ(r::probe_atlas_extent(c.finest().counts, r::k_irradiance_texels, 3),
              glm::ivec2(16 * 8 * 8, 16 * 3 * 8));
    // One level at most when asked.
    s.cascades = 1;
    EXPECT_EQ(r::probe_cascade_around(s, camera).count, 1);
}

TEST(ProbeGrid, GpuConstantsCarryTheCascadeAndRestart) {
    r::GiSettings s = settings(8, 4, 2.0F);
    s.enabled = true;
    s.rays_per_probe = 96;
    s.cascades = 2;
    const r::ProbeCascade now = r::probe_cascade_around(s, {0.0F, 0.0F, 0.0F});
    r::ProbeCascade before = now;
    before.levels[0].base -= glm::ivec3(1, 0, 0);
    const r::GpuProbeVolume c = r::make_gpu_probe_volume(now, before, false, s, 5);
    EXPECT_EQ(c.counts, glm::ivec4(8, 4, 8, 256));
    EXPECT_EQ(c.info, glm::ivec4(2, 96, 5, 0));
    EXPECT_EQ(glm::ivec3(c.levels[0].base), now.levels[0].base);
    EXPECT_EQ(glm::ivec3(c.levels[0].prev_base), before.levels[0].base);
    EXPECT_EQ(c.levels[0].prev_base.w, 0);
    EXPECT_FLOAT_EQ(c.levels[0].spacing.y, 0.5F); // normal bias 0.25 spacing
    EXPECT_FLOAT_EQ(c.levels[1].spacing.x, 4.0F);
    EXPECT_FLOAT_EQ(c.levels[1].spacing.z, 1.2F); // view bias 0.3 spacing
    EXPECT_FLOAT_EQ(c.blend.y, 1.0F);
    EXPECT_EQ(r::make_gpu_probe_volume(now, before, true, s, 5).info.w, 1);
    // A level the previous cascade lacked restarts.
    r::ProbeCascade one = now;
    one.count = 1;
    EXPECT_EQ(r::make_gpu_probe_volume(now, one, false, s, 5).levels[1].prev_base.w, 1);
    // Out-of-range settings are clamped, never passed through.
    s.rays_per_probe = 100000;
    s.hysteresis = 2.0F;
    const r::GpuProbeVolume clamped = r::make_gpu_probe_volume(now, now, false, s, 0);
    EXPECT_EQ(clamped.info.y, r::GiSettings::k_rays.max);
    EXPECT_LE(clamped.blend.x, r::GiSettings::k_hysteresis.max);
}

TEST(ProbeGrid, AmortisedUpdatesVisitEveryProbeOncePerPeriod) {
    // A 16 x 8 x 16 level at a lattice offset with negative coordinates.
    const glm::ivec3 counts(16, 8, 16);
    const glm::ivec3 base(-7, -3, 5);
    for (int period = 1; period <= r::GiSettings::k_update_period.max; ++period) {
        std::vector<int> updates(static_cast<std::size_t>(counts.x * counts.y * counts.z), 0);
        const auto index = [&](const glm::ivec3& l) {
            return static_cast<std::size_t>((l.z * counts.y + l.y) * counts.x + l.x);
        };
        for (std::uint32_t frame = 10; frame < 10U + static_cast<std::uint32_t>(period); ++frame) {
            int this_frame = 0;
            for (int z = 0; z < counts.z; ++z) {
                for (int y = 0; y < counts.y; ++y) {
                    for (int x = 0; x < counts.x; ++x) {
                        if (r::probe_updates(base + glm::ivec3(x, y, z), period, frame)) {
                            ++updates[index({x, y, z})];
                            ++this_frame;
                        }
                    }
                }
            }
            // About the same share every frame (each x row splits evenly
            // up to one probe).
            const int rows = counts.y * counts.z;
            EXPECT_GE(this_frame, rows * (counts.x / period)) << "period " << period;
            EXPECT_LE(this_frame, rows * ((counts.x + period - 1) / period)) << "period " << period;
        }
        for (const int u : updates) EXPECT_EQ(u, 1) << "period " << period;
        // No two face neighbours share a frame, along any axis.
        if (period == 1) continue;
        for (int z = 0; z < counts.z; ++z) {
            for (int y = 0; y < counts.y; ++y) {
                for (int x = 0; x < counts.x; ++x) {
                    const glm::ivec3 p = base + glm::ivec3(x, y, z);
                    const int phase = r::probe_update_phase(p, period);
                    for (const glm::ivec3 d : {glm::ivec3(1, 0, 0), glm::ivec3(0, 1, 0),
                                               glm::ivec3(0, 0, 1)}) {
                        EXPECT_NE(phase, r::probe_update_phase(p + d, period))
                            << "period " << period << " at " << p.x << "," << p.y << "," << p.z;
                    }
                }
            }
        }
    }
    // A probe without history (scrolled in, or after a restart) waits for its
    // phase like any other: no frame spends more than its share of the rays
    // (#670). Its lattice phase here is 1.
    EXPECT_FALSE(r::probe_updates({1, 0, 0}, 4, 0));
    EXPECT_TRUE(r::probe_updates({1, 0, 0}, 4, 1));
}

// #670: the frame budget. Over one full cycle of `period` frames, no frame
// updates more than ceil(N / period) + 1 probes of an N-probe level, and every
// probe updates exactly once; the per-frame cost (probes traced) is then flat.
// Counted for the default shapes, several periods, and lattice offsets, since
// the phase depends on the absolute lattice coordinate.
TEST(ProbeGrid, FrameBudgetNeverExceedsItsShareAndIsEven) {
    const glm::ivec3 shapes[] = {{16, 8, 16}, {12, 6, 12}, {24, 8, 24}, {8, 4, 8}};
    const glm::ivec3 bases[] = {{0, 0, 0}, {-7, -3, 5}, {101, -40, -999}};
    for (const glm::ivec3& counts : shapes) {
        const int n = counts.x * counts.y * counts.z;
        for (const glm::ivec3& base : bases) {
            for (int period = 1; period <= r::GiSettings::k_update_period.max; ++period) {
                // ceil(N / period) plus one probe: the phase (x + 11 y + 13 z)
                // mod period of an absolute lattice coordinate cannot split
                // every window exactly (a 16 x 8 x 16 level at period 6 puts
                // 343 of 2048 on one frame, not 342), and an exact split by
                // linear index would give face neighbours the same frame at
                // period 4. One probe is 0.3% of a frame's work. The +1 is what
                // these shapes, bases and periods measure (checked here, not
                // proved for every shape).
                const int budget = (n + period - 1) / period + 1;
                std::vector<int> per_frame;
                std::vector<int> times(static_cast<std::size_t>(n), 0);
                for (std::uint32_t frame = 3; frame < 3U + static_cast<std::uint32_t>(period);
                     ++frame) {
                    int count = 0;
                    int i = 0;
                    for (int z = 0; z < counts.z; ++z) {
                        for (int y = 0; y < counts.y; ++y) {
                            for (int x = 0; x < counts.x; ++x, ++i) {
                                if (r::probe_updates(base + glm::ivec3(x, y, z), period, frame)) {
                                    ++count;
                                    ++times[static_cast<std::size_t>(i)];
                                }
                            }
                        }
                    }
                    EXPECT_LE(count, budget)
                        << "period " << period << " counts " << counts.x << "x" << counts.y << "x"
                        << counts.z;
                    per_frame.push_back(count);
                }
                for (const int t : times) ASSERT_EQ(t, 1) << "period " << period;
                // Spread: the coefficient of variation of the per-frame cost
                // (probes updated) over the cycle.
                double mean = 0.0;
                for (const int c : per_frame) mean += c;
                mean /= static_cast<double>(per_frame.size());
                double var = 0.0;
                for (const int c : per_frame) var += (c - mean) * (c - mean);
                var /= static_cast<double>(per_frame.size());
                EXPECT_LT(std::sqrt(var) / mean, 0.05) << "period " << period;
            }
        }
    }
}

TEST(ProbeGrid, GpuConstantsCarryTheUpdatePeriod) {
    r::GiSettings s = settings(8, 4, 2.0F);
    s.enabled = true;
    s.hysteresis = 0.9F;
    s.update_period = 4;
    const r::ProbeCascade now = r::probe_cascade_around(s, {0.0F, 0.0F, 0.0F});
    const r::GpuProbeVolume c = r::make_gpu_probe_volume(now, now, false, s, 7);
    EXPECT_EQ(c.atlas.z, 4);
    EXPECT_EQ(c.atlas.w, 3); // frame 7 is phase 3 of 4
    // Four frames of history decay per update: the same per frame as before.
    EXPECT_NEAR(c.blend.x, 0.9F * 0.9F * 0.9F * 0.9F, 1e-6F);
    s.update_period = 1;
    EXPECT_FLOAT_EQ(r::make_gpu_probe_volume(now, now, false, s, 7).blend.x, 0.9F);
    // The tracer's hit-distance error rides along (never negative).
    EXPECT_FLOAT_EQ(r::make_gpu_probe_volume(now, now, false, s, 7, 1.0F / 6.0F).blend.z,
                    1.0F / 6.0F);
    EXPECT_FLOAT_EQ(r::make_gpu_probe_volume(now, now, false, s, 7, -1.0F).blend.z, 0.0F);
    s.update_period = 100;
    EXPECT_EQ(r::make_gpu_probe_volume(now, now, false, s, 7).atlas.z,
              r::GiSettings::k_update_period.max);
}

} // namespace
