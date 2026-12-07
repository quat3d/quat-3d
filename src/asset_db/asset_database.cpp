#include "engine/asset_db/asset_database.hpp"
#include "engine/asset_db/import_settings.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <version>

#include "engine/asset_db/meta_layout.hpp"
#include "engine/core/confined_file.hpp"
#include "engine/core/path_confine.hpp"
#include "engine/core/utf8_path.hpp"

namespace engine::asset_db {

namespace fs = std::filesystem;

// The pointer the snapshot lives in. std::atomic<std::shared_ptr> where the
// standard library has it; else the atomic_load / atomic_store overloads for
// shared_ptr (libc++ 18, the pinned toolchain, lacks the former). The latter
// are deprecated by C++20 but are the only lock-free form there, so the
// warning is silenced for this struct.
#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(push)
#pragma warning(disable : 4996)
#elif defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#endif
struct AssetDatabase::Cell {
#if defined(__cpp_lib_atomic_shared_ptr)
    std::atomic<std::shared_ptr<const Index>> index;
    [[nodiscard]] std::shared_ptr<const Index> load() const { return index.load(); }
    void store(std::shared_ptr<const Index> next) { index.store(std::move(next)); }
#else
    std::shared_ptr<const Index>              index;
    [[nodiscard]] std::shared_ptr<const Index> load() const { return std::atomic_load(&index); }
    void store(std::shared_ptr<const Index> next) { std::atomic_store(&index, std::move(next)); }
#endif
};
#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#elif defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

std::string_view state_name(Resolution::State state) {
    switch (state) {
    case Resolution::State::ok: return "ok";
    case Resolution::State::stale_hint: return "stale_hint";
    case Resolution::State::missing: return "missing";
    }
    return "missing";
}

AssetDatabase::AssetDatabase(fs::path project_root) : root_(std::move(project_root)), cell_(std::make_unique<Cell>()) {
    for (const std::string_view r : asset::k_asset_roots) roots_.emplace_back(r);
    cell_->store(Index::build({}, {}, {}));
}

AssetDatabase::~AssetDatabase() = default;

std::shared_ptr<const Index> AssetDatabase::snapshot() const { return cell_->load(); }

void AssetDatabase::publish(std::shared_ptr<const Index> index) { cell_->store(std::move(index)); }

bool AssetDatabase::in_roots(std::string_view path) const {
    const std::string_view first = path.substr(0, path.find('/'));
    return std::any_of(roots_.begin(), roots_.end(), [&](const std::string& r) { return r == first; });
}

void AssetDatabase::adopt(const std::vector<PackagedAsset>& records) {
    const std::scoped_lock lock(writers_);
    std::vector<IndexEntry> entries;
    entries.reserve(records.size());
    for (const PackagedAsset& r : records) entries.push_back({r.path, r.guid, r.type, false, false});
    publish(Index::build(std::move(entries), {}, {}));
}

std::optional<Guid> AssetDatabase::alias_of(std::string_view path) const {
    const std::scoped_lock lock(aliases_mutex_);
    const auto             it = aliases_.find(path_key(path));
    return it != aliases_.end() ? std::optional<Guid>(it->second) : std::nullopt;
}

void AssetDatabase::note_moved(const std::vector<Moved>& moved) {
    const std::scoped_lock lock(aliases_mutex_);
    for (const Moved& m : moved) aliases_.erase(path_key(m.to)); // the path names a file again
    for (const Moved& m : moved) {
        if (m.guid && aliases_.size() < 100'000) aliases_[path_key(m.from)] = *m.guid;
    }
}

std::optional<Guid> AssetDatabase::guid_of(std::string_view path) const {
    const auto normal = normalize_asset_path(path);
    if (!normal) return std::nullopt;
    const std::shared_ptr<const Index> index = snapshot();
    if (const IndexEntry* e = index->find_path(*normal)) return e->guid;
    if (const auto guid = alias_of(*normal); guid && index->find_guid(*guid) != nullptr) return guid;
    return std::nullopt;
}

std::optional<std::string> AssetDatabase::path_of(const Guid& guid) const {
    const IndexEntry* e = snapshot()->find_guid(guid);
    return e ? std::optional<std::string>(e->path) : std::nullopt;
}

Resolution AssetDatabase::resolve(const AssetRef& ref) const {
    const std::shared_ptr<const Index> index = snapshot();
    Resolution                         out;
    out.guid = ref.guid;
    out.path = ref.path;
    std::string hint;
    if (!ref.path.empty()) {
        if (auto normal = normalize_asset_path(ref.path)) hint = std::move(*normal);
    }
    const auto found = [&](const IndexEntry& e, Resolution::State state) {
        out.state = state;
        out.guid = e.guid;
        out.path = e.path;
        out.managed = true;
        out.type = e.type;
        return out;
    };
    if (ref.guid) {
        if (const IndexEntry* e = index->find_guid(*ref.guid)) {
            const bool hint_ok = ref.path.empty() || (!hint.empty() && path_key(hint) == path_key(e->path));
            return found(*e, hint_ok ? Resolution::State::ok : Resolution::State::stale_hint);
        }
    }
    // No (known) GUID: the path hint, adopting the GUID of the file it names.
    const Resolution::State on_hint = ref.guid ? Resolution::State::stale_hint : Resolution::State::ok;
    if (!hint.empty()) {
        if (const IndexEntry* e = index->find_path(hint)) return found(*e, on_hint);
        if (index->is_unmanaged(hint)) {
            out.state = on_hint;
            out.guid = std::nullopt;
            out.path = hint;
            out.type = AssetType{asset::asset_kind_from_extension(core::path_from_utf8(hint)), false};
            return out;
        }
    }
    if (!hint.empty()) { // an asset that moved this session: found by where it was
        if (const auto guid = alias_of(hint)) {
            if (const IndexEntry* e = index->find_guid(*guid)) return found(*e, Resolution::State::stale_hint);
        }
    }
    out.state = Resolution::State::missing;
    return out;
}

std::expected<AssetMeta, core::Error> AssetDatabase::read_meta(const IndexEntry& entry) const {
    const std::shared_ptr<const Index> index = snapshot();
    const std::filesystem::path&       root = entry.builtin ? index->builtin_root() : root_;
    auto bytes = core::read_confined(root, meta_path_for(entry.path), k_meta_max_bytes);
    if (!bytes) return std::unexpected(core::Error{"cannot read the meta of '" + entry.path + "': " + bytes.error().message});
    auto meta = parse_meta(*bytes, entry.type);
    if (!meta) return std::unexpected(core::Error{entry.path + ".meta: " + meta.error().message});
    return meta;
}

// A copy's meta repeats another asset's GUID: store a fresh one, then rescan so
// the index agrees with the disk.
std::expected<Guid, core::Error> AssetDatabase::reassign(const IndexEntry& entry, GuidSource source) {
    auto meta = read_meta(entry);
    if (!meta) return std::unexpected(meta.error());
    if (!source) source = random_guid;
    const std::shared_ptr<const Index> index = snapshot();
    Guid                               guid;
    do {
        guid = source();
    } while (guid.is_null() || index->find_guid(guid) != nullptr);
    meta->guid = guid;
    const std::string text = serialize_meta(*meta);
    const std::string meta_path = meta_path_for(entry.path);
    if (auto ok = core::write_confined(root_, meta_path, std::as_bytes(std::span<const char>(text.data(), text.size()))); !ok) {
        return std::unexpected(core::Error{"cannot write '" + meta_path + "': " + ok.error().message});
    }
    ScanOptions options;
    options.roots = roots_;
    options.builtin_root = builtin_root_;
    if (auto ok = scan_locked(options); !ok) return std::unexpected(ok.error());
    return guid;
}

std::expected<AssetDatabase::SetImport, core::Error> AssetDatabase::set_import(const Guid& guid, const nlohmann::json& import) {
    const std::scoped_lock lock(writers_);
    const IndexEntry*      entry = snapshot()->find_guid(guid);
    if (entry == nullptr) return std::unexpected(core::Error{"guid: no asset has GUID " + guid_to_string(guid)});
    if (entry->provisional) {
        return std::unexpected(core::Error{"'" + entry->path + "' has a duplicate GUID that is not stored; asset.mint it first"});
    }
    auto canonical = canonical_import(entry->type, import);
    if (!canonical) return std::unexpected(core::Error{"import: " + canonical.error().message});
    auto meta = read_meta(*entry);
    if (!meta) return std::unexpected(core::Error{"'" + meta_path_for(entry->path) + "': " + meta.error().message});
    if (meta->import == *canonical) return SetImport{std::move(*canonical), false};
    meta->import = *canonical;
    const std::string text = serialize_meta(*meta);
    const std::string meta_path = meta_path_for(entry->path);
    if (auto ok = core::write_confined(root_, meta_path, std::as_bytes(std::span<const char>(text.data(), text.size()))); !ok) {
        return std::unexpected(core::Error{"cannot write '" + meta_path + "': " + ok.error().message});
    }
    return SetImport{std::move(*canonical), true};
}

std::expected<Guid, core::Error> AssetDatabase::mint(std::string_view path, GuidSource source) {
    const auto normal = normalize_asset_path(path);
    if (!normal) return std::unexpected(core::Error{"path: " + normal.error()});
    const std::scoped_lock lock(writers_);
    const std::shared_ptr<const Index> index = snapshot();
    if (index->is_collision(*normal)) {
        const IndexEntry* winner = index->find_path(*normal);
        return std::unexpected(core::Error{"path: '" + *normal + "' differs from '" + (winner ? winner->path : std::string()) +
                                           "' only in case and was left out of the index; rename one of them"});
    }
    if (const IndexEntry* e = index->find_path(*normal)) {
        if (!e->provisional) return e->guid; // idempotent
        return reassign(*e, source);
    }
    if (is_hidden_path(*normal) || is_meta_path(*normal) || !in_roots(*normal)) {
        return std::unexpected(core::Error{"path: '" + *normal + "' is not under an asset root, or is hidden or a meta file"});
    }
    const auto absolute = core::confine_to_root(root_, *normal);
    if (!absolute) return std::unexpected(core::Error{"path: " + absolute.error().message});
    std::error_code ec;
    AssetType       type;
    if (fs::is_directory(*absolute, ec)) {
        type = AssetType{asset::AssetKind::other, true};
    } else if (fs::is_regular_file(*absolute, ec)) {
        type = AssetType{asset::asset_kind_from_extension(*absolute), false};
        if (type.kind == asset::AssetKind::other) {
            return std::unexpected(core::Error{"path: '" + *normal + "' is not a file type the engine knows as an asset"});
        }
    } else {
        return std::unexpected(core::Error{"path: no file or folder '" + *normal + "' in the project"});
    }
    const std::string meta_path = meta_path_for(*normal);
    if (fs::exists(root_ / core::path_from_utf8(meta_path), ec)) {
        return std::unexpected(core::Error{"'" + meta_path + "' exists but is not valid; fix or delete it (see the scan diagnostics)"});
    }
    if (!source) source = random_guid;
    Guid guid;
    do {
        guid = source();
    } while (guid.is_null() || index->find_guid(guid) != nullptr);
    AssetMeta meta;
    meta.guid = guid;
    meta.type = type;
    const std::string text = serialize_meta(meta);
    if (auto ok = core::write_confined(root_, meta_path, std::as_bytes(std::span<const char>(text.data(), text.size()))); !ok) {
        return std::unexpected(core::Error{"cannot write '" + meta_path + "': " + ok.error().message});
    }
    std::vector<IndexEntry> entries = index->entries();
    entries.push_back({*normal, guid, type, false});
    std::vector<std::string> unmanaged = index->unmanaged();
    std::erase_if(unmanaged, [&](const std::string& u) { return path_key(u) == path_key(*normal); });
    publish(Index::build(std::move(entries), std::move(unmanaged), index->diagnostics(), index->builtin_root()));
    return guid;
}

} // namespace engine::asset_db
