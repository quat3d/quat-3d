// asset.list (issue #278): discover the project's assets of every kind —
// models, textures, audio clips, HDRIs, scenes, animations, scripts, ... —
// so a client stops guessing paths for audio_source.clip, material maps,
// environment HDRIs and scene.load. Kinds come from the engine's one
// extension table (engine/asset/asset_kind.hpp, shared with the editor's
// asset browser); content checks split .json into scenes and other data and
// find the glTF files that carry animations. Paths stay inside the project.
// Handlers run on the frame thread, so content checks read a bounded prefix
// with an early-exit SAX parse (asset_sniff.hpp) within a per-call budget.

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include <nlohmann/json.hpp>

#include "engine/asset/asset_kind.hpp"
#include "engine/asset_db/asset_db_api.hpp"
#include "engine/core/json_fields.hpp"
#include "engine/core/path_confine.hpp"
#include "engine/scene/asset_manifest.hpp"
#include "engine/scene/scene.hpp"
#include "engine/core/utf8_path.hpp"
#include "asset_sniff.hpp"
#include "internal.hpp"

namespace engine::remote::world {

namespace {

namespace fs = std::filesystem;
using asset::AssetKind;

constexpr int         k_default_limit = 1000;
constexpr int         k_max_limit = 10'000;
constexpr std::size_t k_max_visited = 200'000;            // directory entries walked per call
constexpr std::size_t k_sniff_budget = std::size_t{32} << 20; // content-check bytes per call

// A file that passed the cheap filters (extension kind, glob).
struct Candidate {
    std::string    rel; // project-relative, generic separators
    fs::path       path;
    AssetKind      kind = AssetKind::other; // by extension
    std::uintmax_t bytes = 0;
};

struct Query {
    std::optional<AssetKind> kind; // nullopt: any
    std::string              glob;
    std::size_t              limit = k_default_limit;
};

// Could a file of extension kind `kind` match the query? (.json may turn
// out to be a scene, a glTF may carry animations.)
[[nodiscard]] bool may_match(const Query& q, AssetKind kind) {
    if (!q.kind || *q.kind == kind) return true;
    if (kind == AssetKind::model) return *q.kind == AssetKind::animation;
    if (kind == AssetKind::data) return *q.kind == AssetKind::scene;
    return false;
}

[[nodiscard]] bool glob_ok(const Query& q, const fs::path& file, const std::string& rel) {
    if (q.glob.empty()) return true;
    const bool by_name = q.glob.find('/') == std::string::npos;
    const std::string name = core::path_to_utf8(file.filename());
    return glob_match(q.glob, by_name ? std::string_view(name) : std::string_view(rel));
}

// Walks `dir` (inside `canon_root`) collecting candidates — a stat per
// entry, no file contents. Hidden entries are skipped, directory symlinks
// are not followed, and file symlinks resolving outside the project are left
// out. The engine builds without exceptions: increment(ec) only. False when
// the walk hit k_max_visited.
[[nodiscard]] bool walk(const Query& q, const fs::path& root, const fs::path& canon_root,
                        const fs::path& dir, std::size_t& visited, std::vector<Candidate>& out) {
    std::error_code ec;
    fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec);
    for (const fs::recursive_directory_iterator end; !ec && it != end; it.increment(ec)) {
        if (++visited > k_max_visited) return false;
        const std::string name = core::path_to_utf8(it->path().filename());
        std::error_code type_ec;
        if (name.empty() || name.front() == '.') {
            if (it->is_directory(type_ec)) it.disable_recursion_pending();
            continue;
        }
        if (!it->is_regular_file(type_ec) || type_ec) continue;
        const AssetKind kind = asset::asset_kind_from_extension(it->path());
        if (!may_match(q, kind)) continue;
        if (it->is_symlink(type_ec)) {
            std::error_code link_ec;
            const fs::path target = fs::canonical(it->path(), link_ec);
            if (link_ec || core::relative_inside(canon_root, target).empty()) continue;
        }
        std::string rel = core::path_to_generic_utf8(it->path().lexically_relative(root));
        if (!glob_ok(q, it->path(), rel)) continue;
        std::error_code size_ec;
        const std::uintmax_t bytes = it->file_size(size_ec);
        out.push_back({std::move(rel), it->path(), kind, size_ec ? 0 : bytes});
    }
    return true;
}

// Content checks within the call's budget: .json -> scene / data, glTF ->
// animation count (and `animation` when it has no meshes). Past the budget,
// or when a file's prefix does not settle it, the extension kind stands.
struct Checker {
    fs::path    root; // files are read through core::open_confined from here (#385)
    std::size_t budget = k_sniff_budget;
    std::size_t unchecked = 0;

    [[nodiscard]] bool afford(const Candidate& c) {
        const std::size_t need = static_cast<std::size_t>(std::min<std::uintmax_t>(c.bytes, k_sniff_prefix_bytes));
        if (need > budget) {
            ++unchecked;
            return false;
        }
        return true;
    }
    void spend(std::size_t read) { budget -= std::min(read, budget); }
};

struct Classified {
    AssetKind                  kind = AssetKind::other;
    std::optional<std::size_t> animations;
};

[[nodiscard]] Classified classify(const Query& q, const Candidate& c, Checker& checker) {
    Classified out{c.kind, std::nullopt};
    const bool check_json = c.kind == AssetKind::data &&
                            (!q.kind || *q.kind == AssetKind::scene || *q.kind == AssetKind::data);
    const bool check_gltf = c.kind == AssetKind::model &&
                            (!q.kind || *q.kind == AssetKind::model || *q.kind == AssetKind::animation);
    if ((!check_json && !check_gltf) || !checker.afford(c)) return out;
    std::size_t read = 0;
    if (check_json) {
        const std::optional<bool> scene = sniff_scene_json(checker.root, c.rel, k_sniff_prefix_bytes, read);
        if (!scene) ++checker.unchecked;
        if (scene.value_or(false)) out.kind = AssetKind::scene;
    } else if (const std::optional<GltfCounts> counts = sniff_gltf(checker.root, c.rel, k_sniff_prefix_bytes, read)) {
        out.animations = counts->animations;
        if (counts->animations > 0 && counts->meshes == 0) out.kind = AssetKind::animation;
    } else {
        ++checker.unchecked;
    }
    checker.spend(read);
    return out;
}

[[nodiscard]] bool matches(const Query& q, const Candidate& c, const Classified& k) {
    if (!q.kind) return true;
    // "model" lists every glTF; "animation" those that carry animations.
    if (*q.kind == AssetKind::model) return c.kind == AssetKind::model;
    if (*q.kind == AssetKind::animation) return c.kind == AssetKind::model && k.animations.value_or(0) > 0;
    return *q.kind == k.kind;
}

[[nodiscard]] std::string kind_names() {
    std::string out;
    for (const AssetKind k : asset::asset_kinds()) out += std::string(asset::asset_kind_name(k)) + ", ";
    return out + "any";
}

// {kind?=any, under?, glob?, limit?=1000} -> {assets: [{path, kind, bytes, animations?}], truncated?}.
RpcResult asset_list(Context& ctx, const Json& params) {
    core::JsonFields f(params, "");
    std::string kind_name;
    std::string under;
    Query q;
    int limit = k_default_limit;
    f.string("kind", kind_name, 32).string("under", under, 4096).string("glob", q.glob, 256);
    f.integer("limit", limit, 1, k_max_limit);
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    q.limit = static_cast<std::size_t>(limit);
    if (!kind_name.empty() && kind_name != "any") {
        q.kind = asset::asset_kind_from_name(kind_name);
        if (!q.kind) return bad_params("kind: unknown kind '" + kind_name + "' (" + kind_names() + ")");
    }
    if (!ctx.services.project_root) return unavailable("project file access");
    const fs::path root = ctx.services.project_root();
    std::error_code ec;
    fs::path canon_root = fs::weakly_canonical(root, ec);
    if (ec) return rpc_fail(rpc_code::failed, "the project root cannot be resolved");
    if (!canon_root.has_filename()) canon_root = canon_root.parent_path();

    std::vector<fs::path> dirs;
    if (under == "." || under == "./") {
        dirs.push_back(root); // the whole project (confine_to_root refuses the root itself)
    } else if (!under.empty()) {
        auto dir = core::confine_to_root(root, under);
        if (!dir) return bad_params("under: " + dir.error().message);
        if (!fs::is_directory(*dir, ec)) {
            return rpc_fail(rpc_code::not_found, "under: no folder '" + under + "' in the project");
        }
        dirs.push_back(*dir);
    } else {
        for (const std::string_view sub : asset::k_asset_roots) {
            const fs::path dir = root / fs::path(sub);
            if (fs::is_directory(dir, ec) && !core::relative_inside(canon_root, fs::weakly_canonical(dir, ec)).empty()) {
                dirs.push_back(dir);
            }
        }
    }

    // Walk (stat only), sort by path, then classify in path order and stop
    // at `limit`: a truncated listing is the first `limit` matches by path on
    // every machine, and content checks stop with it.
    std::vector<Candidate> candidates;
    std::size_t visited = 0;
    bool truncated = false;
    for (const fs::path& dir : dirs) {
        if (!walk(q, root, canon_root, dir, visited, candidates)) {
            truncated = true;
            break;
        }
    }
    std::sort(candidates.begin(), candidates.end(),
              [](const Candidate& a, const Candidate& b) { return a.rel < b.rel; });
    Checker checker;
    checker.root = root;
    // Stable identities (E2): rows of assets that have a .meta carry its GUID. A scan that fails
    // only costs the guid column.
    const auto db = asset_db::shared_database(root);
    const bool have_guids = asset_db::refresh(*db).has_value();
    const std::shared_ptr<const asset_db::Index> identities = db->snapshot();
    Json assets = Json::array();
    for (const Candidate& c : candidates) {
        const Classified k = classify(q, c, checker);
        if (!matches(q, c, k)) continue;
        if (assets.size() == q.limit) {
            truncated = true;
            break;
        }
        Json entry{{"path", c.rel}, {"kind", std::string(asset::asset_kind_name(k.kind))}, {"bytes", c.bytes}};
        if (k.animations) entry["animations"] = *k.animations;
        if (have_guids) {
            if (const asset_db::IndexEntry* identity = identities->find_path(c.rel)) {
                entry["guid"] = asset_db::guid_to_string(identity->guid);
            }
        }
        assets.push_back(std::move(entry));
    }
    Json searched = Json::array();
    for (const fs::path& d : dirs) searched.push_back(core::path_to_generic_utf8(d.lexically_relative(root)));
    Json out{{"assets", std::move(assets)}, {"searched", std::move(searched)}};
    if (truncated) out["truncated"] = true;
    if (checker.unchecked > 0) out["unchecked"] = checker.unchecked;
    return out;
}

// asset.missing (#667): which files the loaded scene names that an asset
// manifest (assets.json) produces are absent now, grouped by manifest with its
// fetch command. Read-only: it never runs the fetch.
RpcResult assets_missing(Context& ctx, const Json& params) {
    // JsonFields keeps a reference, so the object it reads must outlive it: a
    // named local, not the temporary a `cond ? Json::object() : params` makes.
    const Json fields = params.is_null() ? Json::object() : params;
    core::JsonFields f(fields, "asset.missing");
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    if (!ctx.services.project_root) return unavailable("project file access");
    const fs::path root = ctx.services.project_root();
    const auto& refs = ctx.scene->manifest_refs();
    const auto missing = scene::missing_refs(root, refs);
    // Tally per manifest in typed form (first-seen order); the JSON is built from it
    // once, so nothing is read back out of a Json value.
    struct Tally {
        std::string manifest, fetch;
        int referenced = 0;
        Json missing = Json::array();
    };
    std::vector<Tally> tallies;
    const auto tally_for = [&](const scene::ManifestRef& r) -> Tally& {
        const auto it = std::find_if(tallies.begin(), tallies.end(),
                                     [&](const Tally& t) { return t.manifest == r.manifest; });
        if (it != tallies.end()) return *it;
        tallies.push_back({r.manifest, r.fetch, 0, Json::array()});
        return tallies.back();
    };
    for (const scene::ManifestRef& r : refs) ++tally_for(r).referenced;
    for (const scene::ManifestRef& r : missing) {
        tally_for(r).missing.push_back({{"asset", r.asset_id}, {"path", r.path}});
    }
    Json manifests = Json::array();
    for (Tally& t : tallies) {
        manifests.push_back({{"manifest", t.manifest}, {"fetch", t.fetch},
                             {"referenced", t.referenced}, {"missing", std::move(t.missing)}});
    }
    return Json{{"manifests", std::move(manifests)}, {"missing_total", missing.size()},
                {"referenced_total", refs.size()}};
}

} // namespace

void register_asset_list_commands(RpcServer& server, const ContextPtr& ctx) {
    server.add_method("asset.missing",
                      "Files the loaded scene names that an assets.json manifest produces and that "
                      "are not on disk: {} -> {manifests: [{manifest, fetch, referenced, missing: "
                      "[{asset, path}]}], missing_total, referenced_total}. Read-only; run `fetch` "
                      "to get them.",
                      [ctx](const Json& p) { return assets_missing(*ctx, p); });
    server.add_method("asset.list",
                      "Project assets by kind: {kind?: model|animation|texture|hdri|audio|scene|data|"
                      "shader|script|lut|font|text|other|any, under?, glob?, limit?=1000} -> "
                      "{assets: [{path, kind, bytes, guid?, animations?}], searched, truncated?, unchecked?}. "
                      "guid is the asset's stable identity (asset.info), present when it has a .meta.",
                      [ctx](const Json& p) { return asset_list(*ctx, p); });
}

} // namespace engine::remote::world
