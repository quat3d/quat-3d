// Surface-domain scatter (ROADMAP R9.5): placements on a triangle mesh,
// uniformly distributed by area. See include/engine/scene/scatter_domains.hpp.
//
// Each candidate picks a triangle with probability proportional to its area
// (binary search of the cumulative-area table) and a uniform point in it
// from two uniforms r1, r2:
//     p = (1 - sqrt r1) A + sqrt r1 (1 - r2) B + sqrt r1 r2 C
// (R. Osada, T. Funkhouser, B. Chazelle, D. Dobkin, "Shape Distributions",
// ACM TOG 21(4), 2002, section 4.2). The normal filter keeps faces whose
// normal lies within an angle range from world up; minimum spacing rejects
// darts in generation order (a 3D hash grid). Candidate i draws only from
// hash(seed, i), so its position never depends on the other candidates.
//
// Deterministic across platforms: + - * / sqrt only, no contraction; the
// area table is summed in double, in index order.

#include <algorithm>
#include <cmath>

#include "scatter_random.hpp"

namespace engine::scene {

using namespace scatter_detail;

std::vector<ScatterPlacement> surface_placements(const ScatterSurface& surface, const SurfaceMesh& mesh,
                                                 const glm::mat4& to_world, const ScatterStyle& style,
                                                 std::uint32_t seed, const ScatterGround& ground,
                                                 const ScatterMaskSet& masks, std::size_t limit) {
    std::vector<ScatterPlacement> out;
    const std::size_t tris = mesh.indices.size() / 3;
    if (tris == 0 || limit == 0 || !(surface.density > 0.0F) || !std::isfinite(surface.density)) return out;

    // World-space triangles (a mirroring transform flips the winding, so the
    // normals are flipped back), their unit normals and the area table.
    const float det = glm::determinant(glm::mat3(to_world));
    if (!std::isfinite(det) || det == 0.0F) return out;
    const float flip = det < 0.0F ? -1.0F : 1.0F;
    std::vector<glm::vec3> world(mesh.positions.size());
    for (std::size_t i = 0; i < world.size(); ++i) {
        const glm::vec3& p = mesh.positions[i];
        world[i] = glm::vec3(to_world[0]) * p.x + glm::vec3(to_world[1]) * p.y + glm::vec3(to_world[2]) * p.z +
                   glm::vec3(to_world[3]);
    }
    const float cos_lo = cos_deg(glm::clamp(surface.normal_deg.x, 0.0F, 180.0F));
    const float cos_hi = cos_deg(glm::clamp(surface.normal_deg.y, 0.0F, 180.0F));
    std::vector<double> cdf(tris, 0.0);
    std::vector<glm::vec3> normals(tris, glm::vec3(0.0F));
    double total = 0.0;
    for (std::size_t t = 0; t < tris; ++t) {
        const std::uint32_t i0 = mesh.indices[3 * t];
        const std::uint32_t i1 = mesh.indices[3 * t + 1];
        const std::uint32_t i2 = mesh.indices[3 * t + 2];
        double area = 0.0;
        if (i0 < world.size() && i1 < world.size() && i2 < world.size()) {
            const glm::vec3 n = glm::cross(world[i1] - world[i0], world[i2] - world[i0]) * flip;
            const float len = std::sqrt(glm::dot(n, n));
            if (len > 0.0F && std::isfinite(len)) {
                normals[t] = n / len;
                // The filter is a property of the face: filtered faces get no
                // area, so the density holds over the faces that pass.
                const float ny = normals[t].y;
                const bool pass = ny <= cos_lo + 1e-6F && ny >= cos_hi - 1e-6F;
                if (pass) area = 0.5 * static_cast<double>(len);
            }
        }
        total += area;
        cdf[t] = total;
    }
    if (!(total > 0.0)) return out;
    const double wanted = std::round(static_cast<double>(surface.density) * total);
    const auto count = static_cast<std::size_t>(std::min(wanted, static_cast<double>(limit)));

    SpacingGrid grid(std::isfinite(surface.min_spacing) ? std::max(surface.min_spacing, 0.0F) : 0.0F, true);
    const std::uint64_t stream = mix(static_cast<std::uint64_t>(seed), k_stream_surface);
    out.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        const std::uint64_t key = mix(stream, i);
        const std::uint64_t h0 = splitmix64(key ^ 0x51DEULL);
        const std::uint64_t h1 = splitmix64(h0);
        const std::uint64_t h2 = splitmix64(h1);
        // 53-bit uniform for the triangle pick (double, exact).
        const double u = static_cast<double>(h0 >> 11U) * (1.0 / 9007199254740992.0) * total;
        const auto it = std::upper_bound(cdf.begin(), cdf.end(), u);
        const std::size_t t = std::min<std::size_t>(static_cast<std::size_t>(it - cdf.begin()), tris - 1);
        const float r1 = std::sqrt(unit_from_bits(h1));
        const float r2 = unit_from_bits(h2);
        const glm::vec3& A = world[mesh.indices[3 * t]];
        const glm::vec3& B = world[mesh.indices[3 * t + 1]];
        const glm::vec3& C = world[mesh.indices[3 * t + 2]];
        const glm::vec3 p = A * (1.0F - r1) + B * (r1 * (1.0F - r2)) + C * (r1 * r2);
        if (p.y < style.height_m.x || p.y > style.height_m.y) continue;
        if (!grid.fits(p)) continue;
        if (!masks.empty() && !masks_accept(masks, p, ground)) continue;
        const PlacementDraws dr = draws(key);
        const glm::quat base = style.random_yaw ? yaw_quat(dr.yaw) : glm::quat(1.0F, 0.0F, 0.0F, 0.0F);
        grid.insert(p);
        out.push_back(place(style, p, normals[t], base, dr));
    }
    return out;
}

} // namespace engine::scene
