// AssetDatabase::scan (docs/design/asset-db.md D2, D7, D8): walk the roots,
// pair every asset with its `.meta`, resolve case collisions and duplicate
// GUIDs deterministically, optionally mint what is missing, publish the
// snapshot and refresh the cache.

#include <algorithm>
#include <chrono>
#include <unordered_set>

#include "engine/asset/asset_kind.hpp"
#include "engine/asset_db/asset_database.hpp"
#include "engine/asset_db/meta_layout.hpp"
#include "engine/core/confined_file.hpp"
#include "engine/core/utf8_path.hpp"
#include "scan_cache.hpp"
#include "scan_walk.hpp"

namespace engine::asset_db {

namespace {

using Severity = Diagnostic::Severity;
using Clock = std::filesystem::file_time_type::clock;

struct Candidate {
    std::string path;
    AssetType   type;
};

[[nodiscard]] std::span<const std::byte> bytes_of(const std::string& text) {
    return std::as_bytes(std::span<const char>(text.data(), text.size()));
}

[[nodiscard]] std::string read_failure(const core::ConfinedError& e) {
    using Kind = core::ConfinedError::Kind;
    switch (e.kind) {
    case Kind::escapes: return "the meta is a link that leaves the project";
    case Kind::too_large: return "the meta is larger than " + std::to_string(k_meta_max_bytes) + " bytes";
    case Kind::not_regular: return "the meta is not a regular file";
    default: return "cannot read the meta: " + e.message;
    }
}

[[nodiscard]] Guid fresh_guid(const GuidSource& source, std::unordered_set<Guid, GuidHash>& taken) {
    for (;;) {
        const Guid g = source();
        if (!g.is_null() && taken.insert(g).second) return g;
    }
}

} // namespace

std::expected<ScanStats, core::Error> AssetDatabase::scan(const ScanOptions& options) {
    const std::scoped_lock lock(writers_);
    const auto             started = std::chrono::steady_clock::now();
    ScanStats              stats;
    const GuidSource       source = options.guid_source ? options.guid_source : GuidSource(random_guid);

    if (!options.roots.empty()) {
        roots_ = options.roots;
    } else {
        roots_.clear();
        for (const std::string_view r : asset::k_asset_roots) roots_.emplace_back(r);
    }
    std::vector<Diagnostic> diagnostics;
    CacheFile               cache = options.use_cache ? load_cache(root_) : CacheFile{};
    WalkResult              walk = walk_roots(root_, roots_);
    diagnostics = std::move(walk.diagnostics);

    // ---- Candidates: asset files, and folders that carry a meta (Q2) ----------
    std::vector<Candidate> candidates;
    candidates.reserve(walk.files.size());
    for (std::string& f : walk.files) {
        const AssetType type{asset::asset_kind_from_extension(core::path_from_utf8(f)), false};
        candidates.push_back({std::move(f), type});
    }
    const FileExists has_meta = [&walk](std::string_view p) { return walk.metas.contains(std::string(p)); };
    for (std::string& d : walk.folders) {
        if (is_asset_folder(d, has_meta)) candidates.push_back({std::move(d), AssetType{asset::AssetKind::other, true}});
    }
    std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) { return a.path < b.path; });
    stats.files = candidates.size();

    // ---- Case-only collisions: the first path (byte order) keeps the name ----
    {
        std::unordered_map<std::string, std::string> first_by_key;
        first_by_key.reserve(candidates.size());
        std::vector<Candidate> kept;
        kept.reserve(candidates.size());
        for (Candidate& c : candidates) {
            const auto [it, inserted] = first_by_key.emplace(path_key(c.path), c.path);
            if (inserted) {
                kept.push_back(std::move(c));
            } else {
                diagnostics.push_back({Severity::error, c.path,
                                       "path differs from '" + it->second + "' only in case; on a case-insensitive "
                                       "volume they are one file. Left out of the index: rename one of them"});
            }
        }
        candidates = std::move(kept);
    }

    // ---- Pair each candidate with its meta -------------------------------------
    struct Loaded {
        IndexEntry  entry;
        bool        has_record = false;
        CacheRecord record;
    };
    std::vector<Loaded>      loaded;
    std::vector<std::string> unmanaged;
    loaded.reserve(candidates.size());
    for (const Candidate& c : candidates) {
        const std::string meta_path = meta_path_for(c.path);
        const auto        meta_it = walk.metas.find(meta_path);
        if (meta_it == walk.metas.end()) {
            unmanaged.push_back(c.path);
            continue;
        }
        const MetaStat stat = meta_it->second;
        Loaded         item;
        item.entry.path = c.path;
        const auto cached = cache.records.find(c.path);
        if (cached != cache.records.end() && cached->second.size == stat.size && cached->second.mtime == stat.mtime &&
            type_matches(c.type, cached->second.type)) {
            item.entry.guid = cached->second.guid;
            item.entry.type = cached->second.type;
            ++stats.metas_cached;
        } else {
            auto bytes = core::read_confined(root_, meta_path, k_meta_max_bytes);
            if (!bytes) {
                diagnostics.push_back({Severity::error, meta_path, read_failure(bytes.error())});
                continue;
            }
            auto meta = parse_meta(*bytes, c.type);
            if (!meta) {
                diagnostics.push_back({Severity::error, meta_path, meta.error().message});
                continue;
            }
            item.entry.guid = meta->guid;
            item.entry.type = meta->type;
            ++stats.metas_read;
        }
        item.has_record = true;
        item.record = CacheRecord{stat.size, stat.mtime, item.entry.guid, item.entry.type};
        loaded.push_back(std::move(item));
    }

    // ---- Duplicate GUIDs (D7) ------------------------------------------------------
    // The asset still at the path the cache knew for the GUID keeps it, else the
    // earliest path; every other holder gets a fresh GUID, in path order, so the
    // result does not depend on the walk order.
    std::unordered_set<Guid, GuidHash> taken;
    taken.reserve(loaded.size() * 2);
    std::unordered_set<Guid, GuidHash> repeated;
    for (const Loaded& item : loaded) {
        if (!taken.insert(item.entry.guid).second) repeated.insert(item.entry.guid);
    }
    std::unordered_map<Guid, std::vector<std::size_t>, GuidHash> groups; // in path order
    if (!repeated.empty()) {
        for (std::size_t i = 0; i < loaded.size(); ++i) {
            if (repeated.contains(loaded[i].entry.guid)) groups[loaded[i].entry.guid].push_back(i);
        }
    }
    std::vector<bool>        dropped(loaded.size(), false);
    std::vector<std::size_t> losers;
    std::unordered_map<std::size_t, std::string> winner_path;
    for (const auto& [guid, holders] : groups) {
        std::size_t winner = holders.front();
        for (const std::size_t h : holders) {
            const auto c = cache.records.find(loaded[h].entry.path);
            if (c != cache.records.end() && c->second.guid == guid) {
                winner = h;
                break;
            }
        }
        for (const std::size_t h : holders) {
            if (h == winner) continue;
            losers.push_back(h);
            winner_path[h] = loaded[winner].entry.path;
        }
    }
    std::sort(losers.begin(), losers.end());
    for (const std::size_t i : losers) {
        Loaded&           item = loaded[i];
        const std::string meta_path = meta_path_for(item.entry.path);
        const std::string& other = winner_path[i];
        const std::string  old_guid = guid_to_string(item.entry.guid);
        if (!options.repair_duplicates) {
            dropped[i] = true;
            diagnostics.push_back({Severity::error, meta_path,
                                   "GUID " + old_guid + " is also used by '" + other + "'; left out of the index "
                                   "(scan with repair to give it a new GUID)"});
            continue;
        }
        auto bytes = core::read_confined(root_, meta_path, k_meta_max_bytes);
        auto meta = bytes ? parse_meta(*bytes, item.entry.type) : std::unexpected(core::Error{read_failure(bytes.error())});
        if (!meta) {
            dropped[i] = true;
            diagnostics.push_back({Severity::error, meta_path, meta.error().message});
            continue;
        }
        meta->guid = fresh_guid(source, taken);
        const std::string text = serialize_meta(*meta);
        if (auto ok = core::write_confined(root_, meta_path, bytes_of(text)); !ok) {
            dropped[i] = true;
            diagnostics.push_back({Severity::error, meta_path,
                                   "GUID " + old_guid + " is also used by '" + other + "' and the meta cannot be "
                                   "rewritten: " + ok.error().message});
            continue;
        }
        item.entry.guid = meta->guid;
        item.has_record = false; // the file just changed; the next scan stats it
        ++stats.repaired;
        diagnostics.push_back({Severity::warning, meta_path,
                               "copied meta: GUID " + old_guid + " belongs to '" + other + "'; this asset now has " +
                               guid_to_string(meta->guid)});
    }

    // ---- Orphan metas ----------------------------------------------------------------
    {
        std::unordered_set<std::string> candidate_paths;
        candidate_paths.reserve(candidates.size());
        for (const Candidate& c : candidates) candidate_paths.insert(c.path);
        std::vector<const std::string*> orphans;
        for (const auto& [meta_path, stat] : walk.metas) {
            if (!candidate_paths.contains(asset_path_of_meta(meta_path))) orphans.push_back(&meta_path);
        }
        std::sort(orphans.begin(), orphans.end(), [](const auto* a, const auto* b) { return *a < *b; });
        for (const std::string* m : orphans) {
            diagnostics.push_back({Severity::warning, *m, "meta without its file (the file was deleted, or moved without its meta)"});
        }
    }

    // ---- Mint what is missing ---------------------------------------------------------
    std::vector<IndexEntry> entries;
    entries.reserve(loaded.size() + (options.mint_missing ? unmanaged.size() : 0));
    std::unordered_map<std::string, CacheRecord> records;
    for (std::size_t i = 0; i < loaded.size(); ++i) {
        if (dropped[i]) continue;
        if (loaded[i].has_record) records.emplace(loaded[i].entry.path, loaded[i].record);
        entries.push_back(std::move(loaded[i].entry));
    }
    if (options.mint_missing) {
        std::vector<std::string> still;
        for (std::string& path : unmanaged) {
            AssetMeta meta; // unmanaged candidates are files: a folder is a candidate only with a meta
            meta.type = AssetType{asset::asset_kind_from_extension(core::path_from_utf8(path)), false};
            meta.guid = fresh_guid(source, taken);
            const std::string text = serialize_meta(meta);
            if (auto ok = core::write_confined(root_, meta_path_for(path), bytes_of(text)); !ok) {
                diagnostics.push_back({Severity::error, meta_path_for(path), "cannot mint: " + ok.error().message});
                still.push_back(std::move(path));
                continue;
            }
            entries.push_back({std::move(path), meta.guid, meta.type});
            ++stats.minted;
        }
        unmanaged = std::move(still);
    }

    // ---- Cache: entries whose meta changed within the racy window are left out
    // (a rewrite with the same size in the same tick would look unchanged), as
    // git does for racily-clean entries.
    if (options.write_cache) {
        const auto now = Clock::now().time_since_epoch().count();
        const auto slack = std::chrono::duration_cast<Clock::duration>(options.cache_racy_window).count();
        std::erase_if(records, [&](const auto& r) { return r.second.mtime > now - slack; });
        if (!records.empty() || !cache.bytes.empty()) {
            const std::string text = serialize_cache(records);
            if (text != cache.bytes) {
                if (auto ok = core::write_confined(root_, k_cache_path, bytes_of(text)); !ok) {
                    diagnostics.push_back({Severity::info, std::string(k_cache_path),
                                           "cannot write the scan cache (the next scan reads every meta): " + ok.error().message});
                }
            }
        }
    }

    publish(Index::build(std::move(entries), std::move(unmanaged), std::move(diagnostics)));
    stats.milliseconds = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
    return stats;
}

} // namespace engine::asset_db
