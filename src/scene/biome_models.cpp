// Biome recipe models — see include/engine/scene/biome_models.hpp.

#include "engine/scene/biome_models.hpp"

#include <string>
#include <utility>

#include <entt/entity/registry.hpp>

#include "engine/asset/asset_manager.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/scene/biome.hpp"
#include "model_parts.hpp"

namespace engine::scene {

namespace {

std::uint64_t fnv(std::uint64_t h, const std::string& s) {
    for (const char c : s) {
        h ^= static_cast<unsigned char>(c);
        h *= 1099511628211ULL;
    }
    // A separator, so ("ab", "c") and ("a", "bc") differ.
    h ^= 0xFFU;
    return h * 1099511628211ULL;
}

bool stale(const Biome& biome, const BiomeModels* models) {
    if (models == nullptr || models->recipes.size() != biome.recipes.size()) return true;
    for (std::size_t i = 0; i < biome.recipes.size(); ++i) {
        if (models->recipes[i].resolved != biome_model_source_hash(biome.recipes[i])) return true;
    }
    return false;
}

} // namespace

std::uint64_t biome_model_source_hash(const BiomeRecipe& recipe) {
    const std::uint64_t h = fnv(fnv(1469598103934665603ULL, recipe.gltf_path), recipe.gltf_node);
    return h != 0 ? h : 1;
}

bool biome_models_need_resolve(const entt::registry& registry) {
    for (const auto [e, biome] : registry.view<const Biome>().each()) {
        if (stale(biome, registry.try_get<BiomeModels>(e))) return true;
    }
    return false;
}

std::expected<std::size_t, core::Error>
resolve_biome_models(entt::registry& registry, rhi::GpuAllocator& allocator, const rhi::TransferContext& transfer,
                     asset::AssetManager& assets, const std::filesystem::path& root) {
    std::vector<entt::entity> biomes;
    for (const auto [e, biome] : registry.view<const Biome>().each()) {
        if (stale(biome, registry.try_get<BiomeModels>(e))) biomes.push_back(e);
    }
    ScratchScenes scratch;
    std::string failures;
    std::size_t rebuilt = 0;
    for (const entt::entity e : biomes) {
        const Biome& biome = registry.get<Biome>(e);
        BiomeModels models = registry.all_of<BiomeModels>(e) ? registry.get<BiomeModels>(e) : BiomeModels{};
        models.recipes.resize(biome.recipes.size());
        for (std::size_t i = 0; i < biome.recipes.size(); ++i) {
            const BiomeRecipe& recipe = biome.recipes[i];
            BiomeRecipeModel& model = models.recipes[i];
            const std::uint64_t source = biome_model_source_hash(recipe);
            if (model.resolved == source) continue;
            // Recorded even on failure: retrying an unchanged source every
            // frame could not succeed (the AssetManager caches failed loads).
            model = BiomeRecipeModel{};
            model.resolved = source;
            model.revision = models.next_revision++;
            ++rebuilt;
            if (recipe.gltf_path.empty()) continue; // no model: places nothing visible
            auto parts = resolve_model_parts(scratch, root, recipe.gltf_path, recipe.gltf_node, allocator, transfer,
                                             assets);
            if (parts) {
                model.parts = std::move(*parts);
            } else {
                model.error = parts.error().message;
                const std::string what = "recipe '" + recipe.name + "': " + model.error;
                if (failures.find(what) == std::string::npos) failures += (failures.empty() ? "" : "; ") + what;
            }
        }
        registry.emplace_or_replace<BiomeModels>(e, std::move(models));
    }
    if (!failures.empty()) return std::unexpected(core::Error{"biome models: " + failures});
    return rebuilt;
}

} // namespace engine::scene
