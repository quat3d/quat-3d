#include "app/biome_runtime.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <utility>
#include <vector>

#include <entt/entity/registry.hpp>

#include "engine/asset/material_asset.hpp"
#include "engine/asset/mesh_asset.hpp"
#include "engine/renderer/terrain_pass.hpp"
#include "engine/rhi/device.hpp"
#include "engine/scene/biome.hpp"
#include "engine/scene/biome_models.hpp"
#include "engine/scene/biome_blocks.hpp"
#include "engine/scene/biome_place.hpp"
#include "engine/scene/instanced_mesh.hpp"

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
                                const glm::vec3& terrain_anchor, const r::BiomeSettings& settings,
                                r::LodSlots& lod, const r::FoliageWindInput& wind,
                                const r::FoliageWindTuning& tuning) {
    arena_handle_ = {};
    wind_ = {};
    const s::Biome* biome = nullptr;
    entt::entity owner = entt::null;
    // A hidden biome (E8.4b) places nothing: it counts as absent.
    for (const auto [e, b] : registry.view<const s::Biome>(entt::exclude<s::Hidden>).each()) {
        biome = &b;
        owner = e;
        break;
    }
    if (terrain == nullptr) biome = nullptr;
    if (biome == nullptr && !pass_) return; // nothing to place, nothing placed
    if (create_failed_) return;
    const std::uint32_t capacity = settings.arena_chunks(s::k_biome_chunk_instances);
    if (!pass_) {
        auto created = r::BiomePlacePass::create(device_, allocator_, cache_, transfer_, shader_dir_);
        if (!created) {
            create_failed_ = true;
            std::fprintf(stderr, "[warn] biome placement disabled: %s\n", created.error().message.c_str());
            return;
        }
        // Created empty: set_capacity below sizes it, and retries a failed
        // allocation on later frames instead of disabling the biome.
        auto arena = r::BiomeArena::create(device_, allocator_, cache_, shader_dir_, {.capacity_chunks = 0});
        if (!arena) {
            create_failed_ = true;
            std::fprintf(stderr, "[warn] biome placement disabled: %s\n", arena.error().message.c_str());
            return;
        }
        pass_ = std::move(*created);
        arena_ = std::move(*arena);
    }
    if (auto resized = arena_->set_capacity(capacity); !resized) {
        if (resized.error().message != last_arena_error_) {
            last_arena_error_ = resized.error().message;
            std::fprintf(stderr, "[warn] biome: %s (retrying)\n", last_arena_error_.c_str());
        }
    } else if (arena_->capacity_chunks() == capacity || capacity == 0) {
        last_arena_error_.clear();
    }
    pass_->set_arena_budget(arena_->capacity_chunks());

    // The recipes as the arena draws them: the resolved models' drawable
    // parts (transparent ones need sorting: left out, with a warning).
    recipes_.clear();
    recipe_names_.clear();
    unresolved_ = 0;
    owner_ = biome != nullptr ? static_cast<std::uint32_t>(entt::to_integral(owner)) : 0xFFFFFFFFU;
    std::vector<std::uint32_t> parts;
    if (biome != nullptr) {
        const auto* models = registry.try_get<s::BiomeModels>(owner);
        for (std::size_t i = 0; i < biome->recipes.size(); ++i) {
            const s::BiomeRecipe& recipe = biome->recipes[i];
            r::BiomeArenaRecipe out;
            out.cast_shadows = recipe.cast_shadows;
            out.shadow_distance = recipe.shadow_distance;
            out.lod_bias = recipe.lod_bias;
            const s::BiomeRecipeModel* model =
                models != nullptr && i < models->recipes.size() &&
                        models->recipes[i].resolved == s::biome_model_source_hash(recipe)
                    ? &models->recipes[i]
                    : nullptr;
            if (model != nullptr) {
                out.revision = model->revision;
                bool skipped = false;
                // R14.2: the model bends as an instanced mesh's does.
                const std::vector<r::FoliageWindDraw> part_wind =
                    s::instanced_parts_wind(model->parts, tuning, recipe.wind_scale);
                for (std::size_t k = 0; k < model->parts.size(); ++k) {
                    const s::InstancedMeshPart& p = model->parts[k];
                    const engine::asset::MeshAsset* mesh = p.mesh.valid() ? &*p.mesh : nullptr;
                    const engine::asset::MaterialAsset* mat = p.material.valid() ? &*p.material : nullptr;
                    if (mesh == nullptr || !mesh->valid()) continue;
                    if (!r::biome_arena_drawable(mat)) {
                        skipped = true;
                        continue;
                    }
                    out.parts.push_back({mesh, mat, p.local, k < part_wind.size() ? part_wind[k] : r::FoliageWindDraw{}});
                }
                if (skipped && std::ranges::find(warned_transparent_, recipe.name) == warned_transparent_.end()) {
                    warned_transparent_.push_back(recipe.name);
                    std::fprintf(stderr,
                                 "[warn] biome recipe '%s': alpha-blended and transmissive parts are not drawn "
                                 "(opaque and alpha-tested ones are)\n",
                                 recipe.name.c_str());
                }
            }
            if (recipe.enabled && !recipe.gltf_path.empty() && out.parts.empty()) ++unresolved_;
            parts.push_back(static_cast<std::uint32_t>(out.parts.size()));
            recipes_.push_back(std::move(out));
            recipe_names_.push_back(recipe.name);
        }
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
    auto ok = pass_->prepare(biome, biome != nullptr ? biome_generation(*biome) : 0, camera, tiles, parts);
    if (ok) {
        ok = arena_->prepare(*pass_, recipes_, static_cast<std::uint64_t>(entt::to_integral(owner)), lod);
    }
    if (!ok) {
        if (ok.error().message != last_error_) {
            last_error_ = ok.error().message;
            std::fprintf(stderr, "[warn] biome: %s\n", last_error_.c_str());
        }
        return;
    }
    last_error_.clear();
    const engine::rhi::ResourceHandle pool = pass_->add_to_graph(graph);
    arena_handle_ = arena_->add_to_graph(graph, pool,
                                         engine::rhi::buffer_device_address(device_.handle(), pass_->instances()),
                                         pass_->instances().size());
    if (auto w = arena_->add_wind_to_graph(graph, arena_handle_, recipes_, wind); w) {
        wind_ = *w;
    } else if (w.error().message != last_error_) {
        last_error_ = w.error().message;
        std::fprintf(stderr, "[warn] biome wind: %s\n", last_error_.c_str());
    }
}

GpuPickTable BiomeRuntime::pick_table() const {
    GpuPickTable table;
    if (!arena_ || !arena_handle_.valid()) return table;
    table.object = owner_;
    table.chunk_records = s::k_biome_chunk_instances;
    table.recipe_names = recipe_names_;
    table.chunks.resize(arena_->capacity_chunks());
    for (const auto& [key, e] : arena_->entries()) {
        for (std::size_t k = 0; k < e.chunks.size(); ++k) {
            if (e.chunks[k] >= table.chunks.size()) continue;
            table.chunks[e.chunks[k]] = {true, key.job.recipe, key.job.block, key.part, static_cast<std::uint32_t>(k)};
        }
    }
    return table;
}

void BiomeRuntime::append_draws(r::InstancedDrawList& opaque, r::InstancedDrawList& shadow) const {
    if (arena_) arena_->append_draws(arena_handle_, recipes_, opaque, &shadow, wind_);
}

} // namespace quat::app
