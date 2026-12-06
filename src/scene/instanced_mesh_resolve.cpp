// InstancedMesh -> InstancedMeshParts resolution — see
// include/engine/scene/instanced_mesh.hpp.

#include <string>
#include <utility>
#include <vector>

#include <entt/entity/registry.hpp>

#include "engine/asset/asset_manager.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/scene/instanced_mesh.hpp"
#include "engine/scene/primitives.hpp"
#include "engine/scene/scene.hpp"
#include "model_parts.hpp"

namespace engine::scene {

std::expected<std::size_t, core::Error>
resolve_instanced_meshes(entt::registry& registry, rhi::GpuAllocator& allocator,
                         const rhi::TransferContext& transfer, asset::AssetManager& assets,
                         const std::filesystem::path& root) {
    std::vector<entt::entity> stale;
    for (auto [e, mesh] : registry.view<const InstancedMesh>().each()) {
        const auto* parts = registry.try_get<InstancedMeshParts>(e);
        if (parts == nullptr || parts->resolved != instanced_mesh_source_hash(mesh)) {
            stale.push_back(e);
        }
    }

    ScratchScenes scratch;
    std::string failures;
    const auto report = [&](const std::string& what) {
        if (failures.find(what) == std::string::npos) {
            failures += (failures.empty() ? "" : "; ") + what;
        }
    };
    for (const entt::entity e : stale) {
        const InstancedMesh& mesh = registry.get<InstancedMesh>(e);
        InstancedMeshParts parts;
        // Recorded even on failure: retrying an unchanged source every frame
        // could not succeed (the AssetManager caches failed slots too).
        parts.resolved = instanced_mesh_source_hash(mesh);
        if (mesh.gltf_path.empty()) {
            PrimitiveAssets a = load_primitive_assets(mesh.primitive, allocator, transfer, assets);
            if (!a.mesh.is_loaded()) report(a.mesh_key + " upload failed");
            if (!a.material.is_loaded()) report(a.material_key + " upload failed");
            parts.parts.push_back(
                InstancedMeshPart{std::move(a.mesh), std::move(a.material), glm::mat4(1.0F)});
        } else if (auto built = resolve_model_parts(scratch, root, mesh.gltf_path, mesh.gltf_node, allocator,
                                                    transfer, assets)) {
            parts.parts = std::move(*built);
        } else {
            report(built.error().message);
        }
        parts.bounds = instanced_parts_bounds(parts.parts);
        registry.emplace_or_replace<InstancedMeshParts>(e, std::move(parts));
    }
    if (!failures.empty()) {
        return std::unexpected(core::Error{"instanced mesh resolve: " + failures});
    }
    return stale.size();
}

} // namespace engine::scene
