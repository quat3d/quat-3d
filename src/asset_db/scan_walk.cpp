#include "scan_walk.hpp"

#include <system_error>

#include "engine/asset/asset_kind.hpp"
#include "engine/asset_db/meta_layout.hpp"
#include "engine/core/path_confine.hpp"
#include "engine/core/utf8_path.hpp"

namespace engine::asset_db {

namespace {

namespace fs = std::filesystem;

// Paths are written one per line in the cache: these cannot be stored.
[[nodiscard]] bool storable(std::string_view path) {
    return path.find_first_of("\t\r\n") == std::string_view::npos;
}

} // namespace

WalkResult walk_roots(const fs::path& project_root, const std::vector<std::string>& roots) {
    WalkResult out;
    std::error_code ec;
    const fs::path canon_root = fs::weakly_canonical(project_root, ec);
    // Entries are spelled `project_root/root_rel/...`: strip that prefix textually.
    std::string prefix = core::path_to_generic_utf8(project_root);
    while (prefix.size() > 1 && prefix.back() == '/') prefix.pop_back();
    prefix += '/';
    for (const std::string& root_rel : roots) {
        const fs::path dir = project_root / core::path_from_utf8(root_rel);
        if (!fs::is_directory(dir, ec)) continue;
        fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec);
        const fs::recursive_directory_iterator end;
        for (; !ec && it != end; it.increment(ec)) {
            const fs::path&   entry = it->path();
            const std::string name = core::path_to_utf8(entry.filename());
            std::error_code   type_ec;
            // A symlinked folder is never followed or listed, wherever it points: a
            // `<link>.meta` must not make a folder outside the project an asset.
            if (it->is_symlink(type_ec) && it->is_directory(type_ec)) continue;
            const bool is_dir = it->is_directory(type_ec);
            if (name.empty() || name.front() == '.') {
                if (is_dir) it.disable_recursion_pending();
                continue;
            }
            std::string rel = core::path_to_generic_utf8(entry);
            rel = rel.starts_with(prefix) ? rel.substr(prefix.size())
                                          : core::path_to_generic_utf8(entry.lexically_relative(project_root));
            if (!storable(rel)) {
                out.diagnostics.push_back({Diagnostic::Severity::warning, std::move(rel),
                                           "the path contains a tab or newline and cannot be an asset"});
                if (is_dir) it.disable_recursion_pending();
                continue;
            }
            if (is_dir) {
                out.folders.push_back(std::move(rel));
                continue;
            }
            if (!it->is_regular_file(type_ec) || type_ec) continue;
            if (is_meta_path(rel)) {
                std::error_code stat_ec;
                const auto      size = it->file_size(stat_ec);
                const auto      mtime = it->last_write_time(stat_ec);
                if (stat_ec) continue;
                out.metas.emplace(std::move(rel),
                                  MetaStat{static_cast<std::int64_t>(size),
                                           static_cast<std::int64_t>(mtime.time_since_epoch().count())});
                continue;
            }
            if (asset::asset_kind_from_extension(entry) == asset::AssetKind::other) continue;
            if (it->is_symlink(type_ec)) {
                std::error_code link_ec;
                const fs::path  target = fs::canonical(entry, link_ec);
                if (link_ec || core::relative_inside(canon_root, target).empty()) continue;
            }
            out.files.push_back(std::move(rel));
        }
    }
    return out;
}

} // namespace engine::asset_db
