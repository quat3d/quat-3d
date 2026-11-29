// Inspector entry: Terrain edits (ROADMAP G19.1; S9: one file per component).
// Registered by the generated inspectors.cpp; see inspectors/inspect.hpp.
// The stamp list is edited through scene::TerrainEdits (the terrain.edit.*
// remote commands, MCP tools and Lua), not an Inspector section: this only
// declares its icon (the Add Component list shows it).

#include "inspect.hpp"

namespace engine::editor {

void register_terrain_edits_inspector(InspectorRegistry& registry) {
    registry.add(
        {.name = "terrain_edits", .order = 1250, .after = {"terrain"}, .icon = icon::layers});
}

} // namespace engine::editor
