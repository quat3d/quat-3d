#pragma once

// AssetDatabase (ROADMAP E2.1, docs/design/asset-db.md §5): the project's asset
// identities. Sidecar `.meta` files decide; the index is derived by scanning
// them and cached in `<project>/.quat/assetdb.cache` (gitignored: path, size,
// mtime, guid), so a warm start re-reads only the metas that changed. Deleting
// the cache loses nothing.
//
// Threading (D8): snapshot() is safe from any thread; it copies a shared_ptr
// (lock-free where the standard library has std::atomic<shared_ptr> or the
// atomic shared_ptr free functions, which is every supported toolchain) and
// never waits for a scan. scan() and mint() mutate and are serialised by an
// internal mutex (call them from the main thread); each publishes a new
// snapshot with one atomic store.

#include <chrono>
#include <cstddef>
#include <expected>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "engine/asset_db/asset_index.hpp"
#include "engine/asset_db/asset_index_file.hpp"
#include "engine/asset_db/guid.hpp"
#include "engine/core/error.hpp"

namespace engine::asset_db {

inline constexpr std::string_view k_cache_path = ".quat/assetdb.cache";

enum class DuplicateRepair : std::uint8_t {
    in_memory, // reported under a deterministic provisional GUID; nothing is written
    on_disk,   // a fresh random GUID is written into its meta (editor, startup scans)
    none,      // left out of the index with an error
};

struct ScanOptions {
    // Folders below the project root to scan; empty: asset::k_asset_roots that exist.
    std::vector<std::string> roots;
    // Create a `.meta` for every asset file that has none.
    bool mint_missing = false;
    // With mint_missing: which files get one (empty: all). A project migration
    // skips shaders and text files, which are not assets a game loads.
    std::function<bool(std::string_view path, AssetType type)> should_mint;
    // D7: a GUID found on two assets (a copied file brings its meta) stays with
    // one of them. What happens to the other:
    DuplicateRepair duplicates = DuplicateRepair::in_memory;
    // The engine's data root: its assets (metas with committed, fixed GUIDs) join
    // the index as built-ins, read-only (never minted, repaired or cached). Empty,
    // or the project root itself: none. A project asset at a built-in's path
    // shadows it; a GUID used by both a project asset and a built-in is an error
    // diagnostic naming both files, and the built-in is left out.
    std::filesystem::path builtin_root;
    bool use_cache = true;   // trust cached (size, mtime) instead of re-reading a meta
    bool write_cache = true; // read-only callers (remote methods, scripts) turn it off
    // A cached meta changed less than this long ago is read again next time: a
    // rewrite of the same size within one file-system clock tick would look
    // unchanged (git's "racily clean" rule). Tests that generate thousands of
    // files lower it.
    std::chrono::milliseconds cache_racy_window{2000};
    GuidSource guid_source;  // empty: random_guid
};

struct ScanStats {
    std::size_t files = 0;        // asset files and folders seen
    std::size_t metas_read = 0;   // parsed from disk
    std::size_t metas_cached = 0; // taken from the cache
    std::size_t minted = 0;
    std::size_t repaired = 0;     // duplicate GUIDs replaced
    double      milliseconds = 0;
};

// What a request names: a GUID, a path hint, or both (docs §4.2).
struct AssetRef {
    std::optional<Guid> guid;
    std::string         path; // may be empty
};

struct Resolution {
    enum class State : std::uint8_t {
        ok,         // found (the GUID, or a path-only reference to an existing asset)
        stale_hint, // found by GUID, the path hint names another (or no longer an) asset
        missing,    // neither the GUID nor the path is an asset
    };
    State               state = State::missing;
    std::optional<Guid> guid; // empty for a file that has no meta yet
    std::string         path; // the asset's current path (the hint when missing)
    bool                managed = false;
    AssetType           type;
};
[[nodiscard]] std::string_view state_name(Resolution::State state);

class AssetDatabase {
public:
    explicit AssetDatabase(std::filesystem::path project_root);
    ~AssetDatabase();
    AssetDatabase(const AssetDatabase&) = delete;
    AssetDatabase& operator=(const AssetDatabase&) = delete;

    [[nodiscard]] const std::filesystem::path& project_root() const { return root_; }

    // The latest index; never null (empty before the first scan).
    [[nodiscard]] std::shared_ptr<const Index> snapshot() const;

    // Walks the roots, builds a new index and publishes it. Problems with single
    // files are diagnostics in the index, not failures.
    [[nodiscard]] std::expected<ScanStats, core::Error> scan(const ScanOptions& options = {});

    // The player's path (D9): replaces the index with the records of a packaged
    // `assets.index`, no scan, no files read. Mutation as scan(): publishes a new
    // snapshot. read_meta has no `.meta` to read for such an entry.
    void adopt(const std::vector<PackagedAsset>& records);

    // Scans again with the roots and built-in root of the last scan, writing
    // nothing (no mint, no meta repair, no cache): what a file change or a remote
    // call needs to see the disk as it is now.
    [[nodiscard]] std::expected<ScanStats, core::Error> rescan();

    // Gives the asset file or folder at `path` a `.meta` (idempotent: an existing
    // valid meta's GUID is returned). The file must exist and be an asset kind.
    // On an asset whose GUID duplicates another's (provisional in the index) it
    // writes a fresh GUID: with scan(on_disk) this is the only call that writes
    // metas. A path that collides with another in case only is an error.
    [[nodiscard]] std::expected<Guid, core::Error> mint(std::string_view path, GuidSource source = {});

    // One asset (or folder) a move, trash, restore or duplicate touched. `guid` is
    // null for a file with no `.meta`.
    struct Moved {
        std::optional<Guid> guid;
        std::string         from;
        std::string         to;
    };

    // Moves or renames the asset file or folder `from` to `to` (project-relative,
    // both under the asset roots; `to` must not exist), carrying every `.meta`
    // with it: the file and its meta move both or neither, and a failure halfway
    // puts back what was moved. Because references are GUIDs nothing else is
    // rewritten. A file keeps its kind (`a.png` cannot become `a.wav`); a `.gltf`
    // that names external buffers or images cannot leave their folder (move the
    // folder instead). Folders move file by file (core::rename_confined), empty
    // ones included. Returns what moved: the asset itself or, for a folder,
    // every managed asset inside (and a folder's own `<folder>.meta`).
    [[nodiscard]] std::expected<std::vector<Moved>, core::Error> move(std::string_view from, std::string_view to);

    // Takes `path` (a file or folder, metas included) out of the project into
    // `.quat/trash/<trash_id>/`, so it can come back with restore(): the undoable
    // form of delete. `trash_id` is a short token (letters, digits, '-', '_').
    // The caller decides whether the asset is still referenced.
    [[nodiscard]] std::expected<std::vector<Moved>, core::Error> trash(std::string_view path, std::string_view trash_id);
    // Puts what trash() took back at its old path (which must be free again).
    [[nodiscard]] std::expected<std::vector<Moved>, core::Error> restore(std::string_view path, std::string_view trash_id);
    // Deletes `.quat/trash` (its contents are only useful for undo).
    void empty_trash();

    // Copies the asset file or folder `from` to `to`, giving every copied asset a
    // fresh GUID (its import settings are kept). Returns the new assets with the
    // source's path in `from` and the copy's GUID. `to` must not exist.
    [[nodiscard]] std::expected<std::vector<Moved>, core::Error> duplicate(std::string_view from, std::string_view to);
    // Replaces the asset's import settings with `import` (validated against its
    // kind's schema, stored as overrides of the defaults only: ROADMAP E2.4) and
    // rewrites its `.meta`. Returns the stored overrides and whether the file
    // changed; an unchanged result writes nothing. Errors: unknown GUID, a
    // provisional GUID (mint first), an invalid `import`, a write failure.
    struct SetImport {
        nlohmann::json import;
        bool           changed = false;
    };
    [[nodiscard]] std::expected<SetImport, core::Error> set_import(const Guid& guid, const nlohmann::json& import);

    [[nodiscard]] Resolution resolve(const AssetRef& ref) const;
    [[nodiscard]] std::optional<Guid> guid_of(std::string_view path) const;
    [[nodiscard]] std::optional<std::string> path_of(const Guid& guid) const;

    // The parsed meta of an indexed asset, read from disk (import settings live
    // there, the index keeps none).
    [[nodiscard]] std::expected<AssetMeta, core::Error> read_meta(const IndexEntry& entry) const;

private:
    [[nodiscard]] std::expected<ScanStats, core::Error> scan_locked(const ScanOptions& options);
    [[nodiscard]] std::expected<Guid, core::Error> reassign(const IndexEntry& entry, GuidSource source);
    void publish(std::shared_ptr<const Index> index);
    [[nodiscard]] bool in_roots(std::string_view path) const; // call with writers_ held

    std::filesystem::path    builtin_root_; // that of the last scan
    std::vector<std::string> roots_; // those of the last scan (default roots before the first)

    std::filesystem::path root_;
    mutable std::mutex    writers_;
    // Where assets moved in this session came from (case-folded old path -> GUID): a
    // scene loaded before the move still holds the old path, and saving it must write
    // the asset's GUID, not a path that names nothing. Only the miss path of resolve()
    // and guid_of() reads it.
    mutable std::mutex                                     aliases_mutex_;
    std::unordered_map<std::string, Guid>                  aliases_;
    [[nodiscard]] std::optional<Guid> alias_of(std::string_view path) const;
    void                              note_moved(const std::vector<Moved>& moved);
    // std::atomic<std::shared_ptr> where the standard library has it; otherwise
    // a tiny mutex around the pointer copy (never held while scanning).
    struct Cell;
    std::unique_ptr<Cell> cell_;
};

} // namespace engine::asset_db
