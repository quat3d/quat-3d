// biome.preview (ROADMAP R14.4): what a biome's recipes place on the resident
// terrain tiles, from the CPU reference placement (scene/biome_place.hpp).
// The Biome component itself is edited through scene.update like any
// component; this method answers "how many, and where" so a client can tune
// recipes without rendering. See docs/remote-control.md.

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "engine/scene/biome.hpp"
#include "engine/scene/biome_place.hpp"
#include "engine/scene/scene.hpp"
#include "internal.hpp"

namespace engine::remote::world {

namespace {

// Bounds the main-thread work of one request: candidate cells plus the
// competitor cells they read (at most about 36 MB of placements).
constexpr double        k_max_preview_candidates = 1 << 20;
constexpr std::uint32_t k_max_preview_samples = 512;
constexpr float         k_max_coordinate = 1.0e7F;

bool read_xz(const Json& v, glm::vec2& out) {
    return v.is_array() && v.size() == 2 && core::JsonFields::read_float(v[0], out.x) &&
           core::JsonFields::read_float(v[1], out.y) && std::abs(out.x) <= k_max_coordinate &&
           std::abs(out.y) <= k_max_coordinate;
}

// {min: [x, z], max: [x, z]} (world, half-open), or absent for every tile.
void read_region(core::JsonFields& f, std::optional<scene::BiomeRect>& out) {
    f.known({"region"});
    const Json* v = f.raw("region");
    if (v == nullptr || v->is_null()) return;
    scene::BiomeRect rect;
    const bool ok = v->is_object() && v->size() == 2 && v->contains("min") && v->contains("max") &&
                    read_xz((*v)["min"], rect.min) && read_xz((*v)["max"], rect.max) &&
                    rect.min.x < rect.max.x && rect.min.y < rect.max.y;
    if (!ok) {
        f.fail("region", "expected {min: [x, z], max: [x, z]} in world space with min < max on both axes "
                         "(finite, within 1e7)");
        return;
    }
    out = rect;
}

// `recipe`: an index or a recipe name; absent: every recipe.
std::expected<std::optional<std::uint32_t>, RpcError> read_recipe(core::JsonFields& f, const scene::Biome& b) {
    f.known({"recipe"});
    const Json* v = f.raw("recipe");
    if (v == nullptr || v->is_null()) return std::optional<std::uint32_t>{};
    std::int64_t index = -1;
    std::string name;
    if (core::JsonFields::read_int(*v, index) && index >= 0 &&
        static_cast<std::uint64_t>(index) < b.recipes.size()) {
        return std::optional<std::uint32_t>(static_cast<std::uint32_t>(index));
    }
    if (core::JsonFields::read_string(*v, name)) {
        for (std::size_t i = 0; i < b.recipes.size(); ++i) {
            if (b.recipes[i].name == name) return std::optional<std::uint32_t>(static_cast<std::uint32_t>(i));
        }
    }
    std::string names;
    for (const scene::BiomeRecipe& r : b.recipes) names += (names.empty() ? "" : ", ") + r.name;
    return bad_params("recipe: expected an index below " + std::to_string(b.recipes.size()) +
                      " or a recipe name (" + (names.empty() ? std::string("none") : names) + ")");
}

std::expected<entt::entity, RpcError> biome_entity(core::JsonFields& f, const entt::registry& r) {
    f.known({"entity"});
    if (f.raw("entity") != nullptr) {
        auto e = required_entity(f, r, "entity");
        if (!e) return std::unexpected(e.error());
        if (!r.all_of<scene::Biome>(*e)) {
            return rpc_fail(rpc_code::not_found,
                            "entity: entity " + std::to_string(entt::to_integral(*e)) + " has no biome");
        }
        return *e;
    }
    const auto view = r.view<const scene::Biome>();
    if (view.begin() == view.end()) {
        return rpc_fail(rpc_code::not_found, "entity: no entity has a biome (add one with scene.update)");
    }
    return *view.begin();
}

Json placement_json(const scene::BiomePlacement& p) {
    return Json{{"recipe", p.recipe},
                {"position", vec3_json(p.position)},
                {"rotation", Json::array({p.rotation.x, p.rotation.y, p.rotation.z, p.rotation.w})},
                {"scale", p.scale}};
}

// {entity?, recipe?, region?, samples?=32}.
RpcResult biome_preview(Context& ctx, const Json& params) {
    if (!ctx.services.terrain_tiles) return unavailable("terrain tiles");
    const entt::registry& r = ctx.scene->registry();
    core::JsonFields f(params, "");
    auto e = biome_entity(f, r);
    if (!e) return std::unexpected(e.error());
    const scene::Biome& biome = r.get<scene::Biome>(*e);
    auto only = read_recipe(f, biome);
    if (!only) return std::unexpected(only.error());
    std::optional<scene::BiomeRect> region;
    read_region(f, region);
    std::uint32_t samples = 32;
    f.integer("samples", samples, 0, k_max_preview_samples);
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());

    const std::vector<scene::BiomeGround> tiles = ctx.services.terrain_tiles();
    const scene::BiomeRect clip = region.value_or(scene::BiomeRect{});
    const auto first = only->value_or(0U);
    const auto last = only->has_value() ? first + 1U : static_cast<std::uint32_t>(biome.recipes.size());

    double estimate = 0.0;
    double area = 0.0;
    for (const scene::BiomeGround& tile : tiles) {
        if (tile.map == nullptr) continue;
        const glm::vec2 lo = glm::max(glm::vec2(tile.origin.x, tile.origin.z), clip.min);
        const glm::vec2 hi = glm::min(glm::vec2(tile.origin.x, tile.origin.z) + glm::vec2(tile.map->tile_size_m),
                                      clip.max);
        area += static_cast<double>(std::max(hi.x - lo.x, 0.0F)) * static_cast<double>(std::max(hi.y - lo.y, 0.0F));
        // Each candidate costs one rule evaluation plus its competitor cells.
        for (std::uint32_t i = first; i < last; ++i) {
            estimate += scene::biome_candidate_estimate(biome, i, tile, clip) *
                        (1.0 + static_cast<double>(scene::biome_contest_cells(biome, i)));
        }
    }
    if (estimate > k_max_preview_candidates) {
        return bad_params("about " + std::to_string(static_cast<std::uint64_t>(estimate)) +
                          " candidate and competitor cells to evaluate, more than " +
                          std::to_string(static_cast<std::uint64_t>(k_max_preview_candidates)) +
                          ": pass a smaller region, or one recipe");
    }

    Json recipes = Json::array();
    std::vector<scene::BiomePlacement> placed;
    std::uint64_t total = 0;
    for (std::uint32_t i = first; i < last; ++i) {
        const std::size_t before = placed.size();
        std::uint64_t candidates = 0;
        std::uint64_t suppressed = 0;
        std::uint64_t pending = 0;
        for (const scene::BiomeGround& tile : tiles) {
            const scene::BiomeTileStats st = scene::biome_place_tile(biome, i, tile, placed, clip, tiles);
            candidates += st.candidates;
            suppressed += st.suppressed;
            pending += st.pending;
        }
        const std::size_t kept = placed.size() - before;
        total += kept;
        Json entry{{"index", i},
                   {"name", biome.recipes[i].name},
                   {"enabled", biome.recipes[i].enabled},
                   {"candidates", candidates},
                   {"kept", kept},
                   {"suppressed", suppressed},
                   {"pending", pending},
                   {"per_hectare", area > 0.0 ? static_cast<double>(kept) * 1.0e4 / area : 0.0}};
        recipes.push_back(std::move(entry));
    }
    // An even spread of `samples` placements across the whole result.
    Json sample_list = Json::array();
    if (samples > 0 && !placed.empty()) {
        const std::size_t step = std::max<std::size_t>(1, (placed.size() + samples - 1) / samples);
        for (std::size_t i = 0; i < placed.size() && sample_list.size() < samples; i += step) {
            sample_list.push_back(placement_json(placed[i]));
        }
    }
    Json out{{"entity", entity_json(*e)},
             {"seed", biome.seed},
             {"tiles", tiles.size()},
             {"area_m2", area},
             {"kept", total},
             {"recipes", std::move(recipes)},
             {"samples", std::move(sample_list)}};
    if (tiles.empty()) out["warning"] = "no terrain tiles are resident: nothing to place on";
    return out;
}

// {} -> the GPU placement's state.
RpcResult biome_status(Context& ctx, const Json& params) {
    if (!ctx.services.biome_status) return unavailable("GPU biome placement");
    core::JsonFields f(params, "");
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    const BiomeRuntimeStatus s = ctx.services.biome_status();
    Json out{{"active", s.active},
                {"jobs", s.jobs},
                {"placed", s.placed},
                {"dropped", s.dropped},
                {"instances", s.instances},
                {"chunks", s.chunks},
                {"budget_chunks", s.budget_chunks},
                {"chunk_instances", s.chunk_instances},
                {"counting", s.counting},
                {"writing", s.writing},
                {"arena_capacity", s.arena_capacity},
                {"arena_limit", s.arena_limit},
                {"arena_used", s.arena_used},
                {"arena_waiting", s.arena_waiting},
                {"unresolved", s.unresolved},
                {"wind_records", s.wind_records},
                {"wind_dropped", s.wind_dropped}};
    if (!s.arena_error.empty()) out["arena_error"] = s.arena_error;
    return out;
}

} // namespace

void register_biome_commands(RpcServer& server, const ContextPtr& ctx) {
    server.add_method("biome.status",
                      "The GPU biome placement around the camera: {} -> {active, jobs (resident block x recipe "
                      "jobs), placed (written), dropped (over the instance or arena budget), instances, chunks, "
                      "budget_chunks, chunk_instances, counting, writing (jobs dispatched this frame), "
                      "arena_capacity, arena_limit, arena_error? (draw records: placements x model parts; "
                      "render setting biome.arena_instances, clamped to the device's arena_limit; arena_error "
                      "when it could not be allocated, capacity 0), arena_used, arena_waiting (placed, not yet drawable), unresolved (enabled "
                      "recipes whose model has no drawable parts), wind_records (bending records whose wind was evaluated this "
                      "frame), wind_dropped (bending recipe parts left still over the per-frame wind budget)}.",
                      [ctx](const Json& p) { return biome_status(*ctx, p); });
    server.add_method("biome.preview",
                      "What a biome's recipes place on the resident terrain tiles (CPU reference): {entity? (default: "
                      "the first with a biome), recipe? (index or name), region?: {min: [x, z], max: [x, z]}, "
                      "samples?=32} -> {entity, seed, tiles, area_m2, kept, recipes: [{index, name, enabled, "
                      "candidates, kept, suppressed, pending, per_hectare}], samples: [{recipe, position, rotation, scale}], warning?}.",
                      [ctx](const Json& p) { return biome_preview(*ctx, p); });
}

} // namespace engine::remote::world
