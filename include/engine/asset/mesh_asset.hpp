#pragma once

// MeshAsset — a GPU-resident static mesh (Phase 3, Slice 3.2).
//
// One interleaved, device-local vertex buffer plus a uint32 index buffer shared
// across submeshes. Move-only because it owns GpuBuffers; a default-constructed
// MeshAsset is the empty fallback returned for an unloaded handle.

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include <vulkan/vulkan.h>

#include "engine/asset/mesh_types.hpp"
#include "engine/core/generation.hpp"
#include "engine/rhi/gpu_allocator.hpp"

namespace engine::asset {

struct MeshAsset {
    // Identifies this content: every MeshAsset gets a new one when constructed
    // (a moved one keeps it), so caches keyed on it (the GI voxel scene's
    // change tracking) tell a re-created mesh from the old one even where the
    // allocator reuses its address.
    std::uint64_t  generation = core::next_generation();
    rhi::GpuBuffer vertex_buffer;
    rhi::GpuBuffer index_buffer;
    // Skinned meshes only: per-vertex joints/weights (SkinVertex), parallel to the
    // vertex buffer. The skinning compute pass reads vertex_buffer + skin_buffer.
    rhi::GpuBuffer skin_buffer;
    // Device addresses of vertex_buffer / index_buffer for compute readers
    // (R15.1's GI voxeliser); 0 when the buffers were created without
    // mesh_compute_usage (set_mesh_addresses fills them).
    VkDeviceAddress vertex_address = 0;
    VkDeviceAddress index_address  = 0;
    // Morph targets (glTF 2.0 3.7.2.2): `morph_target_count` targets, their
    // non-zero vertex deltas grouped by vertex. Vertex v's deltas are
    // morph_deltas[morph_offsets[v] .. morph_offsets[v + 1]) (vertex_count + 1
    // offsets). The morph compute pass reads both through device addresses.
    rhi::GpuBuffer      morph_offsets;
    rhi::GpuBuffer      morph_deltas;
    std::uint32_t       morph_target_count = 0;
    std::uint32_t       morph_delta_count = 0;
    // Per target, the box of its POSITION deltas: a weighted sum of them
    // bounds the morphed mesh (morphed_bounds).
    std::vector<Aabb>   morph_target_bounds;
    std::uint32_t  vertex_count = 0;
    std::uint32_t  index_count  = 0;
    Aabb           bounds{};
    std::vector<SubMesh> submeshes;
    // Levels of detail (see max_mesh_lods): `lod_count` levels in all, LOD 0
    // included; `lods` holds levels 1.. level-major,
    // lods[(lod - 1) * submeshes.size() + submesh]. `lod_error[l]` is level
    // l's simplification error relative to the mesh's extent (0 for LOD 0).
    std::uint32_t                      lod_count = 1;
    std::vector<SubMeshLod>            lods;
    std::array<float, max_mesh_lods>   lod_error{};

    // Index buffer is always VK_INDEX_TYPE_UINT32 (the loader widens narrower
    // glTF index types on upload).
    static constexpr VkIndexType index_type = VK_INDEX_TYPE_UINT32;

    [[nodiscard]] bool valid() const noexcept {
        return index_count > 0 && index_buffer.handle() != VK_NULL_HANDLE;
    }
    [[nodiscard]] bool skinned() const noexcept {
        return skin_buffer.handle() != VK_NULL_HANDLE;
    }
    [[nodiscard]] bool morphed() const noexcept {
        return morph_target_count > 0 && morph_deltas.handle() != VK_NULL_HANDLE;
    }

    // The index range of `submesh` at level `lod` (clamped to the coarsest
    // level the mesh has).
    [[nodiscard]] SubMeshLod lod_range(std::uint32_t lod, std::size_t submesh) const noexcept {
        if (submesh >= submeshes.size()) return {};
        const std::uint32_t l = lod < lod_count ? lod : lod_count - 1;
        const std::size_t   at = std::size_t{l - 1} * submeshes.size() + submesh;
        if (l == 0 || at >= lods.size()) {
            return {submeshes[submesh].index_offset, submeshes[submesh].index_count};
        }
        return lods[at];
    }
};

// Usage mesh vertex / index buffers get on top of their vertex / index use,
// so compute passes can read them by device address (R15.1).
inline constexpr VkBufferUsageFlags mesh_compute_usage =
    VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;

// Fills `mesh`'s vertex_address / index_address; its buffers must have been
// created with mesh_compute_usage.
inline void set_mesh_addresses(MeshAsset& mesh, VkDevice device) {
    mesh.vertex_address = rhi::buffer_device_address(device, mesh.vertex_buffer);
    mesh.index_address = rhi::buffer_device_address(device, mesh.index_buffer);
}

} // namespace engine::asset
