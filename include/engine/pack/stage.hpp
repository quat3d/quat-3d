#pragma once

// Staging a game's data root (ROADMAP P4): copies the collected files
// (dependencies.hpp) into a fresh directory in the runtime layout, cooks the
// glTF models with quat-cook when one is given (R17: KTX2/Basis textures,
// meshoptimizer meshes; required for models of an import licensed for use
// only, #338), rewrites absolute in-project scene paths, adds the
// engine's cooked shaders and its runtime data (#260: the star catalogue and
// the like, engine_runtime_data()), the terrain texture sets the scenes use
// (#187), and writes manifest.json. The result is
// what the player expects next to itself: game.json, manifest.json,
// assets/..., cooked/shaders/. Deterministic: same inputs, same bytes.

#include <expected>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "engine/core/error.hpp"
#include "engine/pack/dependencies.hpp"
#include "engine/project/game_project.hpp"
#include "engine/project/package_manifest.hpp"

namespace engine::pack {

struct StageOptions {
    std::filesystem::path project_root;
    project::GameProject  project;
    GameFiles             files;
    // Created by stage_game_data; it must not exist yet (the caller owns
    // clearing an old one).
    std::filesystem::path data_dir;
    // The engine's cooked shaders (.spv + reflection .json).
    std::filesystem::path shader_dir;
    // quat-cook executable: cook models when set.
    std::optional<std::filesystem::path> quat_cook;
    // Stage the terrain texture sets the scenes use (#187): built-in sets
    // from the project or engine_data_root (cooked, with LICENSE.md), project
    // sets cooked with quat_cook when stale or copied. A set that cannot be
    // staged fails the build; false ships the terrain untextured.
    bool terrain_sets = true;
    // An engine data root (the source tree, or an SDK's share/quat3d) to
    // stage engine_runtime_data() from. Every listed file must exist there;
    // a game file at the same path wins. Unset: none is staged (the player
    // then runs without those features).
    std::optional<std::filesystem::path> engine_data_root;

    project::PackageConfig config = project::PackageConfig::shipping;
    std::string            target;
    std::string            build_id;
    std::string            engine_version;

    // Receives one line per notable action (optional).
    std::function<void(std::string_view line)> log;
};

// Data-root-relative paths of the engine's runtime data: the files the
// engine loads from assets/ whatever the game is (cmake/Quat3dRuntimeData.cmake,
// the one list the SDK install, quat_add_game() and quat-pack share).
[[nodiscard]] const std::vector<std::string>& engine_runtime_data();

[[nodiscard]] std::expected<project::PackageManifest, core::Error>
stage_game_data(const StageOptions& options);

} // namespace engine::pack
