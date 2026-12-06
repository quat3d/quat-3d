#pragma once

// Private to engine_scene: a glTF model's static meshes as instance parts,
// shared by InstancedMesh (instanced_mesh_resolve.cpp) and biome recipes
// (biome_models.cpp).

#include <expected>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "engine/core/error.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/scene.hpp"

namespace engine::asset {
class AssetManager;
}
namespace engine::rhi {
class GpuAllocator;
struct TransferContext;
} // namespace engine::rhi

namespace engine::scene {

// glTF files instantiated during one resolve pass (several sources often
// instance the same model); asset uploads are cached by the AssetManager
// across passes anyway.
using ScratchScenes = std::map<std::string, std::expected<Scene, core::Error>>;

// The static meshes of the glTF at `gltf_path` (relative to the project
// `root`, confined under it: core::resolve_project_path), or of the subtree
// of its node named `node` (empty: the whole scene), each with its transform
// relative to that node; skinned meshes are skipped (instances do not
// animate). The file is instantiated once per `scratch`; uploads block on
// `transfer`. Errors name the path.
[[nodiscard]] std::expected<std::vector<InstancedMeshPart>, core::Error>
resolve_model_parts(ScratchScenes& scratch, const std::filesystem::path& root, const std::string& gltf_path,
                    const std::string& node, rhi::GpuAllocator& allocator, const rhi::TransferContext& transfer,
                    asset::AssetManager& assets);

} // namespace engine::scene
