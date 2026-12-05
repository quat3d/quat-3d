#include "app/biome_runtime.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <utility>
#include <vector>

#include <entt/entity/registry.hpp>

#include "engine/renderer/terrain_pass.hpp"
#include "engine/scene/biome.hpp"
#include "engine/scene/biome_blocks.hpp"
#include "engine/scene/biome_place.hpp"

namespace quat::app {

namespace {

namespace s = engine::scene;
namespace r = engine::renderer;

std::uint64_t fnv(std::uint64_t h, const void* data, std::size_t bytes) {
    const auto* p = static_cast<const unsigned char*>(data);
    for (std::size_t i = 0; i < bytes; ++i) {
        h ^= p[i];
        h *= 1099511628211ULL;
    }
    return h;
}

} // namespace

std::uint64_t biome_generation(const s::Biome& biome) {
    std::uint64_t h = fnv(1469598103934665603ULL, &biome.seed, sizeof biome.seed);
    for (std::uint32_t i = 0; i < biome.recipes.size(); ++i) {
        const s::BiomeRecipeConstants c = s::biome_recipe_constants(biome.recipes[i], i);
        h = fnv(h, &c, sizeof c);
        h = fnv(h, &biome.recipes[i].range_m, sizeof(float));
    }
    const auto count = static_cast<std::uint64_t>(biome.recipes.size());
    return fnv(h, &count, sizeof count);
}

BiomeRuntime::BiomeRuntime(const engine::rhi::Device& device, engine::rhi::GpuAllocator& allocator,
                           engine::rhi::PipelineCache& cache, const engine::rhi::TransferContext& transfer,
                           std::string shader_dir)
    : device_(device), allocator_(allocator), cache_(cache), transfer_(transfer), shader_dir_(std::move(shader_dir)) {}

void BiomeRuntime::add_to_graph(engine::rhi::RenderGraph& graph, const entt::registry& registry,
                                const glm::vec3& camera, const r::TerrainPass* terrain,
                                const glm::vec3& terrain_anchor) {
    const s::Biome* biome = nullptr;
    for (const auto [e, b] : registry.view<const s::Biome>().each()) {
        biome = &b;
        break;
    }
    if (terrain == nullptr) biome = nullptr;
    if (biome == nullptr && !pass_) return; // nothing to place, nothing placed
    if (create_failed_) return;
    if (!pass_) {
        auto created = r::BiomePlacePass::create(device_, allocator_, cache_, transfer_, shader_dir_);
        if (!created) {
            create_failed_ = true;
            std::fprintf(stderr, "[warn] biome placement disabled: %s\n", created.error().message.c_str());
            return;
        }
        pass_ = std::move(*created);
    }
    std::vector<r::BiomePlaceTile> tiles;
    if (biome != nullptr) {
        // Every tile a resident block can read: the longest range, its
        // hysteresis band, a block and the competition reach.
        float range = 0.0F;
        for (const s::BiomeRecipe& recipe : biome->recipes) range = std::max(range, recipe.range_m);
        const float radius = range + s::k_biome_block_hysteresis_m + s::k_biome_block_m + s::biome_reach(*biome);
        for (const r::TerrainHeightTile& t : terrain->height_tiles(glm::vec2(camera.x, camera.z), radius,
                                                                    terrain_anchor, r::biome_place_max_tiles)) {
            r::BiomePlaceTile tile;
            tile.heights = t.view;
            tile.fields = t.fields;
            tile.origin = glm::vec3(t.origin_xz.x, t.base_y, t.origin_xz.y);
            tile.size_m = t.size_m;
            tile.resolution = t.resolution;
            tile.revision = t.revision;
            tiles.push_back(tile);
        }
    }
    auto ok = pass_->prepare(biome, biome != nullptr ? biome_generation(*biome) : 0, camera, tiles);
    if (!ok) {
        if (ok.error().message != last_error_) {
            last_error_ = ok.error().message;
            std::fprintf(stderr, "[warn] biome: %s\n", last_error_.c_str());
        }
        return;
    }
    last_error_.clear();
    pass_->add_to_graph(graph);
}

} // namespace quat::app
