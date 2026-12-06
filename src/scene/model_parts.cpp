// resolve_model_parts — see model_parts.hpp.

#include "model_parts.hpp"

#include <utility>

#include <entt/entity/registry.hpp>

#include "engine/asset/asset_manager.hpp"
#include "engine/core/path_confine.hpp"
#include "engine/core/utf8_path.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/scene/gltf_loader.hpp"
#include "engine/scene/scene.hpp"

namespace engine::scene {

namespace {

[[nodiscard]] std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{std::move(what)});
}

[[nodiscard]] const std::expected<Scene, core::Error>&
scratch_for(ScratchScenes& cache, const std::filesystem::path& path,
            const std::filesystem::path& root, rhi::GpuAllocator& allocator,
            const rhi::TransferContext& transfer, asset::AssetManager& assets) {
    const std::string key = core::path_to_utf8(path);
    if (auto it = cache.find(key); it != cache.end()) return it->second;
    Scene scratch;
    auto roots = GltfLoader::instantiate(path, core::path_to_generic_utf8(path), root, allocator,
                                         transfer, assets, scratch);
    if (!roots) return cache.emplace(key, std::unexpected(roots.error())).first->second;
    transform_system(scratch.registry());
    return cache.emplace(key, std::move(scratch)).first->second;
}

// The static meshes of `scene` (or of the subtree rooted at the node named
// `node`), relative to that node.
[[nodiscard]] std::expected<std::vector<InstancedMeshPart>, core::Error>
gltf_parts(const Scene& scene, const std::string& node) {
    const entt::registry& r = scene.registry();
    glm::mat4 frame(1.0F);
    std::vector<entt::entity> subset;
    if (node.empty()) {
        for (const entt::entity e : r.view<const MeshRenderer>()) subset.push_back(e);
    } else {
        entt::entity root = entt::null;
        for (auto [e, name] : r.view<const Name>().each()) {
            if (name.value == node) {
                root = e;
                break;
            }
        }
        if (root == entt::null) return fail("no node named '" + node + "'");
        if (const auto* t = r.try_get<Transform>(root)) frame = glm::inverse(t->world);
        // Iterative walk; the loader builds an acyclic hierarchy, the bound
        // guards against a corrupt one regardless.
        std::vector<entt::entity> stack{root};
        constexpr std::size_t k_max_nodes = 1'000'000;
        while (!stack.empty() && subset.size() < k_max_nodes) {
            const entt::entity e = stack.back();
            stack.pop_back();
            subset.push_back(e);
            if (const auto* kids = r.try_get<Children>(e)) {
                for (const entt::entity c : kids->entities) {
                    if (r.valid(c)) stack.push_back(c);
                }
            }
        }
    }

    std::vector<InstancedMeshPart> parts;
    for (const entt::entity e : subset) {
        const auto* mr = r.try_get<MeshRenderer>(e);
        const auto* t = r.try_get<Transform>(e);
        if (mr == nullptr || t == nullptr || !mr->mesh.valid()) continue;
        if (r.all_of<SkinnedMesh>(e) || mr->mesh->skinned()) continue; // instances do not animate
        parts.push_back(InstancedMeshPart{mr->mesh, mr->material, frame * t->world});
    }
    if (parts.empty()) {
        return fail(node.empty() ? std::string("no static meshes")
                                 : "no static meshes under node '" + node + "'");
    }
    return parts;
}

} // namespace

std::expected<std::vector<InstancedMeshPart>, core::Error>
resolve_model_parts(ScratchScenes& scratch, const std::filesystem::path& root, const std::string& gltf_path,
                    const std::string& node, rhi::GpuAllocator& allocator, const rhi::TransferContext& transfer,
                    asset::AssetManager& assets) {
    if (root.empty()) return fail("'" + gltf_path + "': no project root to resolve it against");
    auto file = core::resolve_project_path(root, gltf_path);
    // The codecs refuse `..` and absolute paths; this also catches a symlink
    // in the project that points out of it (#363).
    if (!file) return fail("'" + gltf_path + "': " + file.error().message);
    const auto& scene = scratch_for(scratch, file->absolute, root, allocator, transfer, assets);
    if (!scene) return fail("'" + gltf_path + "': " + scene.error().message);
    auto parts = gltf_parts(*scene, node);
    if (!parts) return fail("'" + gltf_path + "': " + parts.error().message);
    return parts;
}

} // namespace engine::scene
