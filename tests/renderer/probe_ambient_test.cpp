// R15.2: the radiance cache's per-probe ambient (L0) term, CPU reference of
// gi_probe_blend.slang's blend_ambient and lib/gi_lookup.slang's media
// lookup (probe_ambient.hpp). The GPU is checked against it in
// tests/render/gi_forward_test.cpp.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/renderer/gi_settings.hpp"
#include "engine/renderer/probe_ambient.hpp"
#include "engine/renderer/probe_grid.hpp"

namespace {

namespace r = engine::renderer;

constexpr float k_untraced = -1.0e30F;

TEST(ProbeAmbient, MeansTheOpenRaysAndCountsTheirShare) {
    const std::vector<glm::vec4> rays{
        {1.0F, 2.0F, 3.0F, 4.0F},       // open (a hit)
        {3.0F, 2.0F, 1.0F, 1.0e27F},    // open (a miss)
        {9.0F, 9.0F, 9.0F, -0.5F},      // a back face: no light, not open
        {7.0F, 7.0F, 7.0F, k_untraced}, // skipped (inactive probe)
    };
    const auto a = r::probe_ambient_from_rays(rays);
    ASSERT_TRUE(a.has_value());
    EXPECT_FLOAT_EQ(a->r, 2.0F);
    EXPECT_FLOAT_EQ(a->g, 2.0F);
    EXPECT_FLOAT_EQ(a->b, 2.0F);
    EXPECT_FLOAT_EQ(a->a, 2.0F / 3.0F);
}

TEST(ProbeAmbient, NoTracedRayKeepsNothing) {
    const std::vector<glm::vec4> rays{{1.0F, 1.0F, 1.0F, k_untraced}};
    EXPECT_FALSE(r::probe_ambient_from_rays(rays).has_value());
    // Every ray inside geometry: dark, and nothing open.
    const std::vector<glm::vec4> buried{{5.0F, 5.0F, 5.0F, -0.1F}, {5.0F, 5.0F, 5.0F, -0.2F}};
    const auto b = r::probe_ambient_from_rays(buried);
    ASSERT_TRUE(b.has_value());
    EXPECT_EQ(*b, glm::vec4(0.0F));
}

TEST(ProbeAmbient, BlendKeepsHistoryAndDropsItOnLargeChanges) {
    const glm::vec4 previous{1.0F, 1.0F, 1.0F, 1.0F};
    // A small change keeps the full hysteresis.
    const glm::vec4 small = r::blend_probe_ambient(previous, {1.2F, 1.2F, 1.2F, 1.0F}, 0.9F, false);
    EXPECT_NEAR(small.r, 0.1F * 1.2F + 0.9F * 1.0F, 1e-6F);
    // Beyond a quarter of the previous value, 0.15 less of it.
    const glm::vec4 large = r::blend_probe_ambient(previous, {2.0F, 1.0F, 1.0F, 1.0F}, 0.9F, false);
    EXPECT_NEAR(large.r, 0.25F * 2.0F + 0.75F * 1.0F, 1e-6F);
    EXPECT_NEAR(large.g, 1.0F, 1e-6F);
    // A restart takes the new value outright.
    EXPECT_EQ(r::blend_probe_ambient(previous, {3.0F, 0.0F, 0.0F, 0.5F}, 0.9F, true),
              glm::vec4(3.0F, 0.0F, 0.0F, 0.5F));
}

// A cascade's GPU constants around `camera` (the settings' grid).
r::GpuProbeVolume constants(const r::GiSettings& s, const r::ProbeCascade& cascade) {
    return r::make_gpu_probe_volume(cascade, cascade, false, s, 0);
}

r::GiSettings settings() {
    r::GiSettings s;
    s.enabled = true;
    s.probes_xz = 8;
    s.probes_y = 4;
    s.probe_spacing_m = 2.0F;
    s.cascades = 1;
    return s;
}

// An ambient image holding `field(lattice position)` for every probe of
// `cascade`, at its toroidal storage tile, with open share `open(lattice)`.
template <typename Field, typename Open>
std::vector<glm::vec4> fill(const r::ProbeCascade& cascade, int& width, Field field, Open open) {
    const r::ProbeGrid& g = cascade.finest();
    width = g.counts.x * g.counts.y;
    std::vector<glm::vec4> texels(static_cast<std::size_t>(width * g.counts.z * cascade.count));
    for (int l = 0; l < cascade.count; ++l) {
        const r::ProbeGrid& lv = cascade.levels[static_cast<std::size_t>(l)];
        for (int z = 0; z < g.counts.z; ++z) {
            for (int y = 0; y < g.counts.y; ++y) {
                for (int x = 0; x < g.counts.x; ++x) {
                    const glm::ivec3 local{x, y, z};
                    const glm::ivec2 t = r::probe_tile(g.counts, r::probe_storage(lv, local), l);
                    const glm::vec3 p = r::probe_position(lv, local);
                    texels[static_cast<std::size_t>(t.y * width + t.x)] = {field(p), open(p)};
                }
            }
        }
    }
    return texels;
}

// The media lookup's other inputs: every probe at its lattice point (no
// relocation offset), active, with distance moments `moments(lattice)` in
// every direction of its tile (default: hits 64 m away, so every probe is
// visible from every point the tests read).
struct MediaInputs {
    std::vector<glm::vec4> data;
    std::vector<glm::vec2> moments;
    int                    data_width = 0;
    glm::ivec2             atlas{0};
    std::vector<glm::vec4> ambient;
    int                    ambient_width = 0;

    [[nodiscard]] r::ProbeMediaImages images() const {
        return {{ambient, ambient_width}, {data, data_width}, {moments, atlas.x, atlas.y}};
    }
};

template <typename Moments>
MediaInputs media(const r::ProbeCascade& cascade, const r::GpuProbeVolume& c,
                  std::vector<glm::vec4> ambient, int width, Moments moments) {
    MediaInputs m;
    m.ambient = std::move(ambient);
    m.ambient_width = width;
    m.data_width = width;
    m.data.assign(m.ambient.size(), glm::vec4(0.0F));
    const glm::ivec3 counts = cascade.finest().counts;
    const int n = c.atlas.y;
    m.atlas = r::probe_atlas_extent(counts, n, cascade.count);
    m.moments.assign(static_cast<std::size_t>(m.atlas.x * m.atlas.y), glm::vec2(0.0F));
    for (int l = 0; l < cascade.count; ++l) {
        const r::ProbeGrid& lv = cascade.levels[static_cast<std::size_t>(l)];
        for (int z = 0; z < counts.z; ++z) {
            for (int y = 0; y < counts.y; ++y) {
                for (int x = 0; x < counts.x; ++x) {
                    const glm::ivec3 local{x, y, z};
                    const glm::ivec2 t = r::probe_tile(counts, r::probe_storage(lv, local), l);
                    const glm::vec2 v = moments(r::probe_position(lv, local));
                    for (int j = 0; j < n + 2; ++j) {
                        for (int i = 0; i < n + 2; ++i) {
                            const glm::ivec2 at = t * (n + 2) + glm::ivec2(i, j);
                            m.moments[static_cast<std::size_t>(at.y * m.atlas.x + at.x)] = v;
                        }
                    }
                }
            }
        }
    }
    return m;
}

glm::vec2 far_hits(const glm::vec3&) { return {64.0F, 64.0F * 64.0F}; }

TEST(ProbeAmbient, LookupIsTrilinearBetweenTheProbes) {
    const r::GiSettings s = settings();
    const r::ProbeCascade cascade = r::probe_cascade_around(s, {0.3F, 1.1F, -0.7F});
    const r::GpuProbeVolume c = constants(s, cascade);
    int width = 0;
    // A linear field is reproduced exactly by trilinear interpolation.
    const auto field = [](const glm::vec3& p) {
        return glm::vec3(1.0F + 0.1F * p.x, 2.0F + 0.05F * p.y, 3.0F - 0.02F * p.z);
    };
    const auto texels = fill(cascade, width, field, [](const glm::vec3&) { return 1.0F; });
    const MediaInputs in = media(cascade, c, texels, width, far_hits);
    const r::ProbeMediaImages image = in.images();
    const glm::vec3 lo = cascade.finest().min_corner();
    // The volume is 14 x 6 x 14 m with a 2 m fade band at its faces.
    for (const glm::vec3 offset : {glm::vec3(3.3F, 2.1F, 4.7F), glm::vec3(7.9F, 3.0F, 6.2F),
                                   glm::vec3(5.0F, 3.9F, 9.1F)}) {
        const glm::vec3 p = lo + offset;
        const glm::vec4 v = r::probe_ambient(c, image, p);
        EXPECT_FLOAT_EQ(v.a, 1.0F) << "inside the volume, away from its fade band";
        const glm::vec3 want = field(p);
        EXPECT_NEAR(v.r, want.r, 1e-5F);
        EXPECT_NEAR(v.g, want.g, 1e-5F);
        EXPECT_NEAR(v.b, want.b, 1e-5F);
    }
}

TEST(ProbeAmbient, BuriedProbesDoNotDarkenTheLookup) {
    const r::GiSettings s = settings();
    const r::ProbeCascade cascade = r::probe_cascade_around(s, {0.0F, 2.0F, 0.0F});
    const r::GpuProbeVolume c = constants(s, cascade);
    int width = 0;
    const glm::vec3 lo = cascade.finest().min_corner();
    // Probes below lo.y + 3 m are inside a floor (no open ray, black); the
    // rest see radiance 1. A point between the layers reads the open layer.
    const float floor_y = lo.y + 3.0F;
    const auto texels = fill(
        cascade, width,
        [&](const glm::vec3& p) { return p.y < floor_y ? glm::vec3(0.0F) : glm::vec3(1.0F); },
        [&](const glm::vec3& p) { return p.y < floor_y ? 0.0F : 1.0F; });
    const MediaInputs in = media(cascade, c, texels, width, far_hits);
    const r::ProbeMediaImages image = in.images();
    const glm::vec4 v = r::probe_ambient(c, image, lo + glm::vec3(7.0F, 3.5F, 7.0F));
    EXPECT_NEAR(v.r, 1.0F, 1e-6F);
    // Where every probe around is buried the level holds no light, and
    // reads dark rather than the sky (a closed room must not light up).
    const glm::vec4 inside = r::probe_ambient_level(c, image, 0, lo + glm::vec3(7.0F, 0.5F, 7.0F));
    EXPECT_EQ(inside.a, 0.0F);
    EXPECT_EQ(glm::vec3(inside), glm::vec3(0.0F));
}

TEST(ProbeAmbient, AScrollLeavesTheLookupAtAFixedPointUnchanged) {
    // Toroidal storage: when the volume scrolls, the probes that stay keep
    // their slots, so the lookup at a point covered before and after reads
    // the same probes with the same weights (no pop on recentre). The new
    // probes' slots get a different value here, as they would before their
    // first blend.
    const r::GiSettings s = settings();
    const r::ProbeCascade before = r::probe_cascade_around(s, {0.0F, 2.0F, 0.0F});
    const r::ProbeCascade after =
        r::probe_cascade_around(s, {2.0F * 1.6F, 2.0F, -2.0F * 1.6F}, &before);
    ASSERT_NE(before.finest().base, after.finest().base) << "the camera move must scroll";
    const auto field = [](const glm::vec3& p) {
        return glm::vec3(0.5F + 0.03F * p.x * p.x, 0.25F + 0.1F * p.y, 1.0F + 0.07F * p.z);
    };
    int width = 0;
    std::vector<glm::vec4> texels = fill(before, width, field, [](const glm::vec3&) { return 1.0F; });
    // Overwrite the slots of the probes that entered with a marker value.
    const r::ProbeGrid& g = after.finest();
    for (int z = 0; z < g.counts.z; ++z) {
        for (int y = 0; y < g.counts.y; ++y) {
            for (int x = 0; x < g.counts.x; ++x) {
                const glm::ivec3 local{x, y, z};
                if (!r::probe_scrolled_in(g, before.finest().base, local)) continue;
                const glm::ivec2 t = r::probe_tile(g.counts, r::probe_storage(g, local), 0);
                texels[static_cast<std::size_t>(t.y * width + t.x)] = {9.0F, 9.0F, 9.0F, 1.0F};
            }
        }
    }
    const r::GpuProbeVolume c0 = constants(s, before);
    const r::GpuProbeVolume c1 = constants(s, after);
    // The moments of every slot are far hits (the same tiles whichever
    // probe holds a slot).
    const MediaInputs in = media(before, c0, texels, width, far_hits);
    const r::ProbeMediaImages image = in.images();
    // Points inside both volumes, a fade band (one spacing) away from both
    // edges.
    const glm::vec3 lo = glm::max(before.finest().min_corner(), after.finest().min_corner());
    const glm::vec3 hi = glm::min(before.finest().min_corner() + before.finest().extent(),
                                  after.finest().min_corner() + after.finest().extent());
    int checked = 0;
    for (float fx = 0.15F; fx < 1.0F; fx += 0.2F) {
        for (float fz = 0.1F; fz < 1.0F; fz += 0.2F) {
            const glm::vec3 p = glm::mix(lo + 2.0F, hi - 2.0F, glm::vec3(fx, 0.5F, fz));
            const glm::vec4 a = r::probe_ambient(c0, image, p);
            const glm::vec4 b = r::probe_ambient(c1, image, p);
            ASSERT_FLOAT_EQ(a.a, 1.0F);
            ASSERT_FLOAT_EQ(b.a, 1.0F);
            // The same probes with the same weights; the weights differ only
            // by the fp32 rounding of the position relative to a different
            // volume corner (a few ulps of the interpolated value).
            for (int c = 0; c < 3; ++c) {
                EXPECT_NEAR(a[c], b[c], 4.0F * std::ldexp(std::abs(a[c]), -23))
                    << "at " << p.x << ", " << p.y << ", " << p.z;
            }
            ++checked;
        }
    }
    EXPECT_GE(checked, 20);
}

TEST(ProbeAmbient, LevelsBlendAcrossTheFadeBand) {
    // Two levels holding different constants: inside the fine level's fade
    // band the lookup is between them, by its coverage, and its coverage is
    // the coarse level's (1) there.
    r::GiSettings s = settings();
    s.cascades = 2;
    const r::ProbeCascade cascade = r::probe_cascade_around(s, {0.0F, 2.0F, 0.0F});
    const r::GpuProbeVolume c = constants(s, cascade);
    int width = 0;
    std::vector<glm::vec4> texels = fill(cascade, width, [](const glm::vec3&) { return glm::vec3(0.0F); },
                                         [](const glm::vec3&) { return 1.0F; });
    // Level 1's rows hold 1, level 0's stay 0.
    const r::ProbeGrid& g = cascade.finest();
    for (std::size_t i = static_cast<std::size_t>(width * g.counts.z); i < texels.size(); ++i) {
        texels[i] = {1.0F, 1.0F, 1.0F, 1.0F};
    }
    const MediaInputs in = media(cascade, c, texels, width, far_hits);
    const r::ProbeMediaImages image = in.images();
    const glm::vec3 lo = g.min_corner();
    const glm::vec3 mid = lo + g.extent() * 0.5F;
    // Half a spacing inside the fine level's minimum x edge: coverage 0.5.
    const glm::vec3 p{lo.x + 0.5F * g.spacing, mid.y, mid.z};
    const float coverage = r::probe_level_coverage(c, 0, p);
    ASSERT_NEAR(coverage, 0.5F, 1e-5F);
    const glm::vec4 v = r::probe_ambient(c, image, p);
    EXPECT_NEAR(v.a, 1.0F, 1e-6F);
    EXPECT_NEAR(v.r, 1.0F - coverage, 1e-5F);
}

// A thin wall between two lattice planes: the probes beyond it see the
// sky (radiance 1), those on this side see a dark room (0). A point in the
// room near the wall interpolates between both planes; the far probes'
// rays toward it hit the wall 0.25 m out, so their Chebyshev visibility,
// crushed, leaves the room dark. Without the moments (far hits) the far
// probes would light it by their trilinear weight (#486 review).
TEST(ProbeAmbient, ProbesBeyondAThinWallDoNotLightTheMedium) {
    const r::GiSettings s = settings();
    const r::ProbeCascade cascade = r::probe_cascade_around(s, {0.0F, 2.0F, 0.0F});
    const r::GpuProbeVolume c = constants(s, cascade);
    const glm::vec3 lo = cascade.finest().min_corner();
    // The wall at x = lo.x + 7.75 m, between the planes at 6 and 8 m.
    const float wall = lo.x + 7.75F;
    int width = 0;
    const auto texels = fill(
        cascade, width, [&](const glm::vec3& p) { return glm::vec3(p.x > wall ? 1.0F : 0.0F); },
        [](const glm::vec3&) { return 1.0F; });
    const auto behind_wall = [&](const glm::vec3& p) {
        return p.x > wall ? glm::vec2(0.25F, 0.0625F) : far_hits(p);
    };
    const MediaInputs walled = media(cascade, c, texels, width, behind_wall);
    const MediaInputs open = media(cascade, c, texels, width, far_hits);
    // 0.5 m inside the room: 5/8 of the trilinear weight is beyond the wall.
    const glm::vec3 p = lo + glm::vec3(7.25F, 3.0F, 7.0F);
    const glm::vec4 leak = r::probe_ambient(c, open.images(), p);
    ASSERT_GT(leak.r, 0.5F) << "without visibility the far plane lights the point";
    const glm::vec4 v = r::probe_ambient(c, walled.images(), p);
    EXPECT_FLOAT_EQ(v.a, 1.0F);
    EXPECT_LT(v.r, 0.01F);
}

// The distance a probe's moments are tested against is from its relocated
// position: a probe moved 0.75 m toward the point sees it inside its
// nearest hits (1.0 m) and counts in full; at its lattice point the same
// moments would reject it.
TEST(ProbeAmbient, VisibilityIsFromTheRelocatedProbe) {
    const r::GiSettings s = settings();
    const r::ProbeCascade cascade = r::probe_cascade_around(s, {0.0F, 2.0F, 0.0F});
    const r::GpuProbeVolume c = constants(s, cascade);
    const glm::vec3 lo = cascade.finest().min_corner();
    int width = 0;
    // One probe (lattice lo + (6, 2, 6)) holds radiance 1, the rest 0.
    const glm::vec3 lit = lo + glm::vec3(6.0F, 2.0F, 6.0F);
    const auto is_lit = [&](const glm::vec3& q) { return glm::length(q - lit) < 1e-3F; };
    const auto texels = fill(
        cascade, width, [&](const glm::vec3& q) { return glm::vec3(is_lit(q) ? 1.0F : 0.0F); },
        [](const glm::vec3&) { return 1.0F; });
    MediaInputs in = media(cascade, c, texels, width, [&](const glm::vec3& q) {
        return is_lit(q) ? glm::vec2(1.0F, 1.0F) : far_hits(q);
    });
    // The point 1.5 m from the lit probe along +x (its trilinear share 1/4).
    const glm::vec3 p = lit + glm::vec3(1.5F, 0.0F, 0.0F);
    const float rejected = r::probe_ambient(c, in.images(), p).r;
    // Relocate the lit probe 0.75 m (0.375 spacings) toward the point.
    const glm::ivec3 local = glm::ivec3(glm::round((lit - lo) / s.probe_spacing_m));
    const glm::ivec2 t =
        r::probe_tile(cascade.finest().counts, r::probe_storage(cascade.finest(), local), 0);
    in.data[static_cast<std::size_t>(t.y * width + t.x)] = {0.375F, 0.0F, 0.0F, 0.0F};
    const float moved = r::probe_ambient(c, in.images(), p).r;
    EXPECT_LT(rejected, 0.05F);
    // Its trilinear share, less the 0.001 floor of the weights of the
    // probes off the point's lattice row and column (0.2 %).
    EXPECT_NEAR(moved, 0.25F, 1e-3F);
}

// The probe visibility test (probe_chebyshev) with the clamp, the spread cap
// and the light-bleeding reduction of #504. Two sides of one trade, both on
// the CPU mirror so a change to the constants shows here without a GPU:
// a probe must stop seeing through a thin occluder, and must not stop
// seeing a point on a surface it really sees.

// Distance moments (mean, mean^2) of a lobe laid over the plane `h` m from
// the probe, centred `theta0` degrees from the plane's normal, its angular
// blur gaussian with sigma `blur` degrees (the cos^50 lobe and the 14-texel
// bilinear filter together are about 8 to 16 degrees), hits clamped at
// `cap` (one cell diagonal). A model, not a measurement of the GPU's.
glm::vec2 plane_lobe_moments(float theta0, float blur, float h, float cap) {
    const float pi = 3.14159265F;
    double sum = 0.0, w_sum = 0.0, sum2 = 0.0;
    constexpr int n = 8001;
    for (int i = 0; i < n; ++i) {
        const double t = (theta0 + blur * (-4.0 + 8.0 * i / (n - 1))) * pi / 180.0;
        if (t < 0.0 || t > 89.5 * pi / 180.0) continue;
        const double w = std::exp(-0.5 * std::pow((t - theta0 * pi / 180.0) / (blur * pi / 180.0), 2));
        const double d = std::min(static_cast<double>(h) / std::cos(t), static_cast<double>(cap));
        sum += w * d;
        sum2 += w * d * d;
        w_sum += w;
    }
    return {static_cast<float>(sum / w_sum), static_cast<float>(sum2 / w_sum)};
}

// What the GPU read for the probe above the closed-room test's roof
// (GpuGiMediaLookup.AClosedRoomsMediumSeesNoSkyThroughTheRoof, #504,
// lavapipe): before any change a mean hit of 2.163 m, sigma 1.33 m and weight
// 0.955; with the clamp alone mean 1.980 m, mean^2 5.091 and weight 0.41. The
// point is 2.328 m away behind a roof whose top is 1.28 m along that
// direction.
TEST(ProbeVisibility, TheProbeAboveAThinRoofNoLongerSeesThroughIt) {
    const r::GiSettings s = settings();
    const r::GpuProbeVolume c = constants(s, r::probe_cascade_around(s, {0.0F, 2.0F, 0.0F}));
    EXPECT_LT(r::probe_chebyshev(c, 0, 2.328F, {1.980F, 5.091F}), 0.15F);
}

// On the plane itself (the centre direction's hit distance) the probe keeps
// its weight: the lobe's mean lies at or beyond that hit except where the
// clamp pulls it in (75 degrees, 2.3 m of a 3.46 m clamp), where it costs
// a tenth (blur 13 degrees) to nearly half (16 degrees) of the weight.
TEST(ProbeVisibility, APointOnAGrazingPlaneKeepsItsProbe) {
    const r::GiSettings s = settings();
    const r::GpuProbeVolume c = constants(s, r::probe_cascade_around(s, {0.0F, 2.0F, 0.0F}));
    const float cap = 2.0F * 1.7320508F; // one cell diagonal at 2 m spacing
    const auto seen = [&](float theta0, float blur) {
        const float centre = 0.6F / std::cos(theta0 * 3.14159265F / 180.0F);
        return r::probe_chebyshev(c, 0, centre, plane_lobe_moments(theta0, blur, 0.6F, cap));
    };
    EXPECT_GE(seen(45.0F, 13.0F), 0.99F);
    EXPECT_GE(seen(62.0F, 13.0F), 0.99F);
    EXPECT_GE(seen(62.0F, 16.0F), 0.99F);
    EXPECT_GE(seen(75.0F, 13.0F), 0.85F);
    EXPECT_GE(seen(75.0F, 16.0F), 0.5F);
}

// A metre behind the same planes the probe sees nothing.
TEST(ProbeVisibility, AMetreBehindAGrazingPlaneTheProbeIsRejected) {
    const r::GiSettings s = settings();
    const r::GpuProbeVolume c = constants(s, r::probe_cascade_around(s, {0.0F, 2.0F, 0.0F}));
    const float cap = 2.0F * 1.7320508F;
    for (const float theta0 : {45.0F, 62.0F, 75.0F}) {
        for (const float blur : {8.0F, 13.0F, 16.0F}) {
            const float centre = 0.6F / std::cos(theta0 * 3.14159265F / 180.0F);
            EXPECT_LT(r::probe_chebyshev(c, 0, centre + 1.0F, plane_lobe_moments(theta0, blur, 0.6F, cap)),
                      0.01F)
                << theta0 << " degrees, blur " << blur;
        }
    }
}

} // namespace
