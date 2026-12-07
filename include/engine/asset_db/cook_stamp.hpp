#pragma once

// The cook stamp of a cooked model (docs/design/asset-db.md D6, ROADMAP E2.4):
// a text file written beside a cook's output that records everything the cook
// depended on — the cook version, the source file (and the external buffers and
// images a .gltf names) by content hash, and the import settings in effect. A
// cooked file whose stamp is missing or differs from the stamp of the asset as
// it is now is stale. The same rule as the terrain texture sets' `cook-stamp`
// (src/terrain/texture_set.cpp), with content hashes rather than times.
//
// Engine code (the remote `asset.set_import`) and the offline cooker share
// this; it reads files and hashes, it never cooks.

#include <expected>
#include <filesystem>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include "engine/core/error.hpp"

namespace engine::asset_db {

// Bumped when quat-cook's output for the same input and settings changes.
inline constexpr int k_model_cook_version = 1;

enum class CookState : std::uint8_t { uncooked, cooked, stale };
[[nodiscard]] std::string_view to_string(CookState state);

// Where a model's cooked file goes: <project>/cooked/<asset path>.
[[nodiscard]] std::filesystem::path cooked_path(const std::filesystem::path& project_root, std::string_view asset_path);
// The stamp beside a cooked file: "<cooked file>.cook-stamp".
[[nodiscard]] std::filesystem::path cook_stamp_path(const std::filesystem::path& cooked_file);

// The stamp text for the asset at `asset_path` (project-relative) cooked with
// `settings` (a ModelImport's full JSON: effective_import) — plus `extra`, any
// further inputs that change the output (quat-cook's flags). Reads the source
// and, for a .gltf, the relative files it names (confined to the project).
[[nodiscard]] std::expected<std::string, core::Error>
model_cook_stamp(const std::filesystem::path& project_root, std::string_view asset_path,
                 const nlohmann::json& settings, const nlohmann::json& extra = nullptr);

[[nodiscard]] std::expected<void, core::Error> write_cook_stamp(const std::filesystem::path& cooked_file,
                                                                const std::string& stamp);

// uncooked: no cooked file; cooked: the stamp beside it equals `stamp`;
// stale: a cooked file whose stamp is missing, unreadable or different.
[[nodiscard]] CookState cook_state(const std::filesystem::path& cooked_file, const std::string& stamp);

} // namespace engine::asset_db
