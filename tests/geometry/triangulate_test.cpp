#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <random>
#include <utility>

#include <gtest/gtest.h>

#include "engine/geometry/triangulate.hpp"
#include "geometry/geometry_test_util.hpp"
#include "support/expect_ok.hpp"

using namespace engine::geometry;
using quat::test::geometry::random_star;
using quat::test::geometry::rect;

namespace {

double covered(const Triangulation& t) {
    double a = 0.0;
    for (std::size_t k = 0; k + 2 < t.indices.size(); k += 3) {
        const glm::dvec2 p = t.points[t.indices[k]];
        const glm::dvec2 q = t.points[t.indices[k + 1]];
        const glm::dvec2 r = t.points[t.indices[k + 2]];
        const double c = (q.x - p.x) * (r.y - p.y) - (q.y - p.y) * (r.x - p.x);
        EXPECT_GT(c, 0.0) << "triangle " << k / 3 << " is not counter-clockwise";
        a += 0.5 * c;
    }
    return a;
}

// A conforming triangulation: every point is a vertex (unless it repeats
// another point's position), no edge is used more than twice, and no point
// lies inside an edge (a T-junction).
void expect_conforming(const Triangulation& t) {
    std::map<std::pair<std::uint32_t, std::uint32_t>, int> edges;
    std::vector<bool> used(t.points.size(), false);
    for (std::size_t k = 0; k + 2 < t.indices.size(); k += 3) {
        for (int e = 0; e < 3; ++e) {
            const std::uint32_t a = t.indices[k + e];
            const std::uint32_t b = t.indices[k + (e + 1) % 3];
            used[a] = true;
            ++edges[{std::min(a, b), std::max(a, b)}];
        }
    }
    for (std::size_t i = 0; i < t.points.size(); ++i) {
        bool repeated = false;
        for (std::size_t j = 0; j < t.points.size(); ++j) {
            repeated = repeated || (j != i && used[j] && t.points[j] == t.points[i]);
        }
        EXPECT_TRUE(used[i] || repeated) << "point " << i << " is not a vertex";
    }
    for (const auto& [edge, count] : edges) {
        EXPECT_LE(count, 2) << "edge " << edge.first << "-" << edge.second;
        const glm::dvec2 a = t.points[edge.first];
        const glm::dvec2 b = t.points[edge.second];
        for (std::size_t i = 0; i < t.points.size(); ++i) {
            const glm::dvec2 p = t.points[i];
            if (p == a || p == b) continue;
            const double c = (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
            const double d = glm::dot(p - a, b - a);
            EXPECT_FALSE(c == 0.0 && d > 0.0 && d < glm::dot(b - a, b - a))
                << "point " << i << " lies inside edge " << edge.first << "-" << edge.second;
        }
    }
}

} // namespace

TEST(GeometryTriangulate, SquareWithHole) {
    const Polygon p{rect(0, 0, 4, 4), {{{1, 1}, {1, 3}, {3, 3}, {3, 1}}}};
    auto t = triangulate(p);
    ASSERT_OK(t);
    EXPECT_EQ(t->points.size(), 8U);
    EXPECT_EQ(t->indices.size(), 8U * 3U); // n + 2h - 2 triangles
    EXPECT_DOUBLE_EQ(covered(*t), 12.0);
}

TEST(GeometryTriangulate, AcceptsClockwiseAndCollinearInput) {
    const Polygon cw{{{0, 0}, {0, 2}, {1, 2}, {2, 2}, {2, 0}}, {}};
    auto t = triangulate(cw);
    ASSERT_OK(t);
    EXPECT_DOUBLE_EQ(covered(*t), 4.0);
}

// Collinear points on the sides (as extruded walls, roof caps and sweeps
// produce) stay vertices of the triangulation: no T-junctions.
TEST(GeometryTriangulate, CollinearPointsStayVertices) {
    const Polygon p{{{0, 0}, {1, 0}, {2, 0}, {3, 0}, {3, 1}, {3, 2}, {1.5, 2}, {0, 2}, {0, 1}},
                    {{{1, 0.5}, {1, 1}, {1, 1.5}, {2, 1.5}, {2, 0.5}, {1.5, 0.5}}}};
    auto t = triangulate(p);
    ASSERT_OK(t);
    EXPECT_DOUBLE_EQ(covered(*t), 6.0 - 1.0);
    expect_conforming(*t);
    // A duplicate point is not a T-junction.
    auto d = triangulate(Polygon{{{0, 0}, {2, 0}, {2, 0}, {2, 2}, {1, 2}, {0, 2}}, {}});
    ASSERT_OK(d);
    EXPECT_DOUBLE_EQ(covered(*d), 4.0);
    expect_conforming(*d);
}

// Stars and holed squares with extra points on their sides: earcut drops
// some of them (when it filters around hole bridges or after a failed ear
// pass) and can cut an edge through aligned hole corners; the triangulation
// must still use every point as a vertex. Coordinates are dyadic (a 1/1024
// grid, sides split in halves or quarters), so the extra points are exactly
// collinear, as extruded walls and roof caps make them.
TEST(GeometryTriangulate, FuzzCollinearPointsConform) {
    std::mt19937 rng(7);
    auto subdivide = [&](const Ring& ring) {
        Ring out;
        for (std::size_t i = 0; i < ring.size(); ++i) {
            const glm::dvec2 a = ring[i];
            const glm::dvec2 b = ring[(i + 1) % ring.size()];
            out.push_back(a);
            const int parts = 1 << static_cast<int>(rng() % 3); // 1, 2 or 4
            for (int k = 1; k < parts; ++k) {
                out.push_back(a + (b - a) * (static_cast<double>(k) / parts));
            }
        }
        return out;
    };
    auto snap = [](Ring ring) {
        for (glm::dvec2& p : ring) p = glm::round(p * 1024.0) / 1024.0;
        return ring;
    };
    for (int k = 0; k < 300; ++k) {
        Polygon p;
        if (k % 2 == 0) {
            p.outer = subdivide(snap(random_star(rng, 3 + static_cast<int>(rng() % 30)).outer));
        } else {
            p.outer = subdivide(rect(0, 0, 8, 8));
            for (int h = 0; h < 1 + static_cast<int>(rng() % 3); ++h) {
                const double x = 1.0 + 2.5 * h;
                Ring hole = subdivide(rect(x, 2, 1.5, 4));
                std::reverse(hole.begin(), hole.end());
                p.holes.push_back(hole);
            }
        }
        auto t = triangulate(p);
        ASSERT_OK(t) << "case " << k;
        EXPECT_NEAR(covered(*t), area(p), 1e-9 * area(p)) << "case " << k;
        expect_conforming(*t);
        if (::testing::Test::HasFailure()) {
            FAIL() << "case " << k;
        }
    }
}

TEST(GeometryTriangulate, RefusesDegenerateInput) {
    EXPECT_ERR(triangulate(Polygon{{{0, 0}, {1, 1}}, {}}));
    EXPECT_ERR(triangulate(Polygon{{{0, 0}, {1, 0}, {0, INFINITY}}, {}}));
    // Self-intersecting: triangles cannot cover the signed area.
    EXPECT_ERR(triangulate(Polygon{{{0, 0}, {2, 2}, {2, 0}, {0, 2}}, {}}));
}

TEST(GeometryTriangulate, FuzzStarsCoverTheirArea) {
    std::mt19937 rng(42);
    for (int k = 0; k < 500; ++k) {
        const Polygon p = random_star(rng, 3 + static_cast<int>(rng() % 60));
        auto t = triangulate(p);
        ASSERT_OK(t) << "star " << k;
        EXPECT_NEAR(covered(*t), signed_area(p.outer), 1e-9 * signed_area(p.outer)) << "star " << k;
        expect_conforming(*t);
    }
}
