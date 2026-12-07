#pragma once

// The files a .gltf names (buffers and images that are not embedded), which must
// stay where the model can find them: a move of the .gltf alone would break them
// (docs/design/asset-db.md D7, E2.5).

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace engine::asset_db {

// Project-relative paths of the relative files `asset_path` (a .gltf, relative to
// `project_root`) names, sorted and unique. Empty for a .glb, a file that is not
// a .gltf, or one that is missing, unreadable or not JSON. Absolute URLs and
// data: URIs are not files.
[[nodiscard]] std::vector<std::string> gltf_external_files(const std::filesystem::path& project_root,
                                                          std::string_view asset_path);

} // namespace engine::asset_db
