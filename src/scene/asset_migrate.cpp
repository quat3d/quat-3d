// Migrating scenes to asset references and finding referrers: see
// include/engine/scene/asset_migrate.hpp.

#include "engine/scene/asset_migrate.hpp"

#include <algorithm>
#include <set>
#include <charconv>
#include <system_error>
#include <utility>

#include <nlohmann/json.hpp>

#include "engine/asset/asset_kind.hpp"
#include "engine/asset_db/meta_layout.hpp"
#include "engine/core/confined_file.hpp"
#include "engine/core/utf8_path.hpp"
#include "engine/core/xxhash64.hpp"
#include "scene/asset_ref_walk.hpp"

namespace engine::scene {

namespace {

namespace fs = std::filesystem;
using nlohmann::ordered_json;

constexpr std::uint64_t k_max_scene_bytes = 256ULL << 20U;
constexpr std::uint64_t k_max_script_bytes = 4ULL << 20U;
constexpr std::size_t   k_max_files = 200'000; // directory entries walked

[[nodiscard]] std::vector<std::string> default_roots() {
    std::vector<std::string> out;
    for (const std::string_view r : asset::k_asset_roots) out.emplace_back(r);
    return out;
}

// Project-relative paths of the files under `roots` with extension `ext`
// (lower case, with the dot), sorted; hidden entries and symlinked folders are skipped.
[[nodiscard]] std::vector<std::string> list_files(const fs::path& project_root, const std::vector<std::string>& roots,
                                                  std::string_view ext, bool& truncated) {
    std::vector<std::string> out;
    std::size_t              visited = 0;
    std::string              base = core::path_to_generic_utf8(project_root);
    while (base.size() > 1 && base.back() == '/') base.pop_back();
    base += '/';
    for (const std::string& root : roots) {
        const fs::path  dir = project_root / core::path_from_utf8(root);
        std::error_code ec;
        if (!fs::is_directory(dir, ec)) continue;
        fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec);
        for (const fs::recursive_directory_iterator end; !ec && it != end; it.increment(ec)) {
            if (++visited > k_max_files) {
                truncated = true;
                break;
            }
            std::error_code type_ec;
            const std::string name = core::path_to_utf8(it->path().filename());
            if (name.empty() || name.front() == '.') {
                if (it->is_directory(type_ec)) it.disable_recursion_pending();
                continue;
            }
            if (it->is_symlink(type_ec) && it->is_directory(type_ec)) continue;
            if (!it->is_regular_file(type_ec) || type_ec) continue;
            std::string lower = core::path_to_utf8(it->path().extension());
            std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (lower != ext) continue;
            std::string rel = core::path_to_generic_utf8(it->path());
            out.push_back(rel.starts_with(base) ? rel.substr(base.size()) : std::move(rel));
        }
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

struct SceneText {
    std::string path;
    std::string text;
    ordered_json doc;
};

// Reads and parses `rel`; nullopt for a file that is not a scene document.
[[nodiscard]] std::optional<SceneText> read_scene(const fs::path& project_root, const std::string& rel, std::vector<std::string>* warnings) {
    auto bytes = core::read_confined(project_root, rel, k_max_scene_bytes);
    if (!bytes) {
        if (warnings != nullptr) warnings->push_back(rel + ": cannot read (" + bytes.error().message + ")");
        return std::nullopt;
    }
    SceneText out;
    out.path = rel;
    out.text.assign(reinterpret_cast<const char*>(bytes->data()), bytes->size());
    out.doc = ordered_json::parse(out.text, nullptr, /*allow_exceptions=*/false);
    if (out.doc.is_discarded()) return std::nullopt; // other JSON (data files) is none of ours
    const auto entities = out.doc.is_object() ? out.doc.find("entities") : out.doc.end();
    if (!out.doc.is_object() || entities == out.doc.end() || !entities->is_array()) return std::nullopt;
    return out;
}

// A slot's reference as written: GUID and path hint (relative to the field's folder).
struct Written {
    std::optional<asset_db::Guid> guid;
    std::string                   hint;
    bool                          valid = false;
};

[[nodiscard]] Written read_slot(const ordered_json& slot) {
    Written w;
    if (slot.is_string()) {
        const std::string& text = slot.get_ref<const std::string&>();
        if (text.starts_with("guid:")) {
            w.guid = asset_db::guid_from_string(std::string_view(text).substr(5), /*lenient=*/true);
            w.valid = w.guid.has_value();
        } else {
            w.hint = text;
            w.valid = true;
        }
        return w;
    }
    if (!slot.is_object()) return w;
    for (const auto& [key, value] : slot.items()) {
        if (key != "guid" && key != "path") return w; // not ours: leave it alone
        if (!value.is_string()) return w;
    }
    if (const auto g = slot.find("guid"); g != slot.end()) {
        w.guid = asset_db::guid_from_string(g->get_ref<const std::string&>(), /*lenient=*/true);
        if (!w.guid) return w;
    }
    if (const auto p = slot.find("path"); p != slot.end()) w.hint = p->get_ref<const std::string&>();
    w.valid = w.guid.has_value() || !w.hint.empty();
    return w;
}

[[nodiscard]] std::string strip(const std::string& path, std::string_view prefix) {
    return prefix.empty() ? path : (path.starts_with(prefix) ? path.substr(prefix.size()) : std::string());
}

// Rewrites one slot to {guid, path(current)}. 0: unchanged; 1: rewritten.
[[nodiscard]] int convert_slot(ordered_json& slot, const asset_db::AssetDatabase& db, std::string_view prefix,
                               const std::string& where, std::vector<std::string>& warnings) {
    const Written w = read_slot(slot);
    if (!w.valid) {
        warnings.push_back(where + ": not a reference this migration understands; left as it is");
        return 0;
    }
    asset_db::AssetRef ref;
    ref.guid = w.guid;
    if (!w.hint.empty()) ref.path = std::string(prefix) + w.hint;
    const asset_db::Resolution res = db.resolve(ref);
    if (res.state == asset_db::Resolution::State::missing) {
        if (w.guid) {
            warnings.push_back(where + ": asset " + asset_db::guid_to_string(*w.guid) + " (last path '" + w.hint +
                               "') was not found; left as it is");
        }
        return 0;
    }
    if (!res.guid) return 0; // a file with no meta (nothing to write)
    const std::string relative = strip(res.path, prefix);
    if (relative.empty()) {
        warnings.push_back(where + ": '" + res.path + "' is outside the folder this field is relative to; left as it is");
        return 0;
    }
    ordered_json value = ordered_json::object();
    value["guid"] = asset_db::guid_to_string(*res.guid);
    value["path"] = relative;
    if (slot == value) return 0;
    slot = std::move(value);
    return 1;
}

[[nodiscard]] asset_db::Guid provisional(const std::string& path) {
    for (std::uint64_t salt = 0;; ++salt) {
        const std::string key = path + '\0' + std::to_string(salt);
        const auto        bytes = std::as_bytes(std::span<const char>(key.data(), key.size()));
        const asset_db::Guid g{core::xxhash64(bytes, 11), core::xxhash64(bytes, 12)};
        if (!g.is_null()) return g;
    }
}

} // namespace

std::expected<MigrateReport, core::Error> migrate_assets(const fs::path& project_root, const MigrateOptions& options) {
    MigrateReport report;
    report.dry_run = options.dry_run;
    const std::vector<std::string> roots = options.roots.empty() ? default_roots() : options.roots;

    auto db = std::make_shared<asset_db::AssetDatabase>(project_root);
    asset_db::ScanOptions scan;
    scan.roots = roots;
    scan.use_cache = false;
    scan.write_cache = false;
    if (auto ok = db->scan(scan); !ok) return std::unexpected(ok.error());
    // Shaders and text files are not assets a game loads: they get no identity.
    const auto wants_meta = [](std::string_view, asset_db::AssetType type) {
        return type.folder || (type.kind != asset::AssetKind::shader && type.kind != asset::AssetKind::text);
    };
    for (const std::string& path : db->snapshot()->unmanaged()) {
        if (wants_meta(path, {asset::asset_kind_from_extension(core::path_from_utf8(path)), false})) report.minted.push_back(path);
    }
    scan.should_mint = wants_meta;
    for (const asset_db::Diagnostic& d : db->snapshot()->diagnostics()) {
        if (d.severity != asset_db::Diagnostic::Severity::info) report.warnings.push_back(d.path + ": " + d.message);
    }
    if (!options.dry_run) {
        scan.mint_missing = true;
        if (auto ok = db->scan(scan); !ok) return std::unexpected(ok.error());
    } else {
        // As if minted: the scene rewrites below then count what they would do.
        std::vector<asset_db::PackagedAsset> records;
        for (const asset_db::IndexEntry& e : db->snapshot()->entries()) records.push_back({e.guid, e.path, e.type, 0});
        for (const std::string& path : report.minted) {
            records.push_back({provisional(path), path, {asset::asset_kind_from_extension(core::path_from_utf8(path)), false}, 0});
        }
        std::sort(records.begin(), records.end(), [](const auto& a, const auto& b) { return a.path < b.path; });
        db->adopt(records);
    }

    bool truncated = false;
    for (const std::string& rel : list_files(project_root, roots, ".json", truncated)) {
        // Scenes are edited in place, byte span by byte span, so a hand-written
        // file keeps its formatting; only the references and the version change.
        auto bytes = core::read_confined(project_root, rel, k_max_scene_bytes);
        if (!bytes) {
            report.warnings.push_back(rel + ": cannot read (" + bytes.error().message + ")");
            continue;
        }
        const std::string text(reinterpret_cast<const char*>(bytes->data()), bytes->size());
        const auto        found = scan_scene_text(text);
        if (!found) continue; // other JSON (data files) is none of ours
        int version = 1;
        if (found->version) {
            const std::string_view number = std::string_view(text).substr(found->version->first, found->version->second - found->version->first);
            int parsed = 0;
            if (const auto [end, ec] = std::from_chars(number.data(), number.data() + number.size(), parsed);
                ec == std::errc{} && end == number.data() + number.size()) {
                version = std::clamp(parsed, 0, 1000);
            }
        }
        struct Edit {
            std::size_t begin;
            std::size_t end;
            std::string with;
        };
        std::vector<Edit> edits;
        int               rewritten = 0;
        for (const AssetRefSpan& span : found->refs) {
            ordered_json slot = ordered_json::parse(text.substr(span.begin, span.end - span.begin), nullptr, /*allow_exceptions=*/false);
            if (slot.is_discarded()) {
                report.warnings.push_back(rel + ": " + span.where + ": not valid JSON; left as it is");
                continue;
            }
            if (convert_slot(slot, *db, span.prefix, rel + ": " + span.where, report.warnings) == 0) continue;
            edits.push_back({span.begin, span.end,
                             "{ \"guid\": " + ordered_json(slot["guid"]).dump() + ", \"path\": " + ordered_json(slot["path"]).dump(
                                 -1, ' ', false, ordered_json::error_handler_t::replace) + " }"});
            ++rewritten;
        }
        if (version < 3) {
            if (found->version) {
                edits.push_back({found->version->first, found->version->second, "3"});
            } else {
                const bool multiline = found->root_open < text.size() && (text[found->root_open] == '\n' || text[found->root_open] == '\r');
                edits.push_back({found->root_open, found->root_open, multiline ? "\n  \"version\": 3," : " \"version\": 3,"});
            }
        }
        if (edits.empty()) continue;
        report.scenes.push_back({rel, version, rewritten});
        if (options.dry_run) continue;
        std::string patched = text;
        std::sort(edits.begin(), edits.end(), [](const Edit& x, const Edit& y) { return x.begin > y.begin; });
        for (const Edit& e : edits) patched.replace(e.begin, e.end - e.begin, e.with);
        if (auto ok = core::write_confined(project_root, rel, std::as_bytes(std::span<const char>(patched.data(), patched.size()))); !ok) {
            return std::unexpected(core::Error{"cannot write '" + rel + "': " + ok.error().message});
        }
    }
    if (truncated) report.warnings.push_back("the project has more files than the scan visits; some scenes may be missing from this report");
    return report;
}

std::expected<AssetReferrers, core::Error> find_asset_referrers(const fs::path& project_root, asset_db::AssetDatabase& db,
                                                                const std::string& path, const std::vector<std::string>& roots) {
    return find_referrers_of_any(project_root, db, std::vector<std::string>{path}, roots);
}

std::expected<AssetReferrers, core::Error> find_referrers_of_any(const fs::path& project_root, asset_db::AssetDatabase& db,
                                                                 const std::vector<std::string>& paths,
                                                                 const std::vector<std::string>& roots_in) {
    if (paths.empty()) return std::unexpected(core::Error{"path: nothing to look for"});
    const std::vector<std::string> roots = roots_in.empty() ? default_roots() : roots_in;
    AssetReferrers                 out;
    std::set<asset_db::Guid>       guids;
    std::set<std::string>          keys;
    std::vector<std::string>       needles; // what a script literal may contain: the path, the GUID
    for (const std::string& path : paths) {
        auto normal = asset_db::normalize_asset_path(path);
        if (!normal) return std::unexpected(core::Error{"path: " + normal.error()});
        std::string current = *normal;
        if (const auto* e = db.snapshot()->find_path(*normal)) {
            guids.insert(e->guid);
            current = e->path;
            needles.push_back(asset_db::guid_to_string(e->guid));
            if (out.guid.empty()) out.guid = asset_db::guid_to_string(e->guid);
        }
        if (out.path.empty()) out.path = current;
        keys.insert(asset_db::path_key(current));
        needles.push_back(current);
    }
    if (paths.size() > 1) out.guid.clear(); // a set of assets has no one GUID

    for (const std::string& rel : list_files(project_root, roots, ".json", out.truncated)) {
        auto scene = read_scene(project_root, rel, nullptr);
        if (!scene) continue;
        SceneReferrer found;
        found.scene = rel;
        for_each_asset_ref(scene->doc, [&](AssetRefSite& site) {
            const Written w = read_slot(*site.slot);
            if (!w.valid) return;
            const bool by_guid = w.guid && guids.count(*w.guid) != 0;
            const auto hint = w.hint.empty() ? std::expected<std::string, std::string>(std::string())
                                             : asset_db::normalize_asset_path(std::string(site.prefix) + w.hint);
            const bool by_path = hint && !hint->empty() && keys.count(asset_db::path_key(*hint)) != 0;
            if (by_guid || by_path) found.sites.push_back(site.where);
        });
        if (!found.sites.empty()) out.scenes.push_back(std::move(found));
    }

    // Scripts name assets in string literals (the path, or the GUID when they use one).
    for (const std::string& rel : list_files(project_root, {"assets/scripts"}, ".lua", out.truncated)) {
        auto bytes = core::read_confined(project_root, rel, k_max_script_bytes);
        if (!bytes) continue;
        const std::string_view text(reinterpret_cast<const char*>(bytes->data()), bytes->size());
        if (std::any_of(needles.begin(), needles.end(), [&](const std::string& n) { return text.find(n) != std::string_view::npos; })) {
            out.scripts.push_back(rel);
        }
    }
    return out;
}

} // namespace engine::scene
