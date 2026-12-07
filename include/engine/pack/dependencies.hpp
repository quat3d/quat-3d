#pragma once

// Which files a game ships (ROADMAP P4) — collected by following references,
// not by globbing the project:
//   game.json             the project itself and every path it names
//                         (project::project_paths: start scene, icon, the
//                         format-2 mcp folder, content roots), the same list
//                         the player's boot check reads (#261)
//   content roots, mcp    shipped whole (files only a running script finds)
//   scenes                start scene + scene files under content roots,
//                         decoded with the scene codec (scene_references.hpp):
//                         glTF models, audio clips, scripts
//   models                a .gltf's external buffers and images
//   scripts               require()d modules and string literals naming a
//                         script or a project file (lua_refs.hpp)
//   terrain sets          every texture set a scene's terrain material names
//                         (#187): built-in names, and project folders, which
//                         must exist (stage.hpp stages their cooked files)
// A scene reference may name an asset by GUID ({guid, path}, scene format 3):
// it is followed through the project's asset database, so a stale path hint
// ships the file where it is now. `.meta` files are never shipped; the staged
// `assets.index` carries the GUIDs instead (the player builds its database from it).
// Files of an import whose licence forbids redistribution (#338,
// import_licence.hpp) are collected only in runtime formats and marked;
// their source files are left out with one warning per import.
// Every path is confined to the project root. A scene reference that leaves
// the project or names a missing file is an error that says which scene and
// entity wrote it; a script literal that names nothing is only a warning
// (literals are not necessarily paths). Absolute paths inside the project
// (models spawned over MCP are saved that way) are recorded as rewrites for
// the staged copy of the scene.

#include <expected>
#include <filesystem>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json_fwd.hpp>

#include "engine/asset_db/asset_index_file.hpp"
#include "engine/core/error.hpp"
#include "engine/project/game_project.hpp"
#include "engine/project/package_manifest.hpp"

namespace engine::pack {

inline constexpr std::string_view k_scripts_dir = "assets/scripts";

struct PackFile {
    std::string       path; // project-relative, '/' separators
    project::FileKind kind = project::FileKind::content;
    std::string       reason; // the first thing that needed it
    // model_data only: the models (project paths) referencing it.
    std::vector<std::string> owners;
    // False inside a non-redistributable import: a model ships only cooked;
    // a texture or sound the game uses directly ships as it is.
    bool redistributable = true;
};

struct PathRewrite {
    std::string from; // absolute path as written in the scene
    std::string to;   // project-relative replacement
};

// A terrain texture set a scene uses (#187): a built-in name or a project
// folder path (engine/terrain/texture_set.hpp).
struct TerrainSetUse {
    std::string name;
    std::string reason; // the first scene and entity that named it
};

struct GameFiles {
    std::vector<PackFile> files; // sorted by path, unique
    std::vector<TerrainSetUse> terrain_sets; // sorted by name, unique
    // Scene path -> absolute-to-relative rewrites its staged copy needs.
    std::map<std::string, std::vector<PathRewrite>> scene_rewrites;
    std::vector<std::string> warnings;
    // Identity of the assets that ship (docs/design/asset-db.md D9): what the
    // staged `assets.index` records; empty when the project has no `.meta` files.
    std::vector<asset_db::PackagedAsset> assets;
};

[[nodiscard]] std::expected<GameFiles, core::Error>
collect_game_files(const std::filesystem::path& project_root, const project::GameProject& project);

// Rewrites the path-valued fields of a scene document (mesh.gltf and the
// mesh/material cache keys derived from it, instanced_mesh.gltf,
// audio_source.clip): a value equal to `from`, or starting with `from` + '#'
// (cache keys), gets `to` instead. Returns how many strings changed.
std::size_t rewrite_scene_paths(nlohmann::json& scene, std::span<const PathRewrite> rewrites);

// What a file is, by extension (content roots, script literals).
[[nodiscard]] project::FileKind kind_for_path(std::string_view path);

} // namespace engine::pack
