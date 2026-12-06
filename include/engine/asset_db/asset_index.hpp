#pragma once

// The asset index: an immutable snapshot of every managed asset (path <-> GUID,
// kind) plus what the scan found wrong. Built once by a scan and published as a
// shared_ptr<const Index> (docs/design/asset-db.md D8), so loader threads read
// it without locks.

#include <cstddef>
#include <cstdint>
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
};

struct Diagnostic {
    enum class Severity : std::uint8_t { info, warning, error };
    Severity    severity = Severity::warning;
    std::string path;
    std::string message;
};

class Index {
public:
    // Sorts `entries` by path (byte order), `unmanaged` and the diagnostics
    // likewise, and builds the lookups. Entries with a repeated path key or GUID
    // must already have been resolved by the scan (a debug build asserts it).
    [[nodiscard]] static std::shared_ptr<const Index> build(std::vector<IndexEntry> entries,
                                                            std::vector<std::string> unmanaged,
                                                            std::vector<Diagnostic> diagnostics);

    [[nodiscard]] const std::vector<IndexEntry>& entries() const { return entries_; }
    [[nodiscard]] std::size_t size() const { return entries_.size(); }

    [[nodiscard]] const IndexEntry* find_guid(const Guid& guid) const;
    // By path, compared through path_key (so a case-only difference finds it).
    [[nodiscard]] const IndexEntry* find_path(std::string_view path) const;
    // An asset file that exists but has no meta yet.
    [[nodiscard]] bool is_unmanaged(std::string_view path) const;

    [[nodiscard]] const std::vector<std::string>& unmanaged() const { return unmanaged_; }
    [[nodiscard]] const std::vector<Diagnostic>&  diagnostics() const { return diagnostics_; }
    [[nodiscard]] std::size_t errors() const;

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
    std::uint64_t                                     hash_ = 0;
};

} // namespace engine::asset_db
