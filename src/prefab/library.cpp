#include "engine/prefab/library.hpp"

#include <system_error>

#include "engine/asset_db/guid.hpp"
#include "engine/core/confined_file.hpp"
#include "engine/core/utf8_path.hpp"
#include "engine/core/xxhash64.hpp"

namespace engine::prefab {

namespace fs = std::filesystem;

namespace {

[[nodiscard]] std::unexpected<core::Error> fail(std::string message) { return std::unexpected(core::Error{std::move(message)}); }

[[nodiscard]] std::string describe(const PrefabRef& r) {
    std::string out;
    if (!r.guid.empty()) out = "guid " + r.guid;
    if (!r.path.empty()) out += std::string(out.empty() ? "" : " ") + "(" + r.path + ")";
    return out;
}

} // namespace

PrefabLibrary::PrefabLibrary(fs::path project_root, std::shared_ptr<asset_db::AssetDatabase> db) : root_(std::move(project_root)), db_(std::move(db)) {}

std::expected<LoadedPrefab, core::Error> PrefabLibrary::load(const PrefabRef& ref) const {
    asset_db::AssetRef lookup;
    if (!ref.guid.empty()) lookup.guid = asset_db::guid_from_string(ref.guid, /*lenient=*/true);
    lookup.path = ref.path;
    const asset_db::Resolution found = db_->resolve(lookup);
    if (found.state == asset_db::Resolution::State::missing) return fail("prefab " + describe(ref) + " is not in the project (no asset has that GUID or path)");
    if (found.type.folder || found.type.kind != asset::AssetKind::prefab) {
        return fail("'" + found.path + "' is not a prefab (a *.prefab.json file)");
    }
    auto bytes = core::read_confined(root_, found.path, k_max_file_bytes);
    if (!bytes) return fail("cannot read prefab '" + found.path + "': " + bytes.error().message);
    auto doc = parse_prefab(*bytes, found.path);
    if (!doc) return std::unexpected(doc.error());
    LoadedPrefab out;
    out.doc = std::move(*doc);
    out.ref.path = found.path;
    if (found.guid) out.ref.guid = asset_db::guid_to_string(*found.guid);
    out.content_hash = core::xxhash64(*bytes);
    return out;
}

PrefabLoader PrefabLibrary::loader() const {
    return [this](const PrefabRef& ref) { return load(ref); };
}

bool PrefabLibrary::current(const Entry& e) const {
    for (const Stamp& s : e.stamps) {
        std::error_code ec;
        const fs::path  file = root_ / core::path_from_utf8(s.path);
        if (fs::file_size(file, ec) != s.size || ec) return false;
        if (fs::last_write_time(file, ec) != s.time || ec) return false;
    }
    return true;
}

std::expected<std::shared_ptr<const ResolvedPrefab>, core::Error> PrefabLibrary::resolved(const PrefabRef& ref) {
    // The key: the GUID the reference resolves to (a moved prefab keeps its entry).
    std::string key = ref.guid;
    if (key.empty()) {
        asset_db::AssetRef lookup;
        lookup.path = ref.path;
        const asset_db::Resolution found = db_->resolve(lookup);
        key = found.guid ? asset_db::guid_to_string(*found.guid) : found.path;
    }
    {
        const std::scoped_lock lock(mutex_);
        const auto             it = cache_.find(key);
        if (it != cache_.end() && current(it->second)) return it->second.prefab;
    }
    auto r = resolve_prefab(ref, loader());
    if (!r) return std::unexpected(r.error());
    Entry entry;
    entry.prefab = std::make_shared<const ResolvedPrefab>(std::move(*r));
    if (after_resolve_) after_resolve_();
    for (const ChainEntry& c : entry.prefab->chain) {
        Stamp          s;
        s.path = c.ref.path;
        std::error_code ec;
        const fs::path  file = root_ / core::path_from_utf8(c.ref.path);
        s.size = fs::file_size(file, ec);
        s.time = fs::last_write_time(file, ec);
        entry.stamps.push_back(std::move(s));
    }
    // The stamps were taken after the files were read: a file edited in between would be cached with
    // old content under its new stamp. Stamp first (above), then check each file still has the content
    // the chain hashed; if not, the result is returned but not cached.
    for (const ChainEntry& c : entry.prefab->chain) {
        const auto bytes = core::read_confined(root_, c.ref.path, k_max_file_bytes);
        if (!bytes || core::xxhash64(*bytes) != c.content_hash) return entry.prefab;
    }
    const std::scoped_lock lock(mutex_);
    cache_[key] = entry;
    return entry.prefab;
}

void PrefabLibrary::invalidate(std::string_view guid) {
    const std::scoped_lock lock(mutex_);
    cache_.erase(std::string(guid));
}

void PrefabLibrary::clear() {
    const std::scoped_lock lock(mutex_);
    cache_.clear();
}

std::size_t PrefabLibrary::cached() const {
    const std::scoped_lock lock(mutex_);
    return cache_.size();
}

std::vector<Diagnostic> PrefabLibrary::diagnostics() const {
    const std::scoped_lock  lock(mutex_);
    std::vector<Diagnostic> out;
    for (const auto& [key, e] : cache_) out.insert(out.end(), e.prefab->diagnostics.begin(), e.prefab->diagnostics.end());
    return out;
}

} // namespace engine::prefab
