#pragma once

// Private to the glTF loader (src/scene/gltf/*.cpp): helpers shared between
// its translation units. Not part of the engine's public API.
//
//   validate.cpp        structural validation of a parsed asset
//   mesh.cpp            vertex/index extraction + mesh upload
//   mesh_lod.cpp        QUAT_mesh_lod levels of detail
//   texture.cpp         image decode (PNG/JPEG via stb, KTX2) + texture upload
//   material.cpp        PBR materials
//   meshopt_decode.cpp  EXT_meshopt_compression buffer views
//   morph.cpp           morph target deltas
//   skin_animation.cpp  skeletons and animation clips
//   scene_assembly.cpp  scene graph -> ECS entities
//
// Every parse goes through parse_gltf() (gltf_io.hpp: fastgltf parse, meshopt
// decode, validate_asset()) before any extraction (glTF files are untrusted
// input).

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <entt/entity/fwd.hpp>
#include <fastgltf/core.hpp>
#include <fastgltf/math.hpp>
#include <fastgltf/types.hpp>
#include <glm/glm.hpp>

#include "engine/animation/animator.hpp"
#include "engine/animation/clip.hpp"
#include "engine/animation/skeleton.hpp"
#include "engine/asset/asset_manager.hpp"
#include "engine/asset/material_asset.hpp"
#include "engine/asset/mesh_asset.hpp"
#include "engine/core/error.hpp"

#include "clip_compression.hpp"
#include "engine/scene/gltf_loader.hpp"
#include "scene/gltf/gltf_io.hpp"


namespace engine::scene {
class Scene;
}

namespace engine::scene::gltf_detail {

[[nodiscard]] inline glm::vec3 to_glm(fastgltf::math::fvec3 v) { return {v[0], v[1], v[2]}; }
[[nodiscard]] inline glm::vec2 to_glm(fastgltf::math::fvec2 v) { return {v[0], v[1]}; }
[[nodiscard]] inline glm::vec4 to_glm(fastgltf::math::fvec4 v) {
    return {v[0], v[1], v[2], v[3]};
}

// mesh_lod.cpp — the cooker's QUAT_mesh_lod levels of detail (untrusted:
// a defect drops the mesh's levels with a warning, never fails the load).
struct LodLevelRef {
    std::size_t accessor = 0;    // index accessor (validated: unsigned scalar, count % 3 == 0)
    float       error    = 0.0F; // absolute, in POSITION units
};
struct MeshLodTable {
    // [mesh][primitive] -> levels 1..; empty when the mesh has none.
    std::vector<std::vector<std::vector<LodLevelRef>>> levels;
    [[nodiscard]] std::span<const LodLevelRef> of(std::size_t mesh, std::size_t primitive) const;
};
// The bytes fastgltf parsed (a .gltf's JSON or a whole .glb).
[[nodiscard]] std::span<const std::byte> file_bytes(const fastgltf::GltfDataBuffer& data);
// Reads QUAT_mesh_lod from `file` when `asset` (parsed from it) lists it.
[[nodiscard]] MeshLodTable read_mesh_lods(std::span<const std::byte> file,
                                          const fastgltf::Asset& asset);
// One submesh of a MeshData: its levels and where its vertices start.
struct SubmeshLodSource {
    std::span<const LodLevelRef> levels;
    std::size_t                  vertex_count = 0; // the primitive's
    std::uint32_t                base_vertex = 0;
    std::size_t                  mesh = 0; // glTF mesh, for messages
};
// Appends every level's indices (rebased) to out.indices and fills
// out.lod_count / lods / lod_error (relative to out.bounds, which must be
// set). One source per out.submeshes entry; on a bad index nothing changes.
void attach_lods(const fastgltf::Asset& asset, std::span<const SubmeshLodSource> sources,
                 MeshData& out);

// mesh.cpp
[[nodiscard]] std::expected<MeshData, core::Error>
extract(const fastgltf::Asset& asset, const MeshLodTable& lods = MeshLodTable{});
[[nodiscard]] std::expected<MeshData, core::Error>
extract_primitive(const fastgltf::Asset& asset, const fastgltf::Primitive& prim,
                  std::span<const LodLevelRef> lods = {});
[[nodiscard]] std::expected<MeshData, core::Error>
parse_and_extract(fastgltf::GltfDataBuffer& data, const std::filesystem::path& base_dir);
// The largest JOINTS_0 index any vertex of `prim` uses with a non-zero
// WEIGHTS_0 weight; nullopt when the primitive is not skinned (or no vertex
// carries weight). Zero-weight influences are ignored: they contribute
// nothing, and the skinning shader clamps their indices.
[[nodiscard]] std::optional<std::uint32_t> max_weighted_joint(const fastgltf::Asset& asset,
                                                              const fastgltf::Primitive& prim);

// morph.cpp — a triangle primitive's morph targets into `out` (whose
// vertices are already extracted): the non-zero POSITION / NORMAL / TANGENT
// deltas grouped by vertex, and each target's POSITION delta box. Fails on a
// non-finite delta (validate_asset checked the accessors).
[[nodiscard]] std::expected<void, core::Error> extract_morph_targets(const fastgltf::Asset& asset,
                                                                     const fastgltf::Primitive& prim,
                                                                     MeshData& out);

// skin_animation.cpp
[[nodiscard]] glm::mat4 node_local_matrix(const fastgltf::Node& node);
[[nodiscard]] glm::mat4 to_glm_mat4(const fastgltf::math::fmat4x4& m);
[[nodiscard]] animation::JointPose node_rest_pose(const fastgltf::Node& node);
[[nodiscard]] std::vector<animation::SkeletonAsset> extract_skeletons(const fastgltf::Asset& asset);
[[nodiscard]] std::expected<std::vector<animation::SkeletonAsset>, core::Error>
parse_and_extract_skeletons(fastgltf::GltfDataBuffer& data, const std::filesystem::path& base_dir);
// Channels it cannot play (morph-target weights, unknown paths, no target)
// are left out, with one warning on stderr naming them (`label`: the file).
[[nodiscard]] std::vector<animation::AnimClipAsset>
extract_animations(const fastgltf::Asset& asset, std::string_view label = "glTF");
[[nodiscard]] std::expected<std::vector<animation::AnimClipAsset>, core::Error>
parse_and_extract_animations(fastgltf::GltfDataBuffer& data, const std::filesystem::path& base_dir);

// texture.cpp — decodes every image a material samples (in parallel, all
// together within limits.max_total_decoded_bytes), with KTX2 images
// transcoded for `caps`. Images only referenced as a KHR_texture_basisu
// fallback are left empty. `extras` (parse_gltf's) marks the parallax height
// maps single-channel, as the cooker does (image_usages).
[[nodiscard]] std::expected<std::vector<TextureData>, core::Error>
extract_textures(const fastgltf::Asset& asset, const rhi::TextureCaps& caps = {},
                 const asset::TextureLimits& limits = {}, const GltfExtras* extras = nullptr);

// material.cpp
[[nodiscard]] std::expected<std::vector<TextureData>, core::Error>
parse_and_extract_textures(fastgltf::GltfDataBuffer& data, const std::filesystem::path& base_dir);
// With `extras` (parse_gltf's), a material's quat_seasonal block makes it
// seasonal (R25.2, engine/asset/material_season.hpp); a malformed block is
// reported on stderr and ignored.
[[nodiscard]] std::vector<MaterialData> extract_materials(const fastgltf::Asset& asset,
                                                          const GltfExtras* extras = nullptr);
[[nodiscard]] std::expected<std::vector<MaterialData>, core::Error>
parse_and_extract_materials(fastgltf::GltfDataBuffer& data, const std::filesystem::path& base_dir);

// scene_assembly.cpp — every skinned node's mesh may only weight joints its
// skin has: JOINTS_0 indexes the skin's joint matrices on the GPU, so an index
// past the skin's joint count is an out-of-bounds read in the skinning pass.
// Only known per node (a mesh is skinned by whichever node instances it).
[[nodiscard]] std::expected<void, core::Error> validate_skin_bindings(const fastgltf::Asset& a);

// One uploaded triangle primitive of a glTF mesh: a MeshAsset (single
// submesh) and its material, with the cache keys MeshSource records.
struct PrimRef {
    asset::AssetHandle<asset::MeshAsset>     mesh;
    asset::AssetHandle<asset::MaterialAsset> material;
    std::string                              mesh_key;
    std::string                              material_key;
};
using MeshPrims = std::vector<std::vector<PrimRef>>; // [glTF mesh][triangle primitive]

// model_build.cpp — skeletons, clips (ACL-compressed on first load) and the
// entity hierarchy, over primitives already uploaded (no GPU work; handles
// may be empty). `key_prefix` namespaces the AssetManager cache keys.
[[nodiscard]] std::expected<std::vector<entt::entity>, core::Error>
build_model(const fastgltf::Asset& a, const std::string& key_prefix, asset::AssetManager& assets,
            Scene& scene, const MeshPrims& mesh_prims);

// scene_assembly.cpp — build ECS entities from a parsed asset. `key_prefix`
// namespaces the AssetManager cache keys (two files' meshes don't collide).
[[nodiscard]] std::expected<std::vector<entt::entity>, core::Error>
assemble_scene(const fastgltf::Asset& a, const std::string& key_prefix,
               rhi::GpuAllocator& allocator, const rhi::TransferContext& transfer,
               asset::AssetManager& assets, Scene& scene, const GltfExtras* extras = nullptr,
               const MeshLodTable& lods = MeshLodTable{});

} // namespace engine::scene::gltf_detail
