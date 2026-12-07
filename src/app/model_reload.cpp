// asset.reload's cache work — see model_reload.hpp.

#include "app/model_reload.hpp"

#include "engine/asset/asset_manager.hpp"
#include "engine/core/utf8_path.hpp"

namespace quat::app {

std::size_t reload_model_cache(engine::asset::AssetManager& assets,
                               const std::filesystem::path& project_root,
                               const std::filesystem::path& model) {
    std::size_t n = assets.invalidate(engine::core::path_to_generic_utf8(model));
    const std::filesystem::path rel = model.lexically_relative(project_root);
    // The index first, then the cache by GUID and by path (AssetManager::source_changed).
    if (!rel.empty()) n += assets.source_changed(engine::core::path_to_generic_utf8(rel));
    return n;
}

} // namespace quat::app
