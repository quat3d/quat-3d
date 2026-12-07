#pragma once

// The prefab library (ROADMAP E3.1, docs/design/prefabs.md D8, §5): loads prefab files through
// the asset database (GUID first, then the path hint, as every reference resolves), resolves
// them, and caches the immutable result. A cached prefab is reused until any file of its chain
// (the prefab, its variant bases, its nested prefabs) changes on disk; `invalidate` and `clear`
// drop entries at once. One library per project; call it from the thread that owns the
// asset database's mutations (a mutex guards the cache).

#include <expected>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "engine/asset_db/asset_database.hpp"
#include "engine/prefab/resolve.hpp"

namespace engine::prefab {

class PrefabLibrary {
public:
    PrefabLibrary(std::filesystem::path project_root, std::shared_ptr<asset_db::AssetDatabase> db);

    // The document of `ref` and its canonical reference (the GUID the database knows, the path
    // it has now): an error names the reference when it resolves to nothing, to something that
    // is not a prefab, to a file larger than k_max_file_bytes or one that does not parse.
    [[nodiscard]] std::expected<LoadedPrefab, core::Error> load(const PrefabRef& ref) const;
    // `load` as the callable resolve_prefab takes.
    [[nodiscard]] PrefabLoader loader() const;

    // The resolved prefab, from the cache while the files of its chain are unchanged.
    [[nodiscard]] std::expected<std::shared_ptr<const ResolvedPrefab>, core::Error> resolved(const PrefabRef& ref);

    // Drops the cached prefab `guid` (a GUID string), or everything.
    void invalidate(std::string_view guid);
    // Test seam: runs after a resolve has read its files and before the result is cached.
    void set_after_resolve_hook_for_test(std::function<void()> hook) { after_resolve_ = std::move(hook); }
    void clear();
    [[nodiscard]] std::size_t cached() const;

    // The diagnostics (orphaned overrides) of every prefab in the cache.
    [[nodiscard]] std::vector<Diagnostic> diagnostics() const;

    [[nodiscard]] const std::filesystem::path& project_root() const { return root_; }
    [[nodiscard]] const std::shared_ptr<asset_db::AssetDatabase>& database() const { return db_; }

private:
    struct Stamp {
        std::string                 path;
        std::uintmax_t              size = 0;
        std::filesystem::file_time_type time{};
    };
    struct Entry {
        std::shared_ptr<const ResolvedPrefab> prefab;
        std::vector<Stamp>                    stamps;
    };
    [[nodiscard]] bool current(const Entry& e) const;

    std::filesystem::path                    root_;
    std::shared_ptr<asset_db::AssetDatabase> db_;
    std::function<void()>                    after_resolve_;
    mutable std::mutex                       mutex_;
    std::unordered_map<std::string, Entry>   cache_; // by GUID (or path for a file with no meta)
};

} // namespace engine::prefab
