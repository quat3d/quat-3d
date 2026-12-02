#pragma once

// Project terrain texture sets (issue #295): cooks the folder a material
// layer names (engine/terrain/texture_set.hpp) through the same
// cook_terrain_layer path as the built-in sets, with the size and albedo
// calibration of its terrain_set.json (the fields assets/terrain/layers.json
// gives the built-ins). `quat-cook --terrain-set <folder>` runs it.

#include <cstdint>
#include <expected>
#include <filesystem>
#include <string_view>

#include "engine/cook/terrain_layer.hpp"
#include "engine/core/error.hpp"

namespace engine::cook {

struct TerrainSetCookOptions {
    // Where the cooked files go; empty: the set's own folder.
    std::filesystem::path out_dir;
    std::uint32_t         threads = 0; // encoder threads, 0 = all cores
};

// Finds `folder`'s maps, checks them, and cooks albedo / normal / packed.ktx2.
// `label` names the set in errors (its project path). Cooked in place (no
// out_dir), it also writes the set's cook-stamp. Files are written beside
// and renamed over, so links in the folder are replaced, not followed.
[[nodiscard]] std::expected<TerrainLayerCookStats, core::Error>
cook_terrain_set(const std::filesystem::path& folder, std::string_view label,
                 const TerrainSetCookOptions& options = {});

} // namespace engine::cook
