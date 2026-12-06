#pragma once

// Asset identity at start-up (ROADMAP E2.2): attaches the project's asset
// database to the AssetManager and scans it, so assets with a `.meta` are keyed
// by GUID (a move or rename keeps their id) and the engine's built-in assets
// (committed metas with fixed GUIDs) are known. Without metas everything keeps
// its path identity.

#include <filesystem>

namespace engine::asset {
class AssetManager;
}

namespace quat::app {

// Scans `project_root` (and `data_root`, the engine's built-ins, when it is a
// different folder) and attaches the shared database to `assets`. Scan problems
// (a broken `.meta`, a GUID used twice) are logged, never fatal. Writes nothing
// but the scan cache.
void attach_asset_identity(engine::asset::AssetManager& assets, const std::filesystem::path& project_root,
                           const std::filesystem::path& data_root);

} // namespace quat::app
