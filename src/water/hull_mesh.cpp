// Hull meshes for buoyancy (ROADMAP R16.2): boxes, spheres and capsules as
// closed, outward-wound triangle meshes subdivided to a target edge length.
// See include/engine/water/hull_buoyancy.hpp.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

#include "engine/water/hull_buoyancy.hpp"
#include "geometry/det_math.hpp"

namespace engine::water {

namespace {

namespace det = geometry::det;

constexpr int k_max_cells = 64; // per axis of a box face / around a capsule

int cells(float span, float max_edge, int lo, int hi) {
    const float n = std::ceil(span / max_edge);
    if (!(n >= static_cast<float>(lo))) return lo; // also NaN
    return n >= static_cast<float>(hi) ? hi : static_cast<int>(n);
}

float sanitize_edge(float max_edge) {
    return std::isfinite(max_edge) && max_edge > 1e-3F ? max_edge : 1e-3F;
}

void add_tri(HullMesh& m, std::uint32_t a, std::uint32_t b, std::uint32_t c) {
    m.indices.push_back(a);
    m.indices.push_back(b);
    m.indices.push_back(c);
}

// One face of a box: the grid c + u (2i/nu - 1) + v (2j/nv - 1), with
// cross(u, v) along the outward normal.
void box_face(HullMesh& m, glm::vec3 c, glm::vec3 u, glm::vec3 v, int nu, int nv) {
    const auto base = static_cast<std::uint32_t>(m.vertices.size());
    for (int j = 0; j <= nv; ++j) {
        const float sv = 2.0F * static_cast<float>(j) / static_cast<float>(nv) - 1.0F;
        for (int i = 0; i <= nu; ++i) {
            const float su = 2.0F * static_cast<float>(i) / static_cast<float>(nu) - 1.0F;
            m.vertices.push_back(c + u * su + v * sv);
        }
    }
    const auto row = static_cast<std::uint32_t>(nu + 1);
    for (int j = 0; j < nv; ++j) {
        for (int i = 0; i < nu; ++i) {
            const std::uint32_t p00 = base + static_cast<std::uint32_t>(j) * row + static_cast<std::uint32_t>(i);
            const std::uint32_t p10 = p00 + 1;
            const std::uint32_t p01 = p00 + row;
            const std::uint32_t p11 = p01 + 1;
            add_tri(m, p00, p10, p11);
            add_tri(m, p00, p11, p01);
        }
    }
}

// A surface of revolution about Y: rings of (radius, y) from the bottom pole
// to the top pole (the poles are single vertices), `segments` around.
HullMesh revolve(std::span<const glm::vec2> rings, int segments) {
    HullMesh m;
    const auto seg = static_cast<std::uint32_t>(segments);
    std::vector<glm::vec2> around(seg);
    for (std::uint32_t s = 0; s < seg; ++s) {
        double sn = 0.0;
        double cs = 1.0;
        det::sincos(det::two_pi * static_cast<double>(s) / static_cast<double>(seg), sn, cs);
        around[s] = glm::vec2(static_cast<float>(cs), static_cast<float>(sn));
    }
    m.vertices.emplace_back(0.0F, rings.front().y, 0.0F); // bottom pole
    for (std::size_t r = 1; r + 1 < rings.size(); ++r) {
        for (std::uint32_t s = 0; s < seg; ++s) {
            m.vertices.emplace_back(rings[r].x * around[s].x, rings[r].y, rings[r].x * around[s].y);
        }
    }
    m.vertices.emplace_back(0.0F, rings.back().y, 0.0F); // top pole
    const auto inner = static_cast<std::uint32_t>(rings.size() - 2);
    const auto ring_at = [seg](std::uint32_t r, std::uint32_t s) { return 1 + r * seg + s % seg; };
    const auto top = static_cast<std::uint32_t>(m.vertices.size() - 1);
    for (std::uint32_t s = 0; s < seg; ++s) {
        add_tri(m, 0, ring_at(0, s), ring_at(0, s + 1));
        for (std::uint32_t r = 0; r + 1 < inner; ++r) {
            add_tri(m, ring_at(r, s), ring_at(r + 1, s), ring_at(r + 1, s + 1));
            add_tri(m, ring_at(r, s), ring_at(r + 1, s + 1), ring_at(r, s + 1));
        }
        add_tri(m, ring_at(inner - 1, s), top, ring_at(inner - 1, s + 1));
    }
    return m;
}

// Rings of a capsule (a sphere when half_height is 0) along Y.
std::vector<glm::vec2> capsule_rings(float half_height, float radius, int caps, int body) {
    std::vector<glm::vec2> rings;
    for (int i = 0; i <= caps; ++i) { // bottom cap: latitude -90 .. 0
        double sn = 0.0;
        double cs = 1.0;
        det::sincos(-det::half_pi + det::half_pi * static_cast<double>(i) / static_cast<double>(caps), sn, cs);
        rings.emplace_back(i == 0 ? 0.0F : radius * static_cast<float>(cs),
                           -half_height + radius * static_cast<float>(sn));
    }
    for (int i = 1; i < body; ++i) {
        rings.emplace_back(radius, -half_height + 2.0F * half_height * static_cast<float>(i) / static_cast<float>(body));
    }
    for (int i = half_height > 0.0F ? 0 : 1; i <= caps; ++i) { // top cap: 0 .. 90
        double sn = 0.0;
        double cs = 1.0;
        det::sincos(det::half_pi * static_cast<double>(i) / static_cast<double>(caps), sn, cs);
        rings.emplace_back(i == caps ? 0.0F : radius * static_cast<float>(cs),
                           half_height + radius * static_cast<float>(sn));
    }
    return rings;
}

} // namespace

void measure_hull(HullMesh& m) {
    double volume = 0.0;
    double area = 0.0;
    for (std::size_t t = 0; t + 2 < m.indices.size(); t += 3) {
        const glm::vec3 a = m.vertices[m.indices[t]];
        const glm::vec3 b = m.vertices[m.indices[t + 1]];
        const glm::vec3 c = m.vertices[m.indices[t + 2]];
        volume += static_cast<double>(glm::dot(a, glm::cross(b, c))) / 6.0;
        area += 0.5 * static_cast<double>(glm::length(glm::cross(b - a, c - a)));
    }
    if (volume < 0.0) {
        for (std::size_t t = 0; t + 2 < m.indices.size(); t += 3) std::swap(m.indices[t + 1], m.indices[t + 2]);
        volume = -volume;
    }
    glm::vec3 lo(0.0F);
    glm::vec3 hi(0.0F);
    float r2 = 0.0F;
    for (std::size_t i = 0; i < m.vertices.size(); ++i) {
        const glm::vec3 v = m.vertices[i];
        lo = i == 0 ? v : glm::min(lo, v);
        hi = i == 0 ? v : glm::max(hi, v);
        r2 = std::max(r2, glm::dot(v, v));
    }
    const glm::vec3 ext = hi - lo;
    m.volume = static_cast<float>(volume);
    m.area = static_cast<float>(area);
    m.length = std::max({ext.x, ext.y, ext.z});
    m.radius = std::sqrt(r2);
}

HullMesh hull_box(glm::vec3 half, float max_edge) {
    half = glm::max(half, glm::vec3(1e-4F));
    float edge = sanitize_edge(max_edge);
    int nx = 1;
    int ny = 1;
    int nz = 1;
    for (;;) {
        nx = cells(2.0F * half.x, edge, 1, k_max_cells);
        ny = cells(2.0F * half.y, edge, 1, k_max_cells);
        nz = cells(2.0F * half.z, edge, 1, k_max_cells);
        if (4 * (nx * ny + ny * nz + nz * nx) <= static_cast<int>(k_max_hull_triangles)) break;
        edge *= 1.25F;
    }
    const glm::vec3 x(half.x, 0.0F, 0.0F);
    const glm::vec3 y(0.0F, half.y, 0.0F);
    const glm::vec3 z(0.0F, 0.0F, half.z);
    HullMesh m;
    box_face(m, x, y, z, ny, nz);  // +X: y x z = x
    box_face(m, -x, z, y, nz, ny); // -X
    box_face(m, y, z, x, nz, nx);  // +Y: z x x = y
    box_face(m, -y, x, z, nx, nz); // -Y
    box_face(m, z, x, y, nx, ny);  // +Z: x x y = z
    box_face(m, -z, y, x, ny, nx); // -Z
    measure_hull(m);
    return m;
}

HullMesh hull_capsule(float half_height, float radius, float max_edge) {
    radius = std::max(std::isfinite(radius) ? radius : 0.0F, 1e-4F);
    half_height = std::max(std::isfinite(half_height) ? half_height : 0.0F, 0.0F);
    float edge = sanitize_edge(max_edge);
    int segments = 8;
    int caps = 2;
    int body = 1;
    for (;;) {
        segments = cells(2.0F * static_cast<float>(det::pi) * radius, edge, 8, k_max_cells);
        caps = cells(0.5F * static_cast<float>(det::pi) * radius, edge, 2, 16);
        body = half_height > 0.0F ? cells(2.0F * half_height, edge, 1, k_max_cells) : 1;
        const int rings = 2 * caps + (half_height > 0.0F ? body : 0) - 1; // inner rings
        if (2 * segments * rings <= static_cast<int>(k_max_hull_triangles)) break;
        edge *= 1.25F;
    }
    const std::vector<glm::vec2> rings = capsule_rings(half_height, radius, caps, half_height > 0.0F ? body : 1);
    HullMesh m = revolve(rings, segments);
    measure_hull(m);
    // Enclose the analytic volume: the inscribed polygon loses a little.
    const double r = radius;
    const double h = half_height;
    const double want = det::pi * r * r * (2.0 * h + 4.0 / 3.0 * r);
    if (m.volume > 0.0F) {
        const double ratio = want / static_cast<double>(m.volume);
        if (half_height > 0.0F) {
            const auto s = static_cast<float>(std::sqrt(ratio)); // around the axis only
            for (glm::vec3& v : m.vertices) {
                v.x *= s;
                v.z *= s;
            }
        } else {
            const auto s = static_cast<float>(det::cbrt(ratio));
            for (glm::vec3& v : m.vertices) v *= s;
        }
        measure_hull(m);
    }
    return m;
}

HullMesh hull_sphere(float radius, float max_edge) { return hull_capsule(0.0F, radius, max_edge); }

} // namespace engine::water
