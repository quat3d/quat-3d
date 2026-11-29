#pragma once

// Synthetic glTF sources for the cooker's level-of-detail tests
// (tests/scene/gltf_cook_lod*_test.cpp): a smooth connected surface, a canopy
// of disconnected leaf cards, and a writer for .gltf + .bin.

#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <sstream>
#include <vector>

#include <glm/glm.hpp>

#include "engine/scene/gltf_loader.hpp"

namespace quat::test {

struct LodGeometry {
    std::vector<float>         positions; // xyz
    std::vector<float>         normals;   // xyz
    std::vector<float>         uvs;       // uv
    std::vector<std::uint32_t> indices;
};

[[nodiscard]] inline float hill_height(float x, float z) {
    return 2.0F * std::exp(-(x * x + z * z) / 20.0F);
}

// A smooth n x n vertex height field, 16 m across (one connected surface).
[[nodiscard]] inline LodGeometry hill(int n = 64) {
    LodGeometry g;
    for (int j = 0; j < n; ++j) {
        for (int i = 0; i < n; ++i) {
            const float x = static_cast<float>(i) / static_cast<float>(n - 1) * 16.0F - 8.0F;
            const float z = static_cast<float>(j) / static_cast<float>(n - 1) * 16.0F - 8.0F;
            const float y = hill_height(x, z);
            const float dydx = -y * x / 10.0F;
            const float dydz = -y * z / 10.0F;
            const glm::vec3 nrm = glm::normalize(glm::vec3(-dydx, 1.0F, -dydz));
            g.positions.insert(g.positions.end(), {x, y, z});
            g.normals.insert(g.normals.end(), {nrm.x, nrm.y, nrm.z});
            g.uvs.insert(g.uvs.end(), {static_cast<float>(i) / static_cast<float>(n - 1),
                                       static_cast<float>(j) / static_cast<float>(n - 1)});
        }
    }
    for (int j = 0; j + 1 < n; ++j) {
        for (int i = 0; i + 1 < n; ++i) {
            const auto v = static_cast<std::uint32_t>(j * n + i);
            const auto row = static_cast<std::uint32_t>(n);
            g.indices.insert(g.indices.end(), {v, v + row, v + 1, v + 1, v + row, v + row + 1});
        }
    }
    return g;
}

// `cards` separate 6 cm leaf cards (two triangles each) filling a 4 m cube.
[[nodiscard]] inline LodGeometry leaves(int cards = 4096) {
    LodGeometry g;
    std::uint32_t state = 12345U;
    const auto rnd = [&] {
        state = state * 1664525U + 1013904223U;
        return static_cast<float>(state >> 8) / static_cast<float>(1U << 24);
    };
    for (int k = 0; k < cards; ++k) {
        const glm::vec3 c(rnd() * 4.0F - 2.0F, rnd() * 4.0F, rnd() * 4.0F - 2.0F);
        const auto base = static_cast<std::uint32_t>(g.positions.size() / 3);
        const float corners[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
        for (const auto& q : corners) {
            g.positions.insert(g.positions.end(), {c.x + q[0] * 0.03F, c.y + q[1] * 0.03F, c.z});
            g.normals.insert(g.normals.end(), {0.0F, 0.0F, 1.0F});
            g.uvs.insert(g.uvs.end(), {q[0] * 0.5F + 0.5F, q[1] * 0.5F + 0.5F});
        }
        g.indices.insert(g.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
    }
    return g;
}

// One mesh (one primitive, its own material of `alpha_mode`) per geometry, all
// on one node each, as `dir`/model.gltf + model.bin.
inline std::filesystem::path write_gltf(const std::filesystem::path& dir,
                                        std::initializer_list<const LodGeometry*> parts,
                                        const char* alpha_mode) {
    std::vector<std::uint8_t> bin;
    const auto append = [&](const void* data, std::size_t bytes) {
        const std::size_t at = bin.size();
        bin.resize(at + bytes);
        std::memcpy(bin.data() + at, data, bytes);
        return at;
    };
    std::ostringstream meshes, nodes, views, accessors, scene_nodes;
    std::size_t m = 0;
    for (const LodGeometry* g : parts) {
        const char* sep = m == 0 ? "" : ",";
        const std::size_t vc = g->positions.size() / 3;
        const std::size_t p_at = append(g->positions.data(), g->positions.size() * 4);
        const std::size_t n_at = append(g->normals.data(), g->normals.size() * 4);
        const std::size_t u_at = append(g->uvs.data(), g->uvs.size() * 4);
        const std::size_t i_at = append(g->indices.data(), g->indices.size() * 4);
        glm::vec3 lo(1e9F), hi(-1e9F);
        for (std::size_t i = 0; i < g->positions.size(); i += 3) {
            const glm::vec3 p(g->positions[i], g->positions[i + 1], g->positions[i + 2]);
            lo = glm::min(lo, p);
            hi = glm::max(hi, p);
        }
        const std::size_t a = m * 4;
        meshes << sep << R"({"primitives":[{"attributes":{"POSITION":)" << a << R"(,"NORMAL":)"
               << a + 1 << R"(,"TEXCOORD_0":)" << a + 2 << R"(},"indices":)" << a + 3
               << R"(,"material":0}]})";
        nodes << sep << R"({"mesh":)" << m << "}";
        scene_nodes << sep << m;
        views << sep << R"({"buffer":0,"byteOffset":)" << p_at << R"(,"byteLength":)"
              << g->positions.size() * 4 << R"(},{"buffer":0,"byteOffset":)" << n_at
              << R"(,"byteLength":)" << g->normals.size() * 4 << R"(},{"buffer":0,"byteOffset":)"
              << u_at << R"(,"byteLength":)" << g->uvs.size() * 4
              << R"(},{"buffer":0,"byteOffset":)" << i_at << R"(,"byteLength":)"
              << g->indices.size() * 4 << "}";
        accessors << sep << R"({"bufferView":)" << a << R"(,"componentType":5126,"count":)" << vc
                  << R"(,"type":"VEC3","min":[)" << lo.x << "," << lo.y << "," << lo.z
                  << "],\"max\":[" << hi.x << "," << hi.y << "," << hi.z << "]},"
                  << R"({"bufferView":)" << a + 1 << R"(,"componentType":5126,"count":)" << vc
                  << R"(,"type":"VEC3"},)"
                  << R"({"bufferView":)" << a + 2 << R"(,"componentType":5126,"count":)" << vc
                  << R"(,"type":"VEC2"},)"
                  << R"({"bufferView":)" << a + 3 << R"(,"componentType":5125,"count":)"
                  << g->indices.size() << R"(,"type":"SCALAR"})";
        ++m;
    }
    {
        std::ofstream f(dir / "model.bin", std::ios::binary);
        f.write(reinterpret_cast<const char*>(bin.data()), static_cast<std::streamsize>(bin.size()));
    }
    std::ostringstream j;
    j << R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[)" << scene_nodes.str()
      << R"(]}],"nodes":[)" << nodes.str() << R"(],"meshes":[)" << meshes.str() << "],"
      << R"("materials":[{"alphaMode":")" << alpha_mode << R"("}],)"
      << R"("buffers":[{"uri":"model.bin","byteLength":)" << bin.size() << "}],"
      << R"("bufferViews":[)" << views.str() << R"(],"accessors":[)" << accessors.str() << "]}";
    const std::filesystem::path path = dir / "model.gltf";
    std::ofstream(path) << j.str();
    return path;
}

inline std::filesystem::path write_gltf(const std::filesystem::path& dir, const LodGeometry& g,
                                        const char* alpha_mode) {
    return write_gltf(dir, {&g}, alpha_mode);
}

// Sum of the triangle areas of indices [offset, offset + count).
[[nodiscard]] inline double total_area(const engine::scene::MeshData& m, std::size_t offset,
                                       std::size_t count) {
    double area = 0.0;
    for (std::size_t t = offset; t + 2 < offset + count; t += 3) {
        const glm::vec3 a = m.vertices[m.indices[t]].position;
        const glm::vec3 b = m.vertices[m.indices[t + 1]].position;
        const glm::vec3 c = m.vertices[m.indices[t + 2]].position;
        area += 0.5 * static_cast<double>(glm::length(glm::cross(b - a, c - a)));
    }
    return area;
}

[[nodiscard]] inline double total_area(const engine::scene::MeshData& m) {
    return total_area(m, 0, m.indices.size());
}

} // namespace quat::test
