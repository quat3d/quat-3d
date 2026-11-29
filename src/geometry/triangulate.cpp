#include "engine/geometry/triangulate.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <format>
#include <tuple>
#include <map>
#include <utility>

#include <mapbox/earcut.hpp>

namespace mapbox::util {

// earcut reads points through nth<I, T>::get.
template <> struct nth<0, glm::dvec2> {
    static double get(const glm::dvec2& p) { return p.x; }
};
template <> struct nth<1, glm::dvec2> {
    static double get(const glm::dvec2& p) { return p.y; }
};

} // namespace mapbox::util

namespace engine::geometry {

namespace {

double cross(glm::dvec2 a, glm::dvec2 b, glm::dvec2 c) {
    return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
}

// Restores a conforming triangulation. earcut skips collinear and duplicate
// ring points (filterPoints, around hole bridges and after a failed ear pass)
// and can emit zero-area triangles, which are dropped; either way a point can
// end up inside another triangle's edge without being one of its vertices (a
// T-junction: a crack for welding, crease normals and rasterisation). Each such
// point splits the triangles on both sides of the edge, so every input point
// is a vertex and every edge is shared by two triangles or on the boundary.
class Conformer {
public:
    Conformer(const std::vector<glm::dvec2>& points, std::vector<std::uint32_t>& indices)
        : points_(points), indices_(indices) {
        for (std::size_t t = 0; 3 * t < indices_.size(); ++t) {
            for (int k = 0; k < 3; ++k) {
                if (!edges_.emplace(key(corner(t, k), corner(t, k + 1)), t).second) {
                    valid_ = false; // a directed edge twice: not a manifold to repair
                }
            }
        }
    }

    [[nodiscard]] bool valid() const { return valid_; }

    // Every edge once (a < b when both directions exist).
    [[nodiscard]] std::vector<std::pair<std::uint32_t, std::uint32_t>> undirected_edges() const {
        std::vector<std::pair<std::uint32_t, std::uint32_t>> out;
        for (const auto& [k, t] : edges_) {
            const auto a = static_cast<std::uint32_t>(k >> 32U);
            const auto b = static_cast<std::uint32_t>(k & 0xFFFFFFFFU);
            if (a < b || !edges_.contains(key(b, a))) {
                out.emplace_back(a, b);
            }
        }
        return out;
    }

    // Splits edge a-b at m (a point inside it) in both triangles that share it.
    bool split_edge(std::uint32_t a, std::uint32_t b, std::uint32_t m) {
        const bool forward = split(a, b, m);
        const bool backward = split(b, a, m);
        return forward || backward;
    }

    static bool on_segment(glm::dvec2 a, glm::dvec2 b, glm::dvec2 p) {
        if (p == a || p == b || cross(a, b, p) != 0.0) {
            return false;
        }
        const double d = glm::dot(p - a, b - a);
        return d > 0.0 && d < glm::dot(b - a, b - a);
    }

private:
    // Splits the triangle with directed edge (a, b) at m.
    bool split(std::uint32_t a, std::uint32_t b, std::uint32_t m) {
        const auto it = edges_.find(key(a, b));
        if (it == edges_.end()) {
            return false;
        }
        const std::size_t t = it->second;
        int k = 0;
        while (corner(t, k) != a) {
            ++k;
        }
        const std::uint32_t r = corner(t, k + 2);
        // (a, b, r) -> (a, m, r) + (m, b, r): both keep the orientation, unless
        // rounding makes one of them flat (a sliver), which is left alone.
        if (r == m || !(cross(points_[a], points_[m], points_[r]) > 0.0) ||
            !(cross(points_[m], points_[b], points_[r]) > 0.0)) {
            return false;
        }
        edges_.erase(it);
        edges_.erase(key(b, r));
        edges_.erase(key(r, a));
        const std::size_t n = indices_.size() / 3;
        indices_[3 * t] = a;
        indices_[3 * t + 1] = m;
        indices_[3 * t + 2] = r;
        indices_.insert(indices_.end(), {m, b, r});
        edges_[key(a, m)] = t;
        edges_[key(m, r)] = t;
        edges_[key(r, a)] = t;
        edges_[key(m, b)] = n;
        edges_[key(b, r)] = n;
        edges_[key(r, m)] = n;
        return true;
    }

    static std::uint64_t key(std::uint32_t a, std::uint32_t b) { return (std::uint64_t{a} << 32U) | b; }
    [[nodiscard]] std::uint32_t corner(std::size_t t, int k) const { return indices_[3 * t + (k % 3)]; }

    const std::vector<glm::dvec2>& points_;
    std::vector<std::uint32_t>& indices_;
    std::map<std::uint64_t, std::size_t> edges_; // ordered: the repair is deterministic
    bool valid_ = true;
};

// Points bucketed in a uniform grid; walks the cells a segment crosses.
class PointGrid {
public:
    explicit PointGrid(const std::vector<glm::dvec2>& points) {
        lo_ = hi_ = points.empty() ? glm::dvec2(0.0) : points[0];
        for (const glm::dvec2 p : points) {
            lo_ = glm::min(lo_, p);
            hi_ = glm::max(hi_, p);
        }
        const double extent = std::max(hi_.x - lo_.x, hi_.y - lo_.y);
        n_ = std::clamp(static_cast<int>(std::ceil(std::sqrt(static_cast<double>(points.size()) / 2.0))), 1, 1024);
        cell_ = extent > 0.0 ? extent / n_ : 1.0;
        std::vector<std::uint32_t> count(static_cast<std::size_t>(n_) * n_ + 1, 0);
        for (const glm::dvec2 p : points) {
            ++count[index(column(p.x), row(p.y)) + 1];
        }
        for (std::size_t i = 1; i < count.size(); ++i) {
            count[i] += count[i - 1];
        }
        start_ = count;
        items_.resize(points.size());
        for (std::uint32_t i = 0; i < points.size(); ++i) {
            items_[count[index(column(points[i].x), row(points[i].y))]++] = i;
        }
    }

    // Calls f(point) for every point in a cell the segment a-b touches.
    template <typename F> void along(glm::dvec2 a, glm::dvec2 b, F&& f) const {
        if (a.x > b.x) {
            std::swap(a, b);
        }
        const int c0 = column(a.x);
        const int c1 = column(b.x);
        for (int c = c0; c <= c1; ++c) {
            // The segment's y range within this column (all of it if vertical).
            double y0 = a.y;
            double y1 = b.y;
            if (b.x > a.x) {
                const double x0 = std::max(a.x, lo_.x + c * cell_);
                const double x1 = std::min(b.x, lo_.x + (c + 1) * cell_);
                y0 = a.y + (b.y - a.y) * ((x0 - a.x) / (b.x - a.x));
                y1 = a.y + (b.y - a.y) * ((x1 - a.x) / (b.x - a.x));
            }
            int r0 = row(std::min(y0, y1));
            int r1 = row(std::max(y0, y1));
            // Rounding at cell borders: one cell of slack each way.
            r0 = std::max(0, r0 - 1);
            r1 = std::min(n_ - 1, r1 + 1);
            for (int cc = std::max(0, c - 1); cc <= std::min(n_ - 1, c + 1); ++cc) {
                for (int r = r0; r <= r1; ++r) {
                    const std::size_t i = index(cc, r);
                    for (std::uint32_t k = start_[i]; k < start_[i + 1]; ++k) {
                        f(items_[k]);
                    }
                }
            }
        }
    }

private:
    [[nodiscard]] int column(double x) const { return std::clamp(static_cast<int>((x - lo_.x) / cell_), 0, n_ - 1); }
    [[nodiscard]] int row(double y) const { return std::clamp(static_cast<int>((y - lo_.y) / cell_), 0, n_ - 1); }
    [[nodiscard]] std::size_t index(int c, int r) const {
        return static_cast<std::size_t>(r) * static_cast<std::size_t>(n_) + static_cast<std::size_t>(c);
    }

    glm::dvec2 lo_{0.0};
    glm::dvec2 hi_{0.0};
    double cell_ = 1.0;
    int n_ = 1;
    std::vector<std::uint32_t> start_;
    std::vector<std::uint32_t> items_;
};

// Finds every point strictly inside an edge (through a point grid, so the
// search is near-linear) and splits the edge's triangles at it, nearest
// first along the edge. A split's new interior edges are checked again on the
// next pass.
void conform(const std::vector<glm::dvec2>& points, std::vector<std::uint32_t>& indices) {
    Conformer conformer(points, indices);
    if (!conformer.valid() || points.size() < 4) {
        return;
    }
    const PointGrid grid(points);
    std::vector<std::uint32_t> inside;
    for (int pass = 0; pass < 4; ++pass) {
        bool changed = false;
        for (const auto& [a, b] : conformer.undirected_edges()) {
            inside.clear();
            const glm::dvec2 pa = points[a];
            const glm::dvec2 pb = points[b];
            grid.along(pa, pb, [&](std::uint32_t p) {
                if (Conformer::on_segment(pa, pb, points[p])) {
                    inside.push_back(p);
                }
            });
            if (inside.empty()) {
                continue;
            }
            const glm::dvec2 dir = pb - pa;
            std::sort(inside.begin(), inside.end(), [&](std::uint32_t p, std::uint32_t q) {
                const double dp = glm::dot(points[p] - pa, dir);
                const double dq = glm::dot(points[q] - pa, dir);
                return dp != dq ? dp < dq : p < q;
            });
            std::uint32_t from = a;
            for (const std::uint32_t m : inside) {
                if (points[m] == points[from]) {
                    continue; // a repeated point: no new vertex
                }
                if (conformer.split_edge(from, b, m)) {
                    from = m;
                    changed = true;
                }
            }
        }
        if (!changed) {
            break;
        }
    }
}

} // namespace

std::expected<Triangulation, core::Error> triangulate(const Polygon& polygon) {
    if (polygon.outer.size() < 3) {
        return std::unexpected(core::make_error(
            std::format("triangulate: outer ring has {} points, needs at least 3", polygon.outer.size())));
    }
    std::vector<std::vector<glm::dvec2>> rings;
    rings.reserve(1 + polygon.holes.size());
    rings.push_back(polygon.outer);
    for (const Ring& hole : polygon.holes) {
        if (hole.size() >= 3) {
            rings.push_back(hole);
        }
    }
    Triangulation out;
    for (std::size_t r = 0; r < rings.size(); ++r) {
        for (std::size_t i = 0; i < rings[r].size(); ++i) {
            const glm::dvec2 p = rings[r][i];
            if (!std::isfinite(p.x) || !std::isfinite(p.y)) {
                return std::unexpected(core::make_error(
                    std::format("triangulate: ring {} point {} is not finite", r, i)));
            }
            out.points.push_back(p);
        }
    }
    if (out.points.size() > std::size_t{UINT32_MAX} / 4) {
        return std::unexpected(core::make_error("triangulate: too many points"));
    }
    out.indices = mapbox::earcut<std::uint32_t>(rings);

    // Make every triangle counter-clockwise and drop zero-area ones (earcut
    // emits them for collinear input points); check coverage.
    std::vector<std::uint32_t> kept;
    kept.reserve(out.indices.size());
    double covered = 0.0;
    for (std::size_t t = 0; t + 2 < out.indices.size(); t += 3) {
        std::array<std::uint32_t, 3> tri{out.indices[t], out.indices[t + 1], out.indices[t + 2]};
        double a = cross(out.points[tri[0]], out.points[tri[1]], out.points[tri[2]]);
        if (a == 0.0) {
            continue;
        }
        if (a < 0.0) {
            std::swap(tri[1], tri[2]);
            a = -a;
        }
        covered += 0.5 * a;
        kept.insert(kept.end(), tri.begin(), tri.end());
    }
    out.indices = std::move(kept);
    conform(out.points, out.indices);
    const double expected_area = area(Polygon{polygon.outer, {rings.begin() + 1, rings.end()}});
    const double tolerance = 1e-9 * std::max(1.0, std::fabs(expected_area)) + 1e-12;
    if (std::fabs(covered - std::fabs(expected_area)) > std::max(tolerance, 1e-6 * std::fabs(expected_area))) {
        return std::unexpected(core::make_error(std::format(
            "triangulate: triangles cover {} m^2 of a {} m^2 polygon; the rings self-intersect or holes "
            "overlap the outer ring (run geometry::repair first)",
            covered, std::fabs(expected_area))));
    }
    return out;
}

} // namespace engine::geometry
