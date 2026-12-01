#pragma once

// CPU-side mesh layout types shared by the GPU mesh asset (mesh_asset.hpp),
// the glTF loader and runtime-generated geometry (engine_geometry, ROADMAP
// R23). Graphics-API free, so it is part of the SDK header set.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>

#include <glm/glm.hpp>

namespace engine::asset {

// Interleaved vertex layout for static meshes. Mirrors the GBuffer vertex
// shader input that arrives in Phase 3.5.
struct Vertex {
    glm::vec3 position{0.0F};
    glm::vec3 normal{0.0F, 0.0F, 1.0F};
    glm::vec2 uv{0.0F};
    glm::vec4 tangent{1.0F, 0.0F, 0.0F, 1.0F}; // xyz = tangent, w = bitangent sign
};

// Per-vertex skinning influences (parallel to the vertex array), for skinned
// meshes only. `joints` indexes into the skeleton's joint array; `weights` sum
// to 1. Matches the SkinVertex layout the skinning compute shader reads.
struct SkinVertex {
    glm::uvec4 joints{0U};
    glm::vec4  weights{0.0F};
};

// One morph target's displacement of one vertex (glTF 2.0 3.7.2.2), as the
// morph compute pass reads it. A mesh stores only the non-zero ones, grouped
// by vertex (MeshAsset::morph_offsets): the pass gathers each vertex's own
// deltas, so targets that leave most of the mesh alone (a blink, a wing
// fold) cost nothing for the vertices they do not move. Tangent deltas move
// the xyz direction only (the handedness stays the base vertex's).
struct MorphDelta {
    std::uint32_t target = 0;
    glm::vec3     position{0.0F};
    glm::vec3     normal{0.0F};
    glm::vec3     tangent{0.0F};
};
static_assert(sizeof(MorphDelta) == 40, "morph.slang reads 40-byte deltas");

// Axis-aligned bounding box in mesh-local space.
struct Aabb {
    glm::vec3 min{0.0F};
    glm::vec3 max{0.0F};
};

// The box of a morphed mesh (glTF 2.0 3.7.2.2): `base` grown by each
// target's POSITION delta box scaled by its weight (a negative weight flips
// the box). Conservative: it contains p0 + sum_t w_t * dp_t for every vertex.
// Weights past `target_bounds` (or non-finite ones) are ignored.
[[nodiscard]] inline Aabb morphed_bounds(const Aabb& base, std::span<const Aabb> target_bounds,
                                         std::span<const float> weights) {
    Aabb out = base;
    const std::size_t n = target_bounds.size() < weights.size() ? target_bounds.size() : weights.size();
    for (std::size_t t = 0; t < n; ++t) {
        const float w = weights[t];
        if (!std::isfinite(w) || w == 0.0F) continue;
        const glm::vec3 a = target_bounds[t].min * w;
        const glm::vec3 b = target_bounds[t].max * w;
        out.min += glm::min(a, b);
        out.max += glm::max(a, b);
    }
    return out;
}

// One renderable primitive: a contiguous range into the shared index buffer and
// (resolved in Phase 3.4) a material slot. A glTF mesh can hold several.
struct SubMesh {
    std::uint32_t index_offset = 0;
    std::uint32_t index_count  = 0;
    std::uint32_t material     = 0;
};

// Levels of detail (ROADMAP R17.1 / R9.4.2): LOD 0 is the submeshes' own
// ranges; each coarser level gives every submesh another range of the shared
// index buffer over the same vertex buffer (cooker-simplified, see
// engine/cook/gltf_cooker.hpp `MeshCookOptions::lod_count`). Coarser levels may reference vertices
// past the ones LOD 0 uses (aggregate foliage is thinned into grown copies of
// its kept cards), so the vertex buffer holds every level's vertices.
inline constexpr std::uint32_t max_mesh_lods = 4;

struct SubMeshLod {
    std::uint32_t index_offset = 0;
    std::uint32_t index_count  = 0;
};

} // namespace engine::asset
