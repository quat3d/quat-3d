#pragma once

// The models biome recipes place (ROADMAP R14.4): each recipe's glTF
// (`gltf_path`, `gltf_node`, as an InstancedMesh's) resolved into instance
// parts, kept in a system-managed BiomeModels component on the biome entity.
// The GPU placement draws a recipe's placements once its model has resolved
// (renderer/biome_arena.hpp); a recipe with no model, or one that failed,
// places nothing visible (biome.status reports it).

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <string>
#include <vector>

#include <entt/entity/fwd.hpp>

#include "engine/core/error.hpp"
#include "engine/scene/components.hpp"

namespace engine::asset {
class AssetManager;
}
namespace engine::rhi {
class GpuAllocator;
struct TransferContext;
} // namespace engine::rhi

namespace engine::scene {

struct BiomeRecipe;

// One recipe's model.
struct BiomeRecipeModel {
    std::vector<InstancedMeshPart> parts;    // empty: nothing to draw (see `error`)
    std::uint64_t                  resolved = 0; // biome_model_source_hash it was built from
    // Changes on every rebuild (unique within the component), so whoever
    // derived data from the parts knows to redo it.
    std::uint64_t                  revision = 0;
    std::string                    error;    // why there are no parts ("" when there are, or no model is set)
};

// System-managed, not saved: parallel to Biome::recipes.
struct BiomeModels {
    std::vector<BiomeRecipeModel> recipes;
    std::uint64_t                 next_revision = 1;
};

// Content hash of the fields a recipe's model is built from (path + node).
// Never 0.
[[nodiscard]] std::uint64_t biome_model_source_hash(const BiomeRecipe& recipe);

// True when some Biome lacks BiomeModels, or a recipe's model is missing or
// stale. Cheap (no GPU access): decides whether to open an upload context.
[[nodiscard]] bool biome_models_need_resolve(const entt::registry& registry);

// (Re)builds the stale recipe models of every Biome, as
// resolve_instanced_meshes does for InstancedMesh (the same confinement under
// `root` and scratch-scene instantiation). A recipe without a model has no
// parts and no error. Returns the number of models rebuilt; failures are
// reported after every recipe is processed, and a failed recipe keeps no
// parts until its source changes.
[[nodiscard]] std::expected<std::size_t, core::Error>
resolve_biome_models(entt::registry& registry, rhi::GpuAllocator& allocator, const rhi::TransferContext& transfer,
                     asset::AssetManager& assets, const std::filesystem::path& root);

} // namespace engine::scene
