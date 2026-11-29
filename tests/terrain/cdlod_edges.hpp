#pragma once

// Crack check shared by the CPU (cdlod_test.cpp) and GPU
// (render/terrain_cdlod_vertex_gpu_test.cpp) CDLOD tests: for each pair of
// patches sharing an edge, both sides' morphed edge polylines (position along
// the edge, height) must agree, so there are no cracks and no T-junctions.

#include <algorithm>
#include <cstdint>
#include <functional>
#include <span>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/terrain/cdlod.hpp"

namespace cdlod_test {

// The morphed vertex (gx, gz) of a patch: CPU cdlod_vertex or a GPU readback.
using VertexFn = std::function<engine::terrain::CdlodVertex(const engine::terrain::CdlodPatch&,
                                                            std::uint32_t, std::uint32_t)>;

[[nodiscard]] inline std::int32_t patch_size(const engine::terrain::CdlodPatch& p) {
    return static_cast<std::int32_t>(engine::terrain::cdlod_patch_quads) << p.level;
}

// Returns the number of shared edges checked (0 fails the test: nothing was
// compared). `tolerance` in metres.
inline int expect_edges_agree(std::span<const engine::terrain::CdlodPatch> patches,
                              const VertexFn& vertex, float tolerance = 1e-3F) {
    struct Edge {
        std::int32_t fixed;          // the line (x for vertical edges, z for horizontal)
        std::int32_t lo, hi;         // span along the line
        bool         vertical;       // x = fixed
        std::vector<glm::vec2> poly; // (coordinate along the line, height)
        std::uint32_t level;
    };
    std::vector<Edge> edges;
    const auto n = engine::terrain::cdlod_patch_quads;
    for (const engine::terrain::CdlodPatch& p : patches) {
        const std::int32_t s = patch_size(p);
        for (int side = 0; side < 4; ++side) {
            Edge e;
            e.vertical = side < 2;
            e.level = p.level;
            e.fixed = e.vertical ? p.corner.x + (side == 1 ? s : 0)
                                 : p.corner.y + (side == 3 ? s : 0);
            e.lo = e.vertical ? p.corner.y : p.corner.x;
            e.hi = e.lo + s;
            for (std::uint32_t t = 0; t <= n; ++t) {
                const std::uint32_t gx = e.vertical ? (side == 1 ? n : 0) : t;
                const std::uint32_t gz = e.vertical ? t : (side == 3 ? n : 0);
                const auto v = vertex(p, gx, gz);
                const float along = e.vertical ? v.lattice.y : v.lattice.x;
                const float across = e.vertical ? v.lattice.x : v.lattice.y;
                EXPECT_EQ(across, static_cast<float>(e.fixed)) << "edge vertex left its edge";
                if (across != static_cast<float>(e.fixed)) return 0;
                e.poly.emplace_back(along, v.height);
            }
            edges.push_back(std::move(e));
        }
    }
    const auto eval = [](const std::vector<glm::vec2>& poly, float s) {
        for (std::size_t i = 0; i + 1 < poly.size(); ++i) {
            if (s >= poly[i].x && s <= poly[i + 1].x) {
                const float len = poly[i + 1].x - poly[i].x;
                if (len <= 0.0F) return poly[i].y;
                return poly[i].y + (s - poly[i].x) / len * (poly[i + 1].y - poly[i].y);
            }
        }
        return poly.back().y;
    };
    int shared = 0;
    for (std::size_t i = 0; i < edges.size(); ++i) {
        for (std::size_t j = i + 1; j < edges.size(); ++j) {
            const Edge& a = edges[i];
            const Edge& b = edges[j];
            if (a.vertical != b.vertical || a.fixed != b.fixed) continue;
            const std::int32_t lo = std::max(a.lo, b.lo);
            const std::int32_t hi = std::min(a.hi, b.hi);
            if (hi <= lo) continue;
            ++shared;
            EXPECT_LE(a.level > b.level ? a.level - b.level : b.level - a.level, 1U)
                << "neighbours two levels apart";
            for (const auto* poly : {&a.poly, &b.poly}) {
                for (const glm::vec2& v : *poly) {
                    if (v.x < static_cast<float>(lo) || v.x > static_cast<float>(hi)) continue;
                    const float ha = eval(a.poly, v.x);
                    const float hb = eval(b.poly, v.x);
                    EXPECT_NEAR(ha, hb, tolerance)
                        << "crack on line " << a.fixed << (a.vertical ? " (x)" : " (z)")
                        << " at " << v.x << ", levels " << a.level << "/" << b.level;
                    if (std::abs(ha - hb) > tolerance) return shared;
                }
            }
        }
    }
    EXPECT_GT(shared, 0);
    return shared;
}

} // namespace cdlod_test
