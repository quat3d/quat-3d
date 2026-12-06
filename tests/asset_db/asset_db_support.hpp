#pragma once

// Shared by the asset database tests: a deterministic GUID source and helpers
// to lay out a project and write metas by hand.

#include <cstdint>
#include <chrono>
#include <filesystem>
#include <system_error>
#include <string>

#include "engine/asset_db/asset_database.hpp"
#include "engine/asset_db/asset_meta.hpp"
#include "support/temp_project.hpp"

namespace quat::test {

// 0000...0001, 0000...0002, ... — stable across runs and platforms.
[[nodiscard]] inline engine::asset_db::GuidSource counting_guids(std::uint64_t first = 1) {
    return [next = first]() mutable { return engine::asset_db::Guid{0, next++}; };
}

[[nodiscard]] inline std::string meta_text(const engine::asset_db::Guid& guid, const std::string& kind) {
    return "{\"format\":1,\"guid\":\"" + engine::asset_db::guid_to_string(guid) + "\",\"kind\":\"" + kind + "\"}";
}

[[nodiscard]] inline engine::asset_db::Guid guid_n(std::uint64_t n) { return engine::asset_db::Guid{0xA5A5, n}; }

// A scan that does not touch the cache unless a test asks.
[[nodiscard]] inline engine::asset_db::ScanOptions plain_scan(engine::asset_db::GuidSource source = counting_guids()) {
    engine::asset_db::ScanOptions o;
    o.guid_source = std::move(source);
    return o;
}

} // namespace quat::test

namespace quat::test {

// Sets every file's mtime an hour into the past: the cache does not trust a meta
// changed within the last two seconds (it could be rewritten, unchanged in size,
// within one clock tick), so tests that exercise the warm path age their files.
inline void age_files(const std::filesystem::path& root, std::chrono::hours by = std::chrono::hours(1)) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const auto      then = fs::file_time_type::clock::now() - by;
    for (fs::recursive_directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec)) {
        if (it->is_regular_file(ec) && it->path().filename() != "assetdb.cache") fs::last_write_time(it->path(), then, ec);
    }
}

} // namespace quat::test
