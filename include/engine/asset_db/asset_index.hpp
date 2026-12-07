#pragma once

// The asset index: an immutable snapshot of every managed asset (path <-> GUID,
// kind) plus what the scan found wrong. Built once by a scan and published as a
// shared_ptr<const Index> (docs/design/asset-db.md D8), so loader threads read
// it without locks.

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "engine/asset_db/asset_meta.hpp"
#include "engine/asset_db/guid.hpp"

namespace engine::asset_db {

struct IndexEntry {
    std::string path; // project-relative, generic separators
    Guid        guid;
    AssetType   type;
    // The GUID is not stored: this asset's meta duplicates another asset's (a
    // copy), and a scan that may not write reports a deterministic stand-in.
    // asset_mint on it (or a scan that repairs on disk) stores a fresh one.
    bool provisional = false;
    // From the engine's data root (the built-in assets, committed metas with
    // fixed GUIDs), not from the project. A project asset at the same path
    // shadows it for path lookups; it stays reachable by GUID.
    bool builtin = false;
};

struct Diagnostic {
    enum class Severity : std::uint8_t { info, warning, error };
    Severity    severity = Severity::warning;
    std::string path;
    std::string message;
    // The path was left out because it differs from another asset's only in case.
    bool        collision = false;
};

class Index {
public:
    // Sorts `entries` by path (byte order), `unmanaged` and the diagnostics
    // likewise, and builds the lookups. Entries with a repeated path key or GUID
    // must already have been resolved by the scan (a debug build asserts it).
    [[nodiscard]] static std::shared_ptr<const Index> build(std::vector<IndexEntry> entries,
                                                            std::vector<std::string> unmanaged,
                                                            std::vector<Diagnostic> diagnostics,
                                                            std::filesystem::path builtin_root = {});

    [[nodiscard]] const std::vector<IndexEntry>& entries() const { return entries_; }
    [[nodiscard]] std::size_t size() const { return entries_.size(); }

    [[nodiscard]] const IndexEntry* find_guid(const Guid& guid) const;
    // By path, compared through path_key (so a case-only difference finds it).
    // The project's asset wins over a built-in at the same path; a project file
    // that has no meta shadows the built-in too (nullptr: the file has no
    // identity, callers fall back to the path).
    [[nodiscard]] const IndexEntry* find_path(std::string_view path) const;
    // An asset file that exists but has no meta yet.
    [[nodiscard]] bool is_unmanaged(std::string_view path) const;

    [[nodiscard]] const std::vector<std::string>& unmanaged() const { return unmanaged_; }
    [[nodiscard]] const std::vector<Diagnostic>&  diagnostics() const { return diagnostics_; }
    [[nodiscard]] std::size_t errors() const;
    // The data root the built-in entries come from (empty: none).
    [[nodiscard]] const std::filesystem::path& builtin_root() const { return builtin_root_; }
    // Was `path` (exact spelling) left out of the index as a case-only collision?
    [[nodiscard]] bool is_collision(std::string_view path) const;

    // XXH64 over the canonical text of the entries (`path\tguid\ttype\n`, sorted):
    // equal trees give equal hashes on every platform. Diagnostics and
    // unmanaged files are not part of it.
    [[nodiscard]] std::uint64_t content_hash() const { return hash_; }

private:
    std::vector<IndexEntry>                           entries_;
    std::vector<std::string>                          unmanaged_;
    std::vector<Diagnostic>                           diagnostics_;
    std::unordered_map<Guid, std::uint32_t, GuidHash> by_guid_;
    std::unordered_map<std::string, std::uint32_t>    by_key_;
    std::unordered_map<std::string, std::uint32_t>    unmanaged_keys_;
    std::filesystem::path                             builtin_root_;
    std::uint64_t                                     hash_ = 0;
};

} // namespace engine::asset_db
