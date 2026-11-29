#include "engine/geometry/mesh_ops.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <set>
#include <vector>

#include "geometry/det_math.hpp"
#include "geometry/mesh_detail.hpp"

// Topology-preserving normal refresh for region updates of dynamic meshes
// (ROADMAP R23.2): the per-corner rule of compute_normals (Thürmer &
// Wüthrich 1998 angle weights, crease grouping), restricted to the vertices
// a move affects.

namespace engine::geometry {

namespace {

using PositionKey = std::array<std::uint32_t, 3>;

PositionKey position_key(glm::vec3 p) {
    return {detail::float_bits(p.x), detail::float_bits(p.y), detail::float_bits(p.z)};
}

struct Face {
    glm::dvec3 normal{0.0};             // unit, or zero when degenerate
    std::array<double, 3> angle{0.0, 0.0, 0.0}; // corner angles
};

Face face_of(const MeshData& mesh, std::size_t t) {
    Face f;
    glm::dvec3 p[3];
    for (int k = 0; k < 3; ++k) {
        p[k] = glm::dvec3(mesh.vertices[mesh.indices[3 * t + k]].position);
    }
    const glm::dvec3 n = glm::cross(p[1] - p[0], p[2] - p[0]);
    const double len = glm::length(n);
    if (len <= 0.0) {
        return f;
    }
    f.normal = n / len;
    for (int k = 0; k < 3; ++k) {
        const glm::dvec3 e1 = p[(k + 1) % 3] - p[k];
        const glm::dvec3 e2 = p[(k + 2) % 3] - p[k];
        const double l1 = glm::length(e1);
        const double l2 = glm::length(e2);
        if (l1 > 0.0 && l2 > 0.0) {
            f.angle[k] = det::acos(std::clamp(glm::dot(e1, e2) / (l1 * l2), -1.0, 1.0));
        }
    }
    return f;
}

} // namespace

VertexRange update_normals(const MeshData& before, MeshData& mesh, VertexRange moved, const NormalOptions& options) {
    const std::size_t n = mesh.vertices.size();
    const std::uint32_t end = static_cast<std::uint32_t>(std::min<std::size_t>(n, std::size_t{moved.first} + moved.count));
    if (moved.first >= end || before.vertices.size() != n || before.indices != mesh.indices) {
        return moved;
    }
    // Positions whose corner groups change: the moved vertices' old and new
    // positions, and every position on a triangle with a moved vertex.
    std::set<PositionKey> keys;
    for (std::uint32_t v = moved.first; v < end; ++v) {
        keys.insert(position_key(before.vertices[v].position));
        keys.insert(position_key(mesh.vertices[v].position));
    }
    const std::size_t triangles = mesh.indices.size() / 3;
    for (std::size_t t = 0; t < triangles; ++t) {
        const std::uint32_t* tri = &mesh.indices[3 * t];
        if ((tri[0] >= moved.first && tri[0] < end) || (tri[1] >= moved.first && tri[1] < end) ||
            (tri[2] >= moved.first && tri[2] < end)) {
            for (int k = 0; k < 3; ++k) {
                keys.insert(position_key(mesh.vertices[tri[k]].position));
            }
        }
    }
    // The corners at those positions (in the new mesh), and their faces.
    std::map<PositionKey, std::vector<std::uint32_t>> corners_at;
    std::map<std::size_t, Face> faces;
    for (std::uint32_t c = 0; c < mesh.indices.size(); ++c) {
        const PositionKey key = position_key(mesh.vertices[mesh.indices[c]].position);
        if (keys.contains(key)) {
            corners_at[key].push_back(c);
            if (!faces.contains(c / 3)) {
                faces.emplace(c / 3, face_of(mesh, c / 3));
            }
        }
    }
    const double crease = std::clamp(static_cast<double>(options.crease_angle_degrees), 0.0, 180.0);
    const double cos_crease = det::cos(det::radians(crease));
    // Each affected vertex: the mean of its corners' normals (equal unless
    // the crease grouping disagrees between them).
    std::map<std::uint32_t, glm::dvec3> sums;
    for (const auto& [key, list] : corners_at) {
        for (const std::uint32_t c : list) {
            const glm::dvec3 own = faces.at(c / 3).normal;
            glm::dvec3 corner{0.0};
            if (crease > 0.0) {
                for (const std::uint32_t o : list) {
                    const Face& other = faces.at(o / 3);
                    if (glm::dot(own, other.normal) >= cos_crease - 1e-12) {
                        corner += other.normal * other.angle[o % 3];
                    }
                }
            }
            const double len = glm::length(corner);
            corner = len > 0.0 ? corner / len : own;
            sums[mesh.indices[c]] += corner;
        }
    }
    std::uint32_t lo = moved.first;
    std::uint32_t hi = end;
    for (const auto& [v, sum] : sums) {
        const double len = glm::length(sum);
        if (len <= 0.0) {
            continue; // only degenerate triangles here: keep the normal
        }
        asset::Vertex& vertex = mesh.vertices[v];
        vertex.normal = glm::vec3(sum / len);
        const glm::dvec3 nrm(vertex.normal);
        const glm::dvec3 t(vertex.tangent);
        const glm::dvec3 ortho = t - nrm * glm::dot(nrm, t);
        const double tl = glm::length(ortho);
        if (tl > 1e-12) {
            vertex.tangent = glm::vec4(glm::vec3(ortho / tl), vertex.tangent.w);
        }
        lo = std::min(lo, v);
        hi = std::max(hi, v + 1);
    }
    return VertexRange{lo, hi - lo};
}

} // namespace engine::geometry
