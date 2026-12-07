#pragma once

// Migrating a project to asset identities (ROADMAP E2.3, docs/design/asset-db.md
// §8) and finding what references an asset:
//   1. every asset file under the roots gets a `.meta` (a GUID), except shaders
//      and text files, which a game does not load as assets;
//   2. scene files are rewritten to format 3: each asset reference becomes
//      {guid, path} with the asset's current path (an existing object has its
//      hint refreshed); `version` becomes 3;
//   3. scripts' string paths are left alone (a script that builds a path at run
//      time cannot be rewritten; the path fallback keeps it working).
// Idempotent: a second run changes nothing. `dry_run` reports what would change
// and writes nothing (`quat-assets migrate --check` exits non-zero when it is
// not empty, for CI).

#include <expected>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "engine/asset_db/asset_database.hpp"
#include "engine/core/error.hpp"

namespace engine::scene {

struct MigrateOptions {
    bool                     dry_run = true;
    std::vector<std::string> roots; // empty: the asset roots (assets, sample-assets, scenes)
};

struct SceneMigration {
    std::string path;
    int         version_from = 1;
    int         references = 0; // references written or refreshed
};

struct MigrateReport {
    bool                        dry_run = true;
    std::vector<std::string>    minted;   // assets given (or that would get) a .meta
    std::vector<SceneMigration> scenes;   // scene files rewritten (or that would be)
    std::vector<std::string>    warnings; // references that resolve to nothing, unreadable scenes
    [[nodiscard]] bool changed() const { return !minted.empty() || !scenes.empty(); }
};

[[nodiscard]] std::expected<MigrateReport, core::Error> migrate_assets(const std::filesystem::path& project_root,
                                                                       const MigrateOptions&       options = {});

// What references one asset: scene entities (by reference site) and scripts whose
// source names its path or GUID.
struct SceneReferrer {
    std::string              scene;
    std::vector<std::string> sites; // "entities[3] 'Player' audio_source.clip"
};
struct AssetReferrers {
    std::string                guid; // empty: the asset has no .meta yet (referenced by path)
    std::string                path;
    std::vector<SceneReferrer> scenes;
    std::vector<std::string>   scripts; // script paths, project-relative
    bool                       truncated = false; // the scan hit its limits
};

// `path` is the asset's project-relative path (the database knows it, or it is an
// unmanaged file). Scenes and scripts are looked for under `roots` (empty: the
// asset roots).
[[nodiscard]] std::expected<AssetReferrers, core::Error>
find_asset_referrers(const std::filesystem::path& project_root, asset_db::AssetDatabase& db, const std::string& path,
                     const std::vector<std::string>& roots = {});

// The same for several assets at once (a folder's contents): one pass over the
// scenes and scripts, whatever names any of `paths`. `guid` is empty when there is
// more than one.
[[nodiscard]] std::expected<AssetReferrers, core::Error>
find_referrers_of_any(const std::filesystem::path& project_root, asset_db::AssetDatabase& db,
                      const std::vector<std::string>& paths, const std::vector<std::string>& roots = {});

} // namespace engine::scene
