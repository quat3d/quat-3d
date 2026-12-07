// Codec component `biome`: terrain-driven vegetation placement recipes (ROADMAP
// R14.4; engine/scene/biome.hpp). Registered by the generated
// engine_components.cpp (ROADMAP S9); see src/scene/codec/README.md.
//
// JSON: {"seed": 7, "recipes": [{"name": "pines", "gltf_path": ..., "density":
// 0.04, "min_spacing": 3, "priority": 1, "clearance": 4, "height": [400,
// 1800, 50], "slope": [0, 30, 5], ...}]}.
// A range rule is [min, max] or [min, max, soft]; null (or absent on a new
// recipe) disables it.

#include <cstdint>
#include <expected>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "engine/core/json_fields.hpp"
#include "engine/scene/biome.hpp"
#include "engine/scene/biome_place.hpp"
#include "engine/scene/component_registry.hpp"
#include "scene/component_json_internal.hpp"

namespace engine::scene::codec {

namespace {

using namespace detail;
using core::JsonFields;

json range_value(const BiomeRange& r) {
    if (!r.enabled) return nullptr;
    return json::array({r.min, r.max, r.soft});
}

// [min, max] or [min, max, soft] within [lo, hi]; null disables.
void read_rule(JsonFields& f, std::string_view key, BiomeRange& out, float lo, float hi, float max_soft) {
    f.known({key});
    const json* v = f.raw(key);
    if (v == nullptr) return;
    if (v->is_null()) {
        out.enabled = false;
        return;
    }
    BiomeRange r;
    r.enabled = true;
    const bool ok = v->is_array() && (v->size() == 2 || v->size() == 3) &&
                    JsonFields::read_float((*v)[0], r.min) && JsonFields::read_float((*v)[1], r.max) &&
                    (v->size() == 2 || JsonFields::read_float((*v)[2], r.soft)) && r.min >= lo &&
                    r.max <= hi && r.min <= r.max && r.soft >= 0.0F && r.soft <= max_soft;
    if (!ok) {
        f.fail(key, "expected [min, max] or [min, max, soft] with " + std::to_string(lo) +
                        " <= min <= max <= " + std::to_string(hi) + ", 0 <= soft <= " +
                        std::to_string(max_soft) + ", or null");
        return;
    }
    out = r;
}

// Runs `body` on the object f[key]; null disables via `off`.
template <typename Body, typename Off>
void read_object(JsonFields& f, std::string_view key, Body&& body, Off&& off) {
    f.known({key});
    const json* v = f.raw(key);
    if (v == nullptr) return;
    if (v->is_null()) {
        off();
        return;
    }
    JsonFields sub(*v, std::string(key), f.strict());
    body(sub);
    if (auto ok = sub.finish(); !ok) f.fail(key, ok.error().message);
}

json encode_recipe(const BiomeRecipe& r) {
    json out({{"name", r.name},
              {"gltf_path", asset_ref_json(r.gltf_path)},
              {"gltf_node", r.gltf_node},
              {"enabled", r.enabled},
              {"density", r.density},
              {"min_spacing", r.min_spacing},
              {"priority", r.priority},
              {"clearance", r.clearance_m},
              {"range", r.range_m},
              {"height", range_value(r.height)},
              {"slope", range_value(r.slope)},
              {"flow", range_value(r.flow)},
              {"deposition", range_value(r.deposition)},
              {"wear", range_value(r.wear)},
              {"curvature", range_value(r.curvature)},
              {"cluster", {{"scale", r.cluster.scale_m}, {"strength", r.cluster.strength}}},
              {"scale", range_json(r.scale_range)},
              {"random_yaw", r.random_yaw},
              {"align_to_normal", r.align_to_normal},
              {"base_offset", r.base_offset},
              {"wind_scale", r.wind_scale},
              {"lod_bias", r.lod_bias},
              {"shadow_distance", r.shadow_distance},
              {"cast_shadows", r.cast_shadows}});
    out["aspect"] = r.aspect.enabled ? json({{"facing", r.aspect.facing_deg},
                                             {"min_alignment", r.aspect.min_alignment},
                                             {"soft", r.aspect.soft},
                                             {"flat", r.aspect.flat_deg}})
                                     : json(nullptr);
    out["tree_line"] = r.tree_line.enabled ? json({{"altitude", r.tree_line.altitude_m},
                                                   {"falloff", r.tree_line.falloff_m},
                                                   {"warm", r.tree_line.warm_deg},
                                                   {"aspect_shift", r.tree_line.aspect_shift_m}})
                                           : json(nullptr);
    return out;
}

void decode_recipe(JsonFields& f, BiomeRecipe& r) {
    f.string("name", r.name, 64);
    asset_ref_field(f, "gltf_path", r.gltf_path, 1024, "biome.recipes.gltf_path");
    f.string("gltf_node", r.gltf_node, 256);
    f.boolean("enabled", r.enabled);
    f.number("density", r.density, 0.0F, k_max_biome_density);
    f.number("min_spacing", r.min_spacing, 0.0F, 1000.0F);
    f.integer("priority", r.priority, -1000, 1000);
    f.number("clearance", r.clearance_m, 0.0F, 1000.0F);
    f.number("range", r.range_m, 0.0F, k_max_biome_range_m);
    read_rule(f, "height", r.height, -100000.0F, 100000.0F, 10000.0F);
    read_rule(f, "slope", r.slope, 0.0F, 90.0F, 90.0F);
    read_rule(f, "flow", r.flow, 0.0F, 1.0F, 1.0F);
    read_rule(f, "deposition", r.deposition, 0.0F, 1.0F, 1.0F);
    read_rule(f, "wear", r.wear, 0.0F, 1.0F, 1.0F);
    read_rule(f, "curvature", r.curvature, 0.0F, 1.0F, 1.0F);
    read_object(
        f, "aspect",
        [&](JsonFields& a) {
            r.aspect.enabled = true;
            a.number("facing", r.aspect.facing_deg, -360.0F, 360.0F);
            a.number("min_alignment", r.aspect.min_alignment, -1.0F, 1.0F);
            a.number("soft", r.aspect.soft, 0.0F, 2.0F);
            a.number("flat", r.aspect.flat_deg, 0.0F, 45.0F);
        },
        [&] { r.aspect.enabled = false; });
    read_object(
        f, "tree_line",
        [&](JsonFields& t) {
            r.tree_line.enabled = true;
            t.number("altitude", r.tree_line.altitude_m, -100000.0F, 100000.0F);
            t.number("falloff", r.tree_line.falloff_m, 0.0F, 10000.0F);
            t.number("warm", r.tree_line.warm_deg, -360.0F, 360.0F);
            t.number("aspect_shift", r.tree_line.aspect_shift_m, -10000.0F, 10000.0F);
        },
        [&] { r.tree_line.enabled = false; });
    read_object(
        f, "cluster",
        [&](JsonFields& c) {
            c.number("scale", r.cluster.scale_m, 0.01F, 100000.0F);
            c.number("strength", r.cluster.strength, 0.0F, 1.0F);
        },
        [&] { r.cluster.strength = 0.0F; });
    read_range(f, "scale", r.scale_range, 0.001F, 1000.0F);
    f.boolean("random_yaw", r.random_yaw);
    f.number("align_to_normal", r.align_to_normal, 0.0F, 1.0F);
    f.number("base_offset", r.base_offset, -1000.0F, 1000.0F);
    f.number("wind_scale", r.wind_scale, 0.0F, 4.0F);
    f.number("lod_bias", r.lod_bias, -4.0F, 4.0F);
    f.number("shadow_distance", r.shadow_distance, 0.0F, 100000.0F);
    f.boolean("cast_shadows", r.cast_shadows);
    // The clearance reaches at most k_biome_clearance_cells of the recipe's
    // own cells (biome.hpp): say so rather than clamp it silently.
    const float reach = k_biome_clearance_cells * biome_cell_size(r);
    if (r.clearance_m > reach * 1.0001F) {
        f.fail("clearance", "at most " + std::to_string(k_biome_clearance_cells) +
                                " cells of the recipe (" + std::to_string(reach) +
                                " m at this density); lower it or the density");
    }
}

} // namespace

std::expected<void, core::Error> register_biome(ComponentRegistry& registry) {
    ComponentCodec codec{.name = "biome",
                         .summary = "Vegetation placement recipes over the terrain: models placed by height, slope, aspect, tree line and erosion fields",
                         .addable = true,
                         .writable = true,
                         .order = 1710,
                         .after = {"terrain"}};
    codec.encode = [](const entt::registry& r, entt::entity e, const EncodeOptions& /*options*/) {
        const Biome& b = r.get<Biome>(e);
        json recipes = json::array();
        for (const BiomeRecipe& recipe : b.recipes) recipes.push_back(encode_recipe(recipe));
        return json({{"seed", b.seed}, {"recipes", std::move(recipes)}});
    };
    codec.apply = [](entt::registry& r, entt::entity e, const json& v, bool strict)
        -> std::expected<void, core::Error> {
        return merge<Biome>(r, e, v, "biome", strict, [](JsonFields& f, Biome& b) {
            f.integer("seed", b.seed, 0, 0xFFFFFFFFLL);
            f.known({"recipes"});
            const json* list = f.raw("recipes");
            if (list == nullptr) return;
            if (!list->is_array() || list->size() > k_max_biome_recipes) {
                f.fail("recipes", "expected an array of at most " +
                                      std::to_string(k_max_biome_recipes) + " recipe objects");
                return;
            }
            std::vector<BiomeRecipe> recipes;
            recipes.reserve(list->size());
            for (std::size_t i = 0; i < list->size(); ++i) {
                // A recipe keeps the fields it does not mention when it is
                // already there (same index), so `recipes` can be patched.
                BiomeRecipe recipe = i < b.recipes.size() ? b.recipes[i] : BiomeRecipe{};
                JsonFields sub((*list)[i], "recipes[" + std::to_string(i) + "]", f.strict());
                decode_recipe(sub, recipe);
                if (auto ok = sub.finish(); !ok) {
                    f.fail("recipes", ok.error().message);
                    return;
                }
                recipes.push_back(std::move(recipe));
            }
            // A name keys the recipe's random stream (biome_recipe_key): two
            // recipes of one name would place on the same lattice, and
            // biome.preview could not tell them apart.
            for (std::size_t i = 0; i < recipes.size(); ++i) {
                for (std::size_t j = 0; j < i; ++j) {
                    if (!recipes[i].name.empty() && recipes[i].name == recipes[j].name) {
                        f.fail("recipes", "recipe names must be unique: \"" + recipes[i].name + "\" is recipes[" +
                                              std::to_string(j) + "] and recipes[" + std::to_string(i) + "]");
                        return;
                    }
                }
            }
            b.recipes = std::move(recipes);
        });
    };
    codec.remove = [](entt::registry& r, entt::entity e) { return r.remove<Biome>(e) > 0; };
    return registry.add(typed_codec<Biome>(std::move(codec)));
}

} // namespace engine::scene::codec
