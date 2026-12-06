#include "engine/asset_db/asset_index.hpp"

#include <algorithm>
#include <cassert>
#include <cstddef>

#include "engine/asset_db/meta_layout.hpp"
#include "engine/core/xxhash64.hpp"

namespace engine::asset_db {

std::shared_ptr<const Index> Index::build(std::vector<IndexEntry> entries, std::vector<std::string> unmanaged,
                                          std::vector<Diagnostic> diagnostics,
                                          std::filesystem::path builtin_root) {
    auto index = std::make_shared<Index>();
    const auto by_path = [](const auto& a, const auto& b) { return a.path < b.path; };
    // Project assets before built-ins at one path: the first becomes the path's entry.
    std::sort(entries.begin(), entries.end(), [](const IndexEntry& a, const IndexEntry& b) {
        return a.path != b.path ? a.path < b.path : a.builtin < b.builtin;
    });
    std::sort(unmanaged.begin(), unmanaged.end());
    std::stable_sort(diagnostics.begin(), diagnostics.end(), by_path);
    index->entries_ = std::move(entries);
    index->unmanaged_ = std::move(unmanaged);
    index->diagnostics_ = std::move(diagnostics);
    index->builtin_root_ = std::move(builtin_root);

    index->by_guid_.reserve(index->entries_.size());
    index->by_key_.reserve(index->entries_.size());
    std::string canonical;
    for (std::size_t i = 0; i < index->entries_.size(); ++i) {
        const IndexEntry& e = index->entries_[i];
        [[maybe_unused]] const bool new_guid = index->by_guid_.emplace(e.guid, static_cast<std::uint32_t>(i)).second;
        [[maybe_unused]] const bool new_key = index->by_key_.emplace(path_key(e.path), static_cast<std::uint32_t>(i)).second;
        assert(new_guid && (new_key || e.builtin) && "the scan resolves duplicate GUIDs and case collisions first");
        canonical += e.path;
        canonical += '\t';
        canonical += guid_to_string(e.guid);
        canonical += '\t';
        canonical += type_name(e.type);
        if (e.builtin) canonical += "\tbuiltin";
        canonical += '\n';
    }
    index->unmanaged_keys_.reserve(index->unmanaged_.size());
    for (std::size_t i = 0; i < index->unmanaged_.size(); ++i) {
        index->unmanaged_keys_.emplace(path_key(index->unmanaged_[i]), static_cast<std::uint32_t>(i));
    }
    index->hash_ = core::xxhash64(std::as_bytes(std::span<const char>(canonical.data(), canonical.size())));
    return index;
}

const IndexEntry* Index::find_guid(const Guid& guid) const {
    const auto it = by_guid_.find(guid);
    return it == by_guid_.end() ? nullptr : &entries_[it->second];
}

const IndexEntry* Index::find_path(std::string_view path) const {
    const std::string key = path_key(path);
    const auto        it = by_key_.find(key);
    if (it == by_key_.end()) return nullptr;
    const IndexEntry& e = entries_[it->second];
    if (e.builtin && unmanaged_keys_.contains(key)) return nullptr; // a project file shadows it
    return &e;
}

bool Index::is_unmanaged(std::string_view path) const {
    return unmanaged_keys_.contains(path_key(path));
}

bool Index::is_collision(std::string_view path) const {
    const auto it = std::lower_bound(diagnostics_.begin(), diagnostics_.end(), path,
                                     [](const Diagnostic& d, std::string_view p) { return d.path < p; });
    for (auto d = it; d != diagnostics_.end() && d->path == path; ++d) {
        if (d->collision) return true;
    }
    return false;
}

std::size_t Index::errors() const {
    return static_cast<std::size_t>(std::count_if(diagnostics_.begin(), diagnostics_.end(), [](const Diagnostic& d) {
        return d.severity == Diagnostic::Severity::error;
    }));
}

} // namespace engine::asset_db
