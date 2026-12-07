// AssetDatabase::scan (docs/design/asset-db.md D2, D7, D8), in phases: walk the
// roots, pick the candidates, drop case collisions, pair every asset with its
// `.meta`, settle duplicate GUIDs deterministically, report orphan metas,
// optionally mint what is missing, refresh the cache and publish the snapshot.

#include <algorithm>
#include <chrono>
#include <unordered_set>

#include "engine/asset/asset_kind.hpp"
#include "engine/asset_db/asset_database.hpp"
#include "engine/asset_db/meta_layout.hpp"
#include "engine/core/confined_file.hpp"
#include "engine/core/utf8_path.hpp"
#include "engine/core/xxhash64.hpp"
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

// An asset paired with its meta.
struct Loaded {
    IndexEntry  entry;
    bool        has_record = false; // `record` describes the meta as it is on disk
    CacheRecord record;
};

struct ScanState {
    const std::filesystem::path& root;
    const ScanOptions&           options;
    const std::vector<std::string>& roots; // the folders scanned in each data root
    GuidSource                   source;
    CacheFile                    cache;
    WalkResult                   walk;
    std::vector<Candidate>       candidates;
    std::unordered_set<std::string> every_path; // before case collisions are dropped
    std::vector<Loaded>          loaded;
    std::vector<std::string>     unmanaged;
    std::vector<Diagnostic>      diagnostics;
    std::unordered_set<Guid, GuidHash> taken;
    ScanStats                    stats;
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

// The GUID a copy is reported under when nothing may be written: a function of
// the old GUID and the path, so repeated scans agree.
[[nodiscard]] Guid provisional_guid(const Guid& old, std::string_view path, std::unordered_set<Guid, GuidHash>& taken) {
    for (std::uint64_t salt = 0;; ++salt) {
        const std::string key = guid_to_string(old) + '\0' + std::string(path) + '\0' + std::to_string(salt);
        const auto        bytes = std::as_bytes(std::span<const char>(key.data(), key.size()));
        const Guid        g{core::xxhash64(bytes, 1), core::xxhash64(bytes, 2)};
        if (!g.is_null() && taken.insert(g).second) return g;
    }
}

// ---- Phases ----------------------------------------------------------------------

// Asset files, and folders that carry a meta (Q2), by path.
[[nodiscard]] std::vector<Candidate> list_candidates(WalkResult& walk) {
    std::vector<Candidate> out;
    out.reserve(walk.files.size());
    for (std::string& f : walk.files) {
        const AssetType type{asset::asset_kind_from_extension(core::path_from_utf8(f)), false};
        out.push_back({std::move(f), type});
    }
    const FileExists has_meta = [&walk](std::string_view p) { return walk.metas.contains(std::string(p)); };
    for (std::string& d : walk.folders) {
        if (is_asset_folder(d, has_meta)) out.push_back({std::move(d), AssetType{asset::AssetKind::other, true}});
    }
    std::sort(out.begin(), out.end(), [](const Candidate& a, const Candidate& b) { return a.path < b.path; });
    return out;
}

void pick_candidates(ScanState& s) {
    s.candidates = list_candidates(s.walk);
    s.stats.files = s.candidates.size();
    s.every_path.reserve(s.candidates.size());
    for (const Candidate& c : s.candidates) s.every_path.insert(c.path);
}

// Case-only collisions: the first path (byte order) keeps the name.
void drop_case_collisions(ScanState& s) {
    std::unordered_map<std::string, std::string> first_by_key;
    first_by_key.reserve(s.candidates.size());
    std::vector<Candidate> kept;
    kept.reserve(s.candidates.size());
    for (Candidate& c : s.candidates) {
        const auto [it, inserted] = first_by_key.emplace(path_key(c.path), c.path);
        if (inserted) {
            kept.push_back(std::move(c));
        } else {
            s.diagnostics.push_back({Severity::error, c.path,
                                     "path differs from '" + it->second + "' only in case; on a case-insensitive "
                                     "volume they are one file. Left out of the index: rename one of them",
                                     /*collision=*/true});
        }
    }
    s.candidates = std::move(kept);
}

// Each candidate's meta: from the cache when its size and mtime still match,
// else read and parsed.
void pair_metas(ScanState& s) {
    s.loaded.reserve(s.candidates.size());
    for (const Candidate& c : s.candidates) {
        const std::string meta_path = meta_path_for(c.path);
        const auto        meta_it = s.walk.metas.find(meta_path);
        if (meta_it == s.walk.metas.end()) {
            s.unmanaged.push_back(c.path);
            continue;
        }
        const MetaStat stat = meta_it->second;
        Loaded         item;
        item.entry.path = c.path;
        const auto cached = s.cache.records.find(c.path);
        if (cached != s.cache.records.end() && cached->second.size == stat.size && cached->second.mtime == stat.mtime &&
            type_matches(c.type, cached->second.type)) {
            item.entry.guid = cached->second.guid;
            item.entry.type = cached->second.type;
            ++s.stats.metas_cached;
        } else {
            auto bytes = core::read_confined(s.root, meta_path, k_meta_max_bytes);
            if (!bytes) {
                s.diagnostics.push_back({Severity::error, meta_path, read_failure(bytes.error())});
                continue;
            }
            auto meta = parse_meta(*bytes, c.type);
            if (!meta) {
                s.diagnostics.push_back({Severity::error, meta_path, meta.error().message});
                continue;
            }
            item.entry.guid = meta->guid;
            item.entry.type = meta->type;
            ++s.stats.metas_read;
        }
        item.has_record = true;
        item.record = CacheRecord{stat.size, stat.mtime, item.entry.guid, item.entry.type};
        s.loaded.push_back(std::move(item));
    }
}

// D7. The asset still at the path the cache knew for a GUID keeps it, else the
// earliest path (byte order); every other holder is a "loser", handled in path
// order so the result does not depend on the walk order. Without the cache the
// earliest path wins: after `cp a/orig.glb* a/copy.glb*` and a lost cache, the
// copy keeps the GUID (file mtimes are no reliable tiebreak: git resets them).
void resolve_duplicates(ScanState& s) {
    s.taken.reserve(s.loaded.size() * 2);
    std::unordered_set<Guid, GuidHash> repeated;
    for (const Loaded& item : s.loaded) {
        if (!s.taken.insert(item.entry.guid).second) repeated.insert(item.entry.guid);
    }
    if (repeated.empty()) return;
    std::unordered_map<Guid, std::vector<std::size_t>, GuidHash> groups; // in path order
    for (std::size_t i = 0; i < s.loaded.size(); ++i) {
        if (repeated.contains(s.loaded[i].entry.guid)) groups[s.loaded[i].entry.guid].push_back(i);
    }
    std::vector<std::size_t>                     losers;
    std::unordered_map<std::size_t, std::string> winner_path;
    for (const auto& [guid, holders] : groups) {
        std::size_t winner = holders.front();
        for (const std::size_t h : holders) {
            const auto c = s.cache.records.find(s.loaded[h].entry.path);
            if (c != s.cache.records.end() && c->second.guid == guid) {
                winner = h;
                break;
            }
        }
        for (const std::size_t h : holders) {
            if (h == winner) continue;
            losers.push_back(h);
            winner_path[h] = s.loaded[winner].entry.path;
        }
    }
    std::sort(losers.begin(), losers.end());
    std::vector<bool> dropped(s.loaded.size(), false);
    for (const std::size_t i : losers) {
        Loaded&            item = s.loaded[i];
        const std::string  meta_path = meta_path_for(item.entry.path);
        const std::string& other = winner_path[i];
        const std::string  old_guid = guid_to_string(item.entry.guid);
        const auto         give_up = [&](const std::string& why) {
            dropped[i] = true;
            s.diagnostics.push_back({Severity::error, meta_path, why});
        };
        switch (s.options.duplicates) {
        case DuplicateRepair::none:
            give_up("GUID " + old_guid + " is also used by '" + other + "'; left out of the index");
            break;
        case DuplicateRepair::in_memory:
            item.entry.guid = provisional_guid(item.entry.guid, item.entry.path, s.taken);
            item.entry.provisional = true;
            item.has_record = false;
            s.diagnostics.push_back({Severity::warning, meta_path,
                                     "GUID " + old_guid + " is also used by '" + other + "' (a copy?): this asset is reported "
                                     "as " + guid_to_string(item.entry.guid) + ", which is not stored; asset_mint on it writes "
                                     "a fresh GUID"});
            break;
        case DuplicateRepair::on_disk: {
            auto bytes = core::read_confined(s.root, meta_path, k_meta_max_bytes);
            auto meta = bytes ? parse_meta(*bytes, item.entry.type) : std::unexpected(core::Error{read_failure(bytes.error())});
            if (!meta) {
                give_up(meta.error().message);
                break;
            }
            meta->guid = fresh_guid(s.source, s.taken);
            const std::string text = serialize_meta(*meta);
            if (auto ok = core::write_confined(s.root, meta_path, bytes_of(text)); !ok) {
                give_up("GUID " + old_guid + " is also used by '" + other + "' and the meta cannot be rewritten: " +
                        ok.error().message);
                break;
            }
            item.entry.guid = meta->guid;
            item.has_record = false; // the file just changed; the next scan stats it
            ++s.stats.repaired;
            s.diagnostics.push_back({Severity::warning, meta_path,
                                     "copied meta: GUID " + old_guid + " belongs to '" + other + "'; this asset now has " +
                                     guid_to_string(meta->guid)});
            break;
        }
        }
    }
    std::size_t kept = 0;
    for (std::size_t i = 0; i < s.loaded.size(); ++i) {
        if (dropped[i]) continue;
        if (kept != i) s.loaded[kept] = std::move(s.loaded[i]); // never self-move
        ++kept;
    }
    s.loaded.resize(kept);
}

// A meta whose asset is gone (deleted, or moved without its meta). A path left
// out as a case collision still has its file, so it is not an orphan.
void report_orphans(ScanState& s) {
    std::vector<const std::string*> orphans;
    for (const auto& [meta_path, stat] : s.walk.metas) {
        if (!s.every_path.contains(asset_path_of_meta(meta_path))) orphans.push_back(&meta_path);
    }
    std::sort(orphans.begin(), orphans.end(), [](const auto* a, const auto* b) { return *a < *b; });
    for (const std::string* m : orphans) {
        s.diagnostics.push_back({Severity::warning, *m, "meta without its file (the file was deleted, or moved without its meta)"});
    }
}

// Unmanaged candidates are files: a folder is a candidate only with a meta.
void mint_missing(ScanState& s, std::vector<IndexEntry>& entries) {
    std::vector<std::string> still;
    for (std::string& path : s.unmanaged) {
        AssetMeta meta;
        meta.type = AssetType{asset::asset_kind_from_extension(core::path_from_utf8(path)), false};
        if (s.options.should_mint && !s.options.should_mint(path, meta.type)) {
            still.push_back(std::move(path));
            continue;
        }
        meta.guid = fresh_guid(s.source, s.taken);
        const std::string text = serialize_meta(meta);
        if (auto ok = core::write_confined(s.root, meta_path_for(path), bytes_of(text)); !ok) {
            s.diagnostics.push_back({Severity::error, meta_path_for(path), "cannot mint: " + ok.error().message});
            still.push_back(std::move(path));
            continue;
        }
        entries.push_back({std::move(path), meta.guid, meta.type, false});
        ++s.stats.minted;
    }
    s.unmanaged = std::move(still);
}

// The engine's data root (docs/design/asset-db.md D5, Q4): its assets carry
// committed metas with fixed GUIDs. Read-only: nothing is minted, repaired or
// cached, and an asset without a meta there simply has no identity (callers use
// its path). A GUID that a project asset already has (a built-in copied into the
// project with its meta) is an error naming both files; the built-in is left out.
void add_builtins(ScanState& s, std::vector<IndexEntry>& entries) {
    std::unordered_map<Guid, std::string, GuidHash> owner;
    owner.reserve(entries.size());
    for (const IndexEntry& e : entries) owner.emplace(e.guid, "project '" + e.path + "'");
    const std::filesystem::path& root = s.options.builtin_root;
    WalkResult                   walk = walk_roots(root, s.roots);
    for (Diagnostic& d : walk.diagnostics) s.diagnostics.push_back(std::move(d));
    for (const Candidate& c : list_candidates(walk)) {
        const std::string meta_path = meta_path_for(c.path);
        if (!walk.metas.contains(meta_path)) continue;
        auto bytes = core::read_confined(root, meta_path, k_meta_max_bytes);
        if (!bytes) {
            s.diagnostics.push_back({Severity::error, "engine:" + meta_path, read_failure(bytes.error())});
            continue;
        }
        auto meta = parse_meta(*bytes, c.type);
        if (!meta) {
            s.diagnostics.push_back({Severity::error, "engine:" + meta_path, meta.error().message});
            continue;
        }
        const auto [it, fresh] = owner.emplace(meta->guid, "engine '" + c.path + "'");
        if (!fresh) {
            s.diagnostics.push_back({Severity::error, "engine:" + meta_path,
                                     "GUID " + guid_to_string(meta->guid) + " is used by " + it->second + " and by the engine's '" +
                                         c.path + "'; the built-in is left out of the index"});
            continue;
        }
        entries.push_back({c.path, meta->guid, meta->type, false, true});
    }
}

// Entries whose meta changed within the racy window are left out (a rewrite
// with the same size in the same tick would look unchanged), as git does for
// racily-clean entries. An unchanged cache is not rewritten.
void refresh_cache(ScanState& s, std::unordered_map<std::string, CacheRecord>& records) {
    const auto now = Clock::now().time_since_epoch().count();
    const auto slack = std::chrono::duration_cast<Clock::duration>(s.options.cache_racy_window).count();
    std::erase_if(records, [&](const auto& r) { return r.second.mtime > now - slack; });
    if (records.empty() && s.cache.bytes.empty()) return;
    const std::string text = serialize_cache(records);
    if (text == s.cache.bytes) return;
    if (auto ok = core::write_confined(s.root, k_cache_path, bytes_of(text)); !ok) {
        s.diagnostics.push_back({Severity::info, std::string(k_cache_path),
                                 "cannot write the scan cache (the next scan reads every meta): " + ok.error().message});
    }
}

} // namespace

std::expected<ScanStats, core::Error> AssetDatabase::scan(const ScanOptions& options) {
    const std::scoped_lock lock(writers_);
    return scan_locked(options);
}

std::expected<ScanStats, core::Error> AssetDatabase::rescan() {
    const std::scoped_lock lock(writers_);
    ScanOptions            options;
    options.roots = roots_;
    options.builtin_root = builtin_root_;
    options.write_cache = false;
    options.duplicates = DuplicateRepair::in_memory;
    return scan_locked(options);
}

std::expected<ScanStats, core::Error> AssetDatabase::scan_locked(const ScanOptions& options) {
    const auto started = std::chrono::steady_clock::now();
    builtin_root_ = options.builtin_root;
    if (!options.roots.empty()) {
        roots_ = options.roots;
    } else {
        roots_.clear();
        for (const std::string_view r : asset::k_asset_roots) roots_.emplace_back(r);
    }
    ScanState s{root_, options, roots_, options.guid_source ? options.guid_source : GuidSource(random_guid),
                options.use_cache ? load_cache(root_) : CacheFile{}, walk_roots(root_, roots_), {}, {}, {}, {}, {}, {}, {}};
    s.diagnostics = std::move(s.walk.diagnostics);

    pick_candidates(s);
    drop_case_collisions(s);
    pair_metas(s);
    resolve_duplicates(s);
    report_orphans(s);

    std::vector<IndexEntry>                      entries;
    std::unordered_map<std::string, CacheRecord> records;
    entries.reserve(s.loaded.size() + (options.mint_missing ? s.unmanaged.size() : 0));
    for (Loaded& item : s.loaded) {
        if (item.has_record) records.emplace(item.entry.path, item.record);
        entries.push_back(std::move(item.entry));
    }
    if (options.mint_missing) mint_missing(s, entries);
    std::filesystem::path builtin_root;
    if (!options.builtin_root.empty()) {
        std::error_code same_ec;
        if (!std::filesystem::equivalent(options.builtin_root, root_, same_ec) && std::filesystem::is_directory(options.builtin_root, same_ec)) {
            builtin_root = options.builtin_root;
            add_builtins(s, entries);
        }
    }
    if (options.write_cache) refresh_cache(s, records);

    publish(Index::build(std::move(entries), std::move(s.unmanaged), std::move(s.diagnostics), std::move(builtin_root)));
    s.stats.milliseconds = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
    return s.stats;
}

} // namespace engine::asset_db
