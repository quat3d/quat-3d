#pragma once

// Imports whose licence forbids redistributing their files (#338). An
// asset_import under a declared commercial licence (a store pack the owner
// bought) writes `"redistributable": false` into the provenance.json at the
// root of its folder. Games may use such assets, incorporated in the game:
// quat-pack never ships the folder's source files (FBX, the pack's TGA / PSD
// textures, its text and records), ships its models only as quat-cook's
// cooked output, and ships the textures and audio a game uses directly in the
// runtime format the engine loads them in (PNG, JPEG, KTX2, WAV, OGG, ...),
// byte for byte, inside the package.

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace engine::pack {

class ImportLicences {
public:
    explicit ImportLicences(std::filesystem::path project_root) : root_(std::move(project_root)) {}

    // The project-relative folder of the non-redistributable import that
    // holds `path` (project-relative, '/' separators), if any: the nearest
    // folder above it with a provenance.json, when that file does not say
    // `"redistributable": true` (absent means an open licence; a file that
    // cannot be read or parsed counts as restricted).
    [[nodiscard]] std::optional<std::string> restricted_import(std::string_view path);

private:
    // The restricted import `folder` belongs to, if any (memoised).
    [[nodiscard]] std::optional<std::string> folder_state(const std::string& folder);

    std::filesystem::path                             root_;
    std::map<std::string, std::optional<std::string>> folders_;
};

// True for the formats the engine loads as they are (models, their buffers
// and images, audio). Everything else in a restricted import is a source file.
[[nodiscard]] bool is_runtime_format(std::string_view path);

} // namespace engine::pack
