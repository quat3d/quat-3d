#pragma once

// Asset manager skeleton (Phase 3, Slice 3.1).
//
// Provides stable content identity (AssetId = xxHash64 of the asset's GUID, plus
// a `#sub` key for a glTF's parts, when an asset database is attached and the
// file has a `.meta`; else xxHash64 of the relative path, ROADMAP E2.2),
// ref-counted nullable handles (AssetHandle<T>), and a synchronous load path
// with per-type default fallback assets. Async loading and hot-reload are
// deferred to Phase 6 — for now `load()` runs the supplied loader inline.
//
// The manager is type-agnostic: asset types (MeshAsset, TextureAsset, ...) are
// supplied as template parameters and need no registration beyond an optional
// default value. Per-type caches are keyed without RTTI (the engine builds with
// -fno-rtti) via a stable address-per-type tag.

#include <atomic>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

#include "engine/asset_db/guid.hpp"
#include "engine/core/error.hpp"

namespace engine::asset_db {
class AssetDatabase;
}

namespace engine::asset {

// Stable content identity derived from an asset's relative path. Equality and
// hashing operate on the 64-bit value so AssetId can key unordered containers.
struct AssetId {
    std::uint64_t value = 0;

    [[nodiscard]] bool operator==(const AssetId&) const noexcept = default;
};

// xxHash64 (seed 0) of the lexically-normalised, forward-slash form of the
// path so the same logical asset hashes identically across platforms.
[[nodiscard]] AssetId asset_id_from_path(std::string_view relative_path);
// The id of an asset by identity (docs/design/asset-db.md D5): xxHash64 of the
// GUID's 16 bytes followed by `sub` (a glTF's `#mesh0`, `#anim1`, ...; empty for
// the file itself). A move or rename keeps the GUID, so it keeps the id.
[[nodiscard]] AssetId asset_id_from_guid(const asset_db::Guid& guid, std::string_view sub = {});
// The canonical key the id hashes: lexically normal, forward slashes.
[[nodiscard]] std::string canonical_asset_key(std::string_view relative_path);

// Lifecycle of a slot. `loading` is reserved for the Phase 6 async path; the
// synchronous loader transitions not_loaded -> loaded or not_loaded -> failed.
enum class AssetState : std::uint8_t { not_loaded, loading, loaded, failed };

// Shared storage backing every handle to a given asset. The manager owns one
// slot per (type, id); handles hold a shared_ptr to it, so the asset lives as
// long as either the cache or any outstanding handle references it. `value` is
// meaningful only once `state == loaded`; until then (or on failure) a handle
// resolves to `fallback`, the per-type default shared by every unloaded slot.
// Sharing the default by pointer — rather than copying it into each slot — also
// lets move-only assets (e.g. a MeshAsset owning GpuBuffers) be cached.
template <typename T>
struct AssetSlot {
    AssetId id{};
    asset_db::Guid guid; // of the file this slot's asset comes from; null: identified by path
    std::string key; // canonical_asset_key of the path it was loaded as (invalidate)
    std::atomic<AssetState> state{AssetState::not_loaded};
    T value{};
    std::shared_ptr<const T> fallback;
};

// Ref-counted, nullable handle to an asset of type T. Copyable and cheap.
// Dereferencing a handle returned by the manager yields the loaded asset, or
// the per-type default while the asset is not yet loaded / failed to load.
// A default-constructed (null) handle must not be dereferenced — check valid().
template <typename T>
class AssetHandle {
public:
    AssetHandle() = default;
    explicit AssetHandle(std::shared_ptr<AssetSlot<T>> slot) noexcept
        : slot_(std::move(slot)) {}

    // Works on a handle to an incomplete T (components.hpp only names the GPU
    // assets): the explicit conversion does not instantiate AssetSlot<T>, a
    // comparison with nullptr would (ADL over the template arguments).
    [[nodiscard]] bool valid() const noexcept { return static_cast<bool>(slot_); }
    [[nodiscard]] explicit operator bool() const noexcept { return valid(); }

    [[nodiscard]] AssetId id() const noexcept { return slot_ ? slot_->id : AssetId{}; }
    [[nodiscard]] AssetState state() const noexcept {
        return slot_ ? slot_->state.load(std::memory_order_acquire) : AssetState::not_loaded;
    }
    [[nodiscard]] bool is_loaded() const noexcept { return state() == AssetState::loaded; }

    // Precondition: valid(). Returns the loaded asset, else the per-type default.
    [[nodiscard]] const T& operator*() const noexcept { return resolve(); }
    [[nodiscard]] const T* operator->() const noexcept { return &resolve(); }

private:
    [[nodiscard]] const T& resolve() const noexcept {
        return slot_->state.load(std::memory_order_acquire) == AssetState::loaded
                   ? slot_->value
                   : *slot_->fallback;
    }

    std::shared_ptr<AssetSlot<T>> slot_;
};

// What the manager does to every cache whatever its type.
class AssetCacheBase {
public:
    AssetCacheBase() = default;
    AssetCacheBase(const AssetCacheBase&) = delete;
    AssetCacheBase& operator=(const AssetCacheBase&) = delete;
    virtual ~AssetCacheBase() = default;
    // Forgets the slots whose key is `key` or `key#...` (a file's sub-assets:
    // a glTF's meshes, textures, clips). Handles keep their slot.
    virtual std::size_t forget(std::string_view key) = 0;
    // Forgets the slots whose asset comes from the file with this GUID.
    virtual std::size_t forget_guid(const asset_db::Guid& guid) = 0;

protected:
    AssetCacheBase(AssetCacheBase&&) = default;
    AssetCacheBase& operator=(AssetCacheBase&&) = default;
};

// Per-type cache: maps AssetId -> slot, plus the shared default asset that
// unloaded slots resolve to. Held behind AssetCacheBase in the manager (see
// AssetManager::cache_for).
template <typename T>
class AssetCache final : public AssetCacheBase {
public:
    void set_default(T value) { default_ = std::make_shared<const T>(std::move(value)); }

    // The shared default, lazily materialised to a default-constructed T so a
    // handle is always dereferenceable even if no explicit default was set.
    [[nodiscard]] std::shared_ptr<const T> default_ptr() {
        if (!default_) default_ = std::make_shared<const T>();
        return default_;
    }

    [[nodiscard]] std::shared_ptr<AssetSlot<T>> find(AssetId id) const {
        const auto it = slots_.find(id.value);
        return it == slots_.end() ? nullptr : it->second;
    }
    void insert(std::shared_ptr<AssetSlot<T>> slot) { slots_[slot->id.value] = std::move(slot); }

    [[nodiscard]] std::size_t size() const noexcept { return slots_.size(); }

    std::size_t forget(std::string_view key) override {
        return std::erase_if(slots_, [key](const auto& entry) {
            const std::string& k = entry.second->key;
            return k.size() >= key.size() && std::string_view(k).substr(0, key.size()) == key &&
                   (k.size() == key.size() || k[key.size()] == '#');
        });
    }

    std::size_t forget_guid(const asset_db::Guid& guid) override {
        return std::erase_if(slots_, [&guid](const auto& entry) { return entry.second->guid == guid; });
    }

private:
    std::unordered_map<std::uint64_t, std::shared_ptr<AssetSlot<T>>> slots_;
    std::shared_ptr<const T> default_;
};

// What an asset path resolves to: its id, and the GUID when the database knows it.
struct ResolvedId {
    AssetId        id;
    asset_db::Guid guid;
};

class AssetManager {
public:
    AssetManager() = default;

    // Identity from the asset database (ROADMAP E2.2): a path with a `.meta` gets
    // the id of its GUID, so a move or rename keeps it; a path outside the
    // database (generated `dynamic/<id>#<version>` meshes, engine data shipped
    // without metas) keeps the path hash. Without a database every id is the
    // path hash, as before. Attach before the first load.
    void attach_database(std::shared_ptr<asset_db::AssetDatabase> database);
    [[nodiscard]] const std::shared_ptr<asset_db::AssetDatabase>& database() const noexcept { return database_; }

    // The id (and GUID) a load of `relative_path` uses; lookups by id (`get`)
    // go through this too, so a caller holds the key it loaded with.
    [[nodiscard]] ResolvedId resolve_id(std::string_view relative_path) const;
    [[nodiscard]] AssetId id_for(std::string_view relative_path) const { return resolve_id(relative_path).id; }

    // Root that relative paths resolve against when handed to a loader. The
    // AssetId is computed from the relative path, independent of this root.
    void set_asset_root(std::filesystem::path root) { asset_root_ = std::move(root); }
    [[nodiscard]] const std::filesystem::path& asset_root() const noexcept { return asset_root_; }

    // Register the fallback asset returned while a T is unloaded or failed.
    template <typename T>
    void set_default(T value) {
        cache_for<T>().set_default(std::move(value));
    }

    // Synchronously load (or fetch the cached) asset at `relative_path`.
    //
    // Loader is any callable `(const std::filesystem::path& absolute)
    // -> std::expected<T, core::Error>`. On a cache hit the existing handle is
    // returned and the loader is not invoked. On a miss the slot is created
    // pre-filled with the default, the loader runs inline, and the slot
    // transitions to loaded (value replaced) or failed (default retained).
    // A failed slot is retried: loading its path again re-runs the loader
    // into the same slot, so a file that was missing or broken loads once it
    // is fixed, and every handle already holding the slot sees the result.
    template <typename T, typename Loader>
    AssetHandle<T> load(std::string_view relative_path, Loader&& loader) {
        AssetCache<T>& cache = cache_for<T>();
        const ResolvedId resolved = resolve_id(relative_path);
        const AssetId    id = resolved.id;
        std::shared_ptr<AssetSlot<T>> slot = cache.find(id);
        if (slot && slot->state.load(std::memory_order_acquire) != AssetState::failed) {
            return AssetHandle<T>(std::move(slot));
        }
        if (!slot) {
            slot = std::make_shared<AssetSlot<T>>();
            slot->id = id;
            slot->guid = resolved.guid;
            slot->key = canonical_asset_key(relative_path);
            slot->fallback = cache.default_ptr();
            cache.insert(slot);
        }

        const std::filesystem::path absolute = asset_root_ / std::filesystem::path(relative_path);
        std::expected<T, core::Error> result = std::forward<Loader>(loader)(absolute);
        if (result) {
            slot->value = std::move(*result);
            slot->state.store(AssetState::loaded, std::memory_order_release);
        } else {
            slot->state.store(AssetState::failed, std::memory_order_release);
        }
        return AssetHandle<T>(std::move(slot));
    }

    // Fetch a handle to an already-known asset, or a null handle if unknown.
    template <typename T>
    [[nodiscard]] AssetHandle<T> get(AssetId id) {
        if (auto slot = cache_for<T>().find(id)) return AssetHandle<T>(std::move(slot));
        return {};
    }

    template <typename T>
    [[nodiscard]] std::size_t count() {
        return cache_for<T>().size();
    }

    // Forgets every cached asset loaded as `path` or as one of its
    // sub-assets (`path#...`: a glTF's meshes, textures, materials,
    // skeletons, clips), so the next load reads the file again (#305).
    // Handles already held — entities spawned from the old file — keep their
    // data until they let go. Returns how many slots were forgotten.
    std::size_t invalidate(std::string_view path) {
        const std::string key = canonical_asset_key(path);
        std::size_t n = 0;
        for (auto& [tag, cache] : caches_) n += cache->forget(key);
        return n;
    }

    // The same by identity: forgets every cached asset that comes from the file
    // with this GUID, wherever it was loaded from (it may have moved since).
    std::size_t invalidate(const asset_db::Guid& guid) {
        std::size_t n = 0;
        for (auto& [tag, cache] : caches_) n += cache->forget_guid(guid);
        return n;
    }

    // A watched file changed (editor hot reload, asset.reload): the database
    // index is refreshed first, so the file's GUID is current (it may be new, or
    // the file may have moved), then everything cached from it is forgotten by
    // GUID and by path. Returns how many slots were forgotten.
    std::size_t source_changed(std::string_view path);

    // Records `file`'s size and modification time as the source of the
    // assets cached under `key`; when they differ from what the previous
    // call for `key` recorded, first forgets those assets (invalidate), so
    // the caller's loads read the file again. Every glTF instantiation calls
    // it, so a model overwritten on disk shows its new content when spawned
    // or loaded again (#305). Returns the number of slots forgotten.
    std::size_t refresh_source(std::string_view key, const std::filesystem::path& file);
    // The same keyed by GUID: a changed file forgets everything cached from the
    // asset, however it was loaded.
    std::size_t refresh_source(const asset_db::Guid& guid, const std::filesystem::path& file);

private:
    // Stable, RTTI-free per-type tag: the address of a unique static is distinct
    // for each instantiation and constant for the program's lifetime.
    template <typename T>
    static const void* type_tag() noexcept {
        static const char tag = 0;
        return &tag;
    }

    template <typename T>
    AssetCache<T>& cache_for() {
        const void* key = type_tag<T>();
        auto it = caches_.find(key);
        if (it == caches_.end()) {
            it = caches_.emplace(key, std::make_shared<AssetCache<T>>()).first;
        }
        return static_cast<AssetCache<T>&>(*it->second); // the tag names the type
    }

    struct SourceStamp {
        std::uintmax_t                  size = 0;
        std::filesystem::file_time_type time{};
    };

    std::filesystem::path asset_root_;
    std::shared_ptr<asset_db::AssetDatabase> database_;
    std::unordered_map<const void*, std::shared_ptr<AssetCacheBase>> caches_;
    std::unordered_map<std::string, SourceStamp> sources_; // by canonical key
};

} // namespace engine::asset
