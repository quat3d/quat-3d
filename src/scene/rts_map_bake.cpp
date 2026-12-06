// Baking an *.rtsmap from the scene (engine/scene/rts_map_bake.hpp): the
// gather (rts_map_gather.cpp) followed by the integer bake.

#include "engine/scene/rts_map_bake.hpp"

#include "engine/scene/rts_map_gather.hpp"

namespace engine::scene {

std::expected<sim::RtsMap, core::Error> bake_scene_rts_map(entt::registry& registry,
                                                           std::span<const NavTerrainTile> terrain,
                                                           const RtsMapBakeSettings& settings) {
    auto src = gather_rts_map_source(registry, terrain, settings);
    if (!src) return std::unexpected(src.error());
    return sim::bake_rts_map(*src);
}

} // namespace engine::scene
