#include "app/asset_identity.hpp"

#include <algorithm>
#include <cstddef>

#include "engine/asset/asset_manager.hpp"
#include "engine/asset_db/asset_db_api.hpp"
#include "engine/asset_db/asset_index_file.hpp"
#include "engine/core/confined_file.hpp"
#include "engine/core/log.hpp"
#include "engine/scene/asset_refs.hpp"

namespace quat::app {

namespace {
constexpr std::size_t k_max_logged = 20; // a broken project must not flood the log
}

void attach_asset_identity(engine::asset::AssetManager& assets, const std::filesystem::path& project_root,
                           const std::filesystem::path& data_root) {
    using engine::asset_db::Diagnostic;
    using engine::core::LogLevel;
    const auto db = engine::asset_db::shared_database(project_root);
    assets.attach_database(db);
    engine::scene::set_default_asset_database(db); // scene references resolve through it (E2.3)
    // A packaged game carries assets.index instead of .meta files (D9): build the
    // database from it, no scan.
    if (std::filesystem::exists(project_root / std::string(engine::asset_db::k_asset_index_name))) {
        auto bytes = engine::core::read_confined(project_root, engine::asset_db::k_asset_index_name,
                                                 engine::asset_db::k_asset_index_max_bytes);
        auto records = bytes ? engine::asset_db::parse_asset_index(*bytes)
                             : std::unexpected(engine::core::Error{bytes.error().message});
        if (records) {
            db->adopt(*records);
            engine::core::log(LogLevel::info, "assetdb", "{} assets from assets.index", records->size());
            return;
        }
        engine::core::log(LogLevel::error, "assetdb", "assets.index: {}; assets are identified by path",
                          records.error().message);
        return;
    }
    db->empty_trash(); // what the last session deleted: its undo history is gone with it (E2.5)
    engine::asset_db::ScanOptions options;
    options.builtin_root = data_root;
    const auto stats = db->scan(options);
    if (!stats) {
        engine::core::log(LogLevel::warn, "assetdb", "scan failed: {}", stats.error().message);
        return;
    }
    const auto index = db->snapshot();
    engine::core::log(LogLevel::info, "assetdb", "{} assets indexed ({} read, {} cached, {} ms), {} without a .meta",
                      index->size(), stats->metas_read, stats->metas_cached, static_cast<long long>(stats->milliseconds),
                      index->unmanaged().size());
    std::size_t logged = 0;
    for (const Diagnostic& d : index->diagnostics()) {
        if (d.severity == Diagnostic::Severity::info) continue;
        if (logged++ == k_max_logged) {
            engine::core::log(LogLevel::warn, "assetdb", "... more asset database diagnostics (asset.info shows each asset's)");
            break;
        }
        engine::core::log(d.severity == Diagnostic::Severity::error ? LogLevel::error : LogLevel::warn, "assetdb",
                          "{}: {}", d.path, d.message);
    }
}

} // namespace quat::app
