#pragma once

// A model's import settings as the cooker uses them (ROADMAP E2.4, docs/design/
// asset-db.md D6): read from the asset's `.meta`, overlaid with quat-cook's
// flags, applied to CookOptions, and the cook stamp that records them.
//
// The settings that become CookOptions: scale and up_axis (the scene's root
// node, SceneCookOptions), simplify, lods and lod_ratio (MeshCookOptions) and
// blend_to_mask (MaterialCookOptions). `colliders` is a runtime choice: it is
// stored, shown by asset.info and part of the stamp, and does not change the cook.

#include <expected>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include "engine/asset_db/cook_stamp.hpp"
#include "engine/asset_db/import_settings.hpp"
#include "engine/cook/gltf_cooker.hpp"
#include "engine/core/error.hpp"

namespace engine::cook {

// The import overrides stored in the meta of project-relative `asset_path`
// under `project_root`; {} when the file has no meta. An invalid meta is an
// error naming it.
[[nodiscard]] std::expected<nlohmann::json, core::Error> read_stored_import(const std::filesystem::path& project_root,
                                                                           std::string_view asset_path);

// What a cook runs with: the import and every setting as JSON (the stamp's).
struct EffectiveImport {
    asset_db::ModelImport import;
    nlohmann::json        settings;
};

// `stored` overlaid with `flags` (flag key -> value, the same keys as an
// import: "lods", "simplify", ...), parsed as a model's settings. `overridden`
// gets a line for each flag that replaced a different stored value.
[[nodiscard]] std::expected<EffectiveImport, core::Error>
overlay_model_import(const nlohmann::json& stored, const nlohmann::json& flags, std::string_view meta_path,
                     std::vector<std::string>& overridden);

// Sets the CookOptions fields the import drives; the rest of `options` is kept.
void apply_model_import(const asset_db::ModelImport& import, CookOptions& options);

// The state of one cooked model against its stamp. `reason` explains a stale or
// unreadable one.
struct CookedModelState {
    std::string          path; // project-relative asset path
    asset_db::CookState  state = asset_db::CookState::uncooked;
    std::string          reason;
};

// The cooked file of `asset_path` (cooked/<path>) against the asset as it is now:
// source, files it names and stored settings; `extra` as quat-cook stamped it.
[[nodiscard]] std::expected<CookedModelState, core::Error>
check_cooked_model(const std::filesystem::path& project_root, std::string_view asset_path);

// Every model with a cooked file under <project>/cooked/, sorted by path.
[[nodiscard]] std::expected<std::vector<CookedModelState>, core::Error>
check_cooked_models(const std::filesystem::path& project_root);

} // namespace engine::cook
