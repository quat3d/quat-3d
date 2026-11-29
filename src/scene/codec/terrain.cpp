// Codec component `terrain`: Procedural terrain tile / streamed world.
// Registered by the generated engine_components.cpp (ROADMAP S9); see
// include/engine/scene/component_registry.hpp and src/scene/codec/README.md.

#include <expected>
#include <string>
#include <string_view>
#include <utility>

#include "engine/core/json_fields.hpp"
#include "engine/scene/component_registry.hpp"
#include "engine/scene/components.hpp"
#include "engine/terrain/budget.hpp"
#include "engine/terrain/cdlod.hpp"
#include "engine/terrain/talus_relax.hpp"
#include "scene/component_json_internal.hpp"

namespace engine::scene::codec {

namespace {

using namespace detail;
using core::EnumName;
using core::JsonFields;

constexpr EnumName<terrain::ErosionModel> k_erosion_models[] = {
    {"droplets", terrain::ErosionModel::droplets}, {"grid", terrain::ErosionModel::grid}};
constexpr EnumName<terrain::Synthesis> k_syntheses[] = {
    {"classic", terrain::Synthesis::classic}, {"vista", terrain::Synthesis::vista}};

// Vista synthesis fields (R27.1); written only for vista terrains.
json encode_vista(const terrain::TerrainParams& p) {
    const terrain::VistaParams& v = p.vista;
    return json({{"relief", v.relief_m},
                 {"ridge_sharpness", v.ridge_sharpness},
                 {"detail", v.detail},
                 {"gullies", v.gullies},
                 {"world_seed", v.world_seed},
                 {"world_size", v.world_size_m},
                 {"world_resolution", v.world_resolution},
                 {"uplift", v.uplift},
                 {"stream_power_steps", v.stream_power_steps},
                 {"stream_power_k", v.stream_power_k}});
}

void apply_vista(JsonFields& f, terrain::VistaParams& v) {
    f.number("relief", v.relief_m, 1.0F, terrain::max_relief_m);
    f.number("ridge_sharpness", v.ridge_sharpness, 0.0F, 1.0F);
    f.number("detail", v.detail, 0.0F, 0.5F);
    f.number("gullies", v.gullies, 0.0F, 2.0F);
    f.integer("world_seed", v.world_seed, 0, 0xFFFFFFFFLL);
    f.number("world_size", v.world_size_m, terrain::min_world_size_m, terrain::max_world_size_m);
    f.integer("world_resolution", v.world_resolution, terrain::min_world_resolution,
              terrain::max_world_resolution);
    if (v.world_resolution % 2 == 0) {
        f.fail("world_resolution", "must be odd (the world map has a centre texel), e.g. 513");
    }
    f.number("uplift", v.uplift, 0.0F, 4.0F);
    f.integer("stream_power_steps", v.stream_power_steps, 0, terrain::max_stream_power_steps);
    f.number("stream_power_k", v.stream_power_k, 0.05F, 8.0F);
    // Each field is bounded above; the world pass's cost is their product.
    if (!terrain::world_pass_within_limits(v)) {
        const std::uint64_t cost =
            static_cast<std::uint64_t>(v.world_resolution) * v.world_resolution * v.stream_power_steps;
        f.fail(f.has("world_resolution") && !f.has("stream_power_steps") ? "world_resolution"
                                                                          : "stream_power_steps",
               "the world pass costs world_resolution^2 x stream_power_steps = " +
                   std::to_string(cost) + "; the limit is " +
                   std::to_string(terrain::max_world_texel_steps) + ". At world_resolution " +
                   std::to_string(v.world_resolution) + " use stream_power_steps <= " +
                   std::to_string(terrain::max_stream_power_steps_at(v.world_resolution)) +
                   " (or a smaller world_resolution)");
    }
}

} // namespace

std::expected<void, core::Error> register_terrain(ComponentRegistry& registry) {
    ComponentCodec codec{.name = "terrain",
                         .summary = "Procedural terrain tile / streamed world",
                         .addable = true,
                         .writable = true,
                         .order = 1700};
    codec.encode = [](const entt::registry& r, entt::entity e, const EncodeOptions& /*options*/) {
        const Terrain& t = r.get<Terrain>(e);
        json out({{"seed", t.params.seed},
                     {"resolution", t.params.resolution},
                     {"tile_size", t.params.tile_size_m},
                     {"height", t.params.height_m},
                     {"octaves", t.params.octaves},
                     {"frequency", t.params.base_frequency},
                     {"gain", t.params.gain},
                     {"warp", t.params.warp_strength},
                     {"erosion", enum_name(k_erosion_models, t.params.erosion_model)},
                     {"droplets", t.params.erosion_droplets},
                     {"erosion_steps", t.params.grid.iterations},
                     {"erosion_relax", t.params.grid.relax_cycles},
                     {"erosion_talus", t.params.grid.talus},
                     {"erosion_rain", t.params.grid.rain},
                     {"erosion_capacity", t.params.grid.capacity},
                     {"erosion_rate", t.params.grid.erode_rate},
                     {"erosion_thermal", t.params.grid.thermal_rate},
                     {"snowline", t.snowline_m},
                     {"material", encode_terrain_material(t.material)},
                     {"streaming", t.streaming},
                     {"stream_radius", t.stream_radius},
                     {"gpu", t.gpu_generate},
                     {"far_field", t.lod.far_field},
                     {"far_levels", t.far_levels},
                     {"view_distance", t.lod.view_distance_m},
                     {"lod_distance_ratio", t.lod.lod_distance_ratio},
                     {"lod_morph_start", t.lod.morph_start}});
        out["synthesis"] = enum_name(k_syntheses, t.params.synthesis);
        if (t.params.synthesis == terrain::Synthesis::vista) out.update(encode_vista(t.params));
        return out;
    };
    codec.apply = [](entt::registry& r, entt::entity e, const json& v, bool strict)
        -> std::expected<void, core::Error> {
        constexpr std::string_view name = "terrain";
        return merge<Terrain>(r, e, v, name, strict, [](JsonFields& f, Terrain& t) {
            terrain::TerrainParams& p = t.params;
            const terrain::TerrainParams before = p;
            f.integer("seed", p.seed, 0, 0xFFFFFFFFLL);
            f.integer("resolution", p.resolution, 17, 8193);
            f.number("tile_size", p.tile_size_m, 1.0F, 100000.0F);
            f.number("height", p.height_m, 0.0F, 100000.0F);
            f.integer("octaves", p.octaves, 1, 16);
            f.number("frequency", p.base_frequency, 0.05F, 64.0F);
            f.number("gain", p.gain, 0.1F, 0.9F);
            f.number("warp", p.warp_strength, 0.0F, 4.0F);
            f.enumeration("erosion", p.erosion_model, k_erosion_models);
            f.integer("droplets", p.erosion_droplets, 0, 50'000'000);
            f.integer("erosion_steps", p.grid.iterations, 0, terrain::max_grid_erosion_steps);
            f.integer("erosion_relax", p.grid.relax_cycles, 0, terrain::max_talus_relax_cycles);
            f.number("erosion_talus", p.grid.talus, 0.05F, 4.0F);
            f.number("erosion_rain", p.grid.rain, 0.0F, 1.0F);
            f.number("erosion_capacity", p.grid.capacity, 0.0F, 20.0F);
            f.number("erosion_rate", p.grid.erode_rate, 0.0F, 10.0F);
            f.number("erosion_thermal", p.grid.thermal_rate, 0.0F, 1.0F);
            f.number("snowline", t.snowline_m);
            decode_terrain_material(f, "material", t.material);
            f.boolean("streaming", t.streaming);
            f.integer("stream_radius", t.stream_radius, 0, 8);
            f.boolean("gpu", t.gpu_generate);
            f.enumeration("synthesis", p.synthesis, k_syntheses);
            apply_vista(f, p.vista);
            // R27.2 far-field LOD: rendering only, never a regeneration.
            f.boolean("far_field", t.lod.far_field);
            f.integer("far_levels", t.far_levels, 0, 4);
            f.number("view_distance", t.lod.view_distance_m, 1000.0F, 150'000.0F);
            f.number("lod_morph_start", t.lod.morph_start, 0.3F, 0.9F);
            f.number("lod_distance_ratio", t.lod.lod_distance_ratio,
                     terrain::cdlod_min_distance_ratio(t.lod.morph_start), 32.0F);
            // Grid erosion's cost grows with resolution² x steps and has no
            // droplet-style cap on its own: bound it (audit D3).
            if (!terrain::grid_erosion_within_limits(p)) {
                f.fail(f.has("erosion_steps") ? "erosion_steps" : "resolution",
                       "grid erosion is limited to resolution " +
                           std::to_string(terrain::max_grid_erosion_resolution) +
                           " and resolution^2 x erosion_steps <= " +
                           std::to_string(terrain::max_grid_erosion_texel_steps) +
                           " (e.g. 1025 at 5000 steps; vista erodes blocks about 1.4x the "
                           "resolution, e.g. 1025 at 2500 steps)");
            }
            // The fields above are bounded one by one; their product (tiles
            // kept loaded x resolution², droplets x tiles) is bounded here (#67).
            if (const auto over = terrain::terrain_budget_problem(p, t.streaming, t.stream_radius)) {
                // Blame the first budget-relevant field the request changed.
                const char* field = "resolution";
                for (const char* key : {"stream_radius", "resolution", "droplets", "erosion",
                                        "erosion_steps", "streaming", "synthesis"}) {
                    if (f.has(key)) {
                        field = key;
                        break;
                    }
                }
                f.fail(field, over->message);
            }
            // Only a new shape regenerates (issue #38): `snowline` and
            // `material` are shading, and the runtime applies `stream_radius`
            // (resizing the window, keeping loaded tiles), `gpu` (the next
            // tile's generator) and `streaming` (a mode switch) itself.
            if (!terrain::same_shape(before, p)) t.regenerate = true;
        });
    };
    return registry.add(typed_codec<Terrain>(std::move(codec)));
}

} // namespace engine::scene::codec
