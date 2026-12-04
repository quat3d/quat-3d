#pragma once

// asset.reload's cache work (#305, #514): forget a model's cached assets
// under both spellings the caches use.

#include <cstddef>
#include <filesystem>

namespace engine::asset {
class AssetManager;
}

namespace quat::app {

// Spawns cache a model under its absolute path, scene files under the
// project-relative one they name it by, so both keys are dropped. Returns
// how many cached slots were forgotten.
[[nodiscard]] std::size_t reload_model_cache(engine::asset::AssetManager& assets,
                                             const std::filesystem::path& project_root,
                                             const std::filesystem::path& model);

} // namespace quat::app
