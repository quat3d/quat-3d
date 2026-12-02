#pragma once

// Inspector rows of the layered terrain material (ROADMAP R26.1). Private
// editor header: call inside ui::begin_property_grid.

#include <filesystem>

namespace engine::terrain {
struct TerrainMaterial;
}

namespace engine::editor {

// `project_root`: where the layer texture combo finds project texture sets.
void draw_terrain_material(terrain::TerrainMaterial& material,
                           const std::filesystem::path& project_root);

} // namespace engine::editor
