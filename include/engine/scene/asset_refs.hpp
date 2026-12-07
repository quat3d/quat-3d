#pragma once

// Asset references in scene data (ROADMAP E2.3, docs/design/asset-db.md D4 and
// §4.2). A component field that names an asset reads three spellings: a path
// string, "guid:<32 hex>", and the object {"guid": ..., "path": ...} that scene
// files (format 3) write. Resolution prefers the GUID: the asset database says
// where the asset is now; a path hint that no longer matches is a stale hint
// (the file moved: warned once, the GUID's current path is used); an asset that
// is not found keeps its hint and the loader falls back to the type's default
// asset. Components keep a plain path, so loaders are unchanged; the codec
// translates at the JSON boundary.
//
// The database and the report are ambient (a scope per thread), because the
// codec callbacks have no context parameter: scene load installs a scope with
// a report (warnings), scene save one that writes refs. With no database
// attached (unit tests, tools) a reference is its path hint, exactly as before.

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace engine::asset_db {
class AssetDatabase;
}

namespace engine::scene {

// One reference read from scene data.
struct AssetRefEvent {
    enum class State : std::uint8_t {
        ok,         // found (GUID, or a path with nothing to contradict it)
        stale_hint, // found by GUID (or the hint adopted a GUID): the path written was out of date
        missing,    // a GUID that no asset has and a hint that is no asset: the default asset is used
    };
    State       state = State::ok;
    std::string field;   // "audio_source.clip"
    std::string owner;   // "entities[3] 'Player'" (the loader names it), may be empty
    std::string guid;    // as written (empty: a bare path), or the asset's when only the path was written
    std::string written; // the path hint as written
    std::string path;    // the path the component holds now
};

// What a scope collected. Warnings are one line each, once per asset.
class AssetRefReport {
public:
    // Also keep `ok` references (the packager's scanner wants all of them).
    bool                      keep_ok = false;
    std::vector<AssetRefEvent> events;

    // The stale hints and missing assets as messages naming owner and field.
    [[nodiscard]] std::vector<std::string> warnings() const;
};

// The database references resolve against when no scope names one (the
// application sets it once at start-up; null clears it).
void set_default_asset_database(std::shared_ptr<asset_db::AssetDatabase> database);
[[nodiscard]] std::shared_ptr<asset_db::AssetDatabase> default_asset_database();

struct AssetRefScope; // defined in asset_refs.cpp

// The database a reference resolves against now: the innermost scope's, else the
// default one (null: none).
[[nodiscard]] std::shared_ptr<asset_db::AssetDatabase> active_asset_database();

// Names the entity being decoded on this thread's innermost scope (no scope: no-op).
void set_asset_ref_owner(std::string owner);

// Installs resolution context for this thread until destroyed; scopes nest.
class ScopedAssetRefs {
public:
    struct Options {
        std::shared_ptr<asset_db::AssetDatabase> database; // null: the default one
        AssetRefReport*                          report = nullptr;
        bool                                     write_refs = false; // encode {guid, path} (scene files)
    };
    explicit ScopedAssetRefs(Options options);
    // The default database, a report (may be null) and whether to write refs.
    ScopedAssetRefs(AssetRefReport* report, bool write_refs) : ScopedAssetRefs(Options{nullptr, report, write_refs}) {}
    ~ScopedAssetRefs();
    ScopedAssetRefs(const ScopedAssetRefs&) = delete;
    ScopedAssetRefs& operator=(const ScopedAssetRefs&) = delete;

    // Names the entity being decoded; events and warnings carry it.
    void set_owner(std::string owner);

private:
    AssetRefScope*                 previous_ = nullptr;
    std::unique_ptr<AssetRefScope> state_;
};

} // namespace engine::scene
