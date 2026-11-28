// Cross-platform determinism (ROADMAP R23.1): generated meshes must be
// bit-identical on every compiler and OS, so their hashes are golden values.
// They were computed on Linux (clang, libc++); CI checks Windows (MSVC) and
// macOS (Apple clang, arm64). A change to a generator that alters its output
// on purpose updates the value here in the same commit.
//
// Clipper2 is vendored and compiled under the kernel's floating-point rules
// with det_math trigonometry, so offsets (all three joins), booleans, repair
// and flat-topped roofs are covered too.

#include <bit>
#include <cmath>
#include <cstdint>
#include <vector>

#include <gtest/gtest.h>

#include "engine/geometry/mesh_ops.hpp"
#include "engine/geometry/polygon.hpp"
#include "engine/geometry/stone.hpp"
#include "engine/geometry/straight_skeleton.hpp"
#include "engine/geometry/sweep.hpp"
#include "geometry/det_math.hpp"
#include "support/expect_ok.hpp"

using namespace engine::geometry;
namespace asset = engine::asset;

namespace {

std::uint64_t hash_of(const std::expected<MeshData, engine::core::Error>& mesh) {
    EXPECT_TRUE(mesh.has_value()) << (mesh ? "" : mesh.error().message);
    return mesh ? mesh_hash(*mesh) : 0;
}

std::uint64_t roof_hash(const Polygon& p, std::vector<double> weights, RoofOptions options) {
    auto sk = straight_skeleton(p, weights);
    EXPECT_TRUE(sk.has_value()) << (sk ? "" : sk.error().message);
    return sk ? hash_of(roof_mesh(*sk, options)) : 0;
}

// FNV-1a over the bit patterns of every coordinate, ring by ring.
std::uint64_t polygons_hash(const std::expected<PolygonSet, engine::core::Error>& set) {
    EXPECT_TRUE(set.has_value()) << (set ? "" : set.error().message);
    if (!set) return 0;
    std::uint64_t h = 14695981039346656037ULL;
    auto mix = [&](std::uint64_t v) {
        for (int i = 0; i < 8; ++i) {
            h = (h ^ ((v >> (8 * i)) & 0xFFU)) * 1099511628211ULL;
        }
    };
    auto ring = [&](const Ring& r) {
        mix(r.size());
        for (const glm::dvec2 p : r) {
            mix(std::bit_cast<std::uint64_t>(p.x));
            mix(std::bit_cast<std::uint64_t>(p.y));
        }
    };
    mix(set->size());
    for (const Polygon& p : *set) {
        ring(p.outer);
        mix(p.holes.size());
        for (const Ring& hole : p.holes) ring(hole);
    }
    return h;
}

// A curved, irregular footprint: plenty of non-axis-aligned arithmetic.
Polygon blob(double scale = 1.0) {
    Polygon p;
    for (int i = 0; i < 40; ++i) {
        const double a = det::two_pi * i / 40.0;
        const double r = scale * (6.0 + 1.5 * det::sin(3.0 * a) + 0.5 * det::cos(7.0 * a));
        p.outer.push_back({r * det::cos(a), r * det::sin(a)});
    }
    return p;
}

} // namespace

TEST(GeometryGolden, Roofs) {
    RoofOptions options;
    options.base_height = 2.5;
    options.height_scale = 0.75;
    const Polygon plus{{{2, 0}, {4, 0}, {4, 2}, {6, 2}, {6, 4}, {4, 4}, {4, 6}, {2, 6}, {2, 4}, {0, 4}, {0, 2}, {2, 2}}, {}};
    EXPECT_EQ(roof_hash(plus, {}, options), 0x3852045fc39ad5fdULL);
    const Polygon l_shape{{{0, 0}, {8, 0}, {8, 4}, {4, 4}, {4, 8}, {0, 8}}, {}};
    options.gable_material = 1;
    EXPECT_EQ(roof_hash(l_shape, {1, 0, 1, 1, 0, 1}, options), 0x71b3b7a6652dfe39ULL);
    const Polygon courtyard{{{0, 0}, {10, 0}, {10, 10}, {0, 10}}, {{{3, 3}, {3, 7}, {7, 7}, {7, 3}}}};
    EXPECT_EQ(roof_hash(courtyard, {}, options), 0x0a4850f9e0037e05ULL);
    EXPECT_EQ(roof_hash(blob(), {}, options), 0xf6603854382e5726ULL);
    // Flat-topped: the cap is built from the cut slopes' rim.
    options.max_height = 1.2;
    EXPECT_EQ(roof_hash(blob(), {}, options), 0xf4a1c933fa567cccULL);
    EXPECT_EQ(roof_hash(l_shape, {1, 0, 1, 1, 0, 1}, options), 0x7f34a74f6e73d8d2ULL);
}

// Offsets with every join (round joins use det_math inside Clipper2),
// booleans and repair, through the vendored Clipper2.
TEST(GeometryGolden, Polygons) {
    const PolygonSet shape{blob()};
    const std::uint64_t grow[] = {0xa7bca3e184e0f4ULL, 0x864ed3cf3a6a18c2ULL, 0xda516a946ed7eb96ULL};
    const std::uint64_t shrink[] = {0x119112965bec2689ULL, 0xa456a7c766380b50ULL, 0x5c3c4d8c656f0bf8ULL};
    int i = 0;
    for (const JoinType join : {JoinType::miter, JoinType::round, JoinType::square}) {
        OffsetOptions o;
        o.join = join;
        o.arc_tolerance = 0.01;
        EXPECT_EQ(polygons_hash(offset(shape, 0.8, o)), grow[i]) << "join " << i;
        EXPECT_EQ(polygons_hash(offset(shape, -1.3, o)), shrink[i]) << "join " << i;
        ++i;
    }
    // A rotated square across the blob.
    Polygon square{{{-3, -3}, {3, -3}, {3, 3}, {-3, 3}}, {}};
    for (glm::dvec2& p : square.outer) p = glm::dvec2(p.x * 0.8 - p.y * 0.6, p.x * 0.6 + p.y * 0.8) + 2.0;
    const PolygonSet clip{square};
    EXPECT_EQ(polygons_hash(boolean(BooleanOp::unite, shape, clip)), 0x13c2cdfc1642050eULL);
    EXPECT_EQ(polygons_hash(boolean(BooleanOp::intersect, shape, clip)), 0xaa7dec7210b18889ULL);
    EXPECT_EQ(polygons_hash(boolean(BooleanOp::subtract, shape, clip)), 0x2214ea79cc785d80ULL);
    EXPECT_EQ(polygons_hash(boolean(BooleanOp::exclusive_or, shape, clip)), 0x2668db5140651e24ULL);
    // A self-intersecting star (pentagram) over a smaller blob.
    std::vector<Ring> rings{blob(0.5).outer, {}};
    for (int k = 0; k < 5; ++k) {
        const double a = det::two_pi * (2 * k) / 5.0 + 0.3;
        rings[1].push_back({4.0 * det::cos(a) + 1.0, 4.0 * det::sin(a) - 0.5});
    }
    EXPECT_EQ(polygons_hash(repair(rings, FillRule::non_zero)), 0x30499634830ce6d8ULL);
    EXPECT_EQ(polygons_hash(repair(rings, FillRule::even_odd)), 0x3b23335f3aeb69faULL);
}

TEST(GeometryGolden, SweptWall) {
    std::vector<glm::dvec3> path;
    for (int i = 0; i <= 32; ++i) {
        const double a = i / 32.0 * 3.0;
        path.push_back({a * 4.0, 0.25 * a, det::sin(a * 2.0) * 2.0});
    }
    auto frames = path_frames(path);
    ASSERT_OK(frames);
    const std::vector<glm::dvec2> profile{{-0.35, 0}, {0.35, 0}, {0.3, 1.6}, {0.15, 1.8}, {-0.15, 1.8}, {-0.3, 1.6}};
    SweepOptions options;
    options.closed_profile = true;
    options.cap_start = options.cap_end = true;
    EXPECT_EQ(hash_of(sweep(profile, *frames, options)), 0xa452c1770b827db7ULL);
}

TEST(GeometryGolden, Stones) {
    StoneOptions options;
    options.seed = 7;
    EXPECT_EQ(hash_of(generate_stone(options)), 0x74bfcfcae60e7e22ULL);
    options.seed = 1234567;
    options.roundness = 0.2F;
    options.chips = 6;
    options.subdivisions = 4;
    EXPECT_EQ(hash_of(generate_stone(options)), 0xd6902aa948a6ae94ULL);
}

TEST(GeometryGolden, TaperedExtrusion) {
    const Polygon p{{{0, 0}, {6, 0}, {6, 3}, {3, 5}, {0, 3}}, {{{2, 1}, {2, 2}, {4, 2}, {4, 1}}}};
    ExtrudeOptions options;
    options.height = 3.0;
    options.taper = 0.2;
    EXPECT_EQ(hash_of(extrude(p, options)), 0x2d9187d2254dbdd3ULL);
}
