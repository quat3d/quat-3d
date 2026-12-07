// Codec component `sim_world`: The scene runs a deterministic fixed-tick
// simulation in Play (ROADMAP G21.0, docs/design/rts.md §11).
// Registered by the generated engine_components.cpp (ROADMAP S9); see
// include/engine/scene/component_registry.hpp and src/scene/codec/README.md.

#include <expected>
#include <string>
#include <string_view>
#include <utility>

#include "engine/core/json_fields.hpp"
#include "engine/scene/component_registry.hpp"
#include "engine/scene/sim_session.hpp"
#include "scene/component_json_internal.hpp"

namespace engine::scene::codec {

namespace {

using namespace detail;

// Seeds stay within JSON's exact integers (2^53).
constexpr std::int64_t k_max_seed = (std::int64_t{1} << 53) - 1;

} // namespace

std::expected<void, core::Error> register_sim_world(ComponentRegistry& registry) {
    ComponentCodec codec{.name = "sim_world",
                         .summary = "The scene runs a deterministic fixed-tick simulation in Play (one per scene)",
                         .addable = true,
                         .writable = true,
                         .order = 2970};
    codec.encode = [](const entt::registry& r, entt::entity e, const EncodeOptions& /*options*/) {
        const SimWorldSettings& s = r.get<SimWorldSettings>(e);
        json out({{"seed", s.seed}, {"tick_hz", s.tick_hz}});
        if (!s.map.empty()) out["map"] = asset_ref_json(s.map); // older scene files have none
        return out;
    };
    codec.apply = [](entt::registry& r, entt::entity e, const json& v, bool strict)
        -> std::expected<void, core::Error> {
        const auto view = r.view<const SimWorldSettings>();
        for (const entt::entity owner : view) {
            if (owner != e) {
                return std::unexpected(core::Error{"sim_world: the scene already has one on entity " +
                                                   std::to_string(entt::to_integral(owner)) +
                                                   " (edit that one, or remove it first)"});
            }
        }
        return merge<SimWorldSettings>(r, e, v, "sim_world", strict, [](core::JsonFields& f, SimWorldSettings& s) {
            f.integer("seed", s.seed, 0, k_max_seed).integer("tick_hz", s.tick_hz, 1, 1000);
            asset_ref_field(f, "map", s.map, 1024, "sim_world.map");
            // A path ending in .rtsmap (rts.map.* needs it) or none.
            if (!s.map.empty() && !(s.map.size() > 7 && s.map.ends_with(".rtsmap"))) {
                f.fail("map", "expected a project-relative path ending in .rtsmap (or empty)");
            }
        });
    };
    return registry.add(typed_codec<SimWorldSettings>(std::move(codec)));
}

} // namespace engine::scene::codec
