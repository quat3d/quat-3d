#include "engine/pack/stage.hpp"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <span>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "engine/core/child_process.hpp"
#include "engine/core/utf8_path.hpp"
#include "engine/pack/gltf_refs.hpp"
#include "engine/pack/import_licence.hpp"
#include "engine/pack/digest.hpp"
#include "engine/terrain/texture_set.hpp"

namespace engine::pack {

namespace {

namespace fs = std::filesystem;
using nlohmann::json;
using project::FileKind;

constexpr std::chrono::minutes k_cook_timeout{20};
constexpr std::size_t          k_cook_log_tail = 4096;

[[nodiscard]] std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{std::move(what)});
}

struct Entry {
    FileKind kind = FileKind::content;
    bool     cooked = false;
};

class Stager {
public:
    explicit Stager(const StageOptions& o) : o_(o) {}

    std::expected<project::PackageManifest, core::Error> run() {
        std::error_code ec;
        if (fs::exists(o_.data_dir, ec)) {
            return fail("staging directory '" + core::path_to_utf8(o_.data_dir) +
                        "' already exists");
        }
        // assets/ always exists: it marks the data root (core/asset_root.hpp).
        fs::create_directories(o_.data_dir / "assets", ec);
        if (ec) return fail("cannot create '" + core::path_to_utf8(o_.data_dir) + "': " + ec.message());

        if (auto ok = cook_models(); !ok) return std::unexpected(ok.error());
        for (const PackFile& f : o_.files.files) {
            if (auto ok = stage_file(f); !ok) return std::unexpected(ok.error());
        }
        if (auto ok = stage_terrain_sets(); !ok) return std::unexpected(ok.error());
        if (auto ok = write_asset_index(); !ok) return std::unexpected(ok.error());
        if (auto ok = stage_shaders(); !ok) return std::unexpected(ok.error());
        if (auto ok = stage_engine_data(); !ok) return std::unexpected(ok.error());
        return write_manifest();
    }

private:
    void log(const std::string& line) const {
        if (o_.log) o_.log(line);
    }

    [[nodiscard]] fs::path src(const std::string& rel) const {
        return o_.project_root / core::path_from_utf8(rel);
    }
    [[nodiscard]] fs::path dst(const std::string& rel) const {
        return o_.data_dir / core::path_from_utf8(rel);
    }

    std::expected<void, core::Error> make_parent(const fs::path& p) const {
        std::error_code ec;
        fs::create_directories(p.parent_path(), ec);
        if (ec) return fail("cannot create '" + core::path_to_utf8(p.parent_path()) + "': " + ec.message());
        return {};
    }

    std::expected<void, core::Error> copy(const fs::path& from, const fs::path& to) const {
        if (auto ok = make_parent(to); !ok) return ok;
        std::error_code ec;
        fs::copy_file(from, to, fs::copy_options::overwrite_existing, ec);
        if (ec) {
            return fail("cannot copy '" + core::path_to_utf8(from) + "' to '" +
                        core::path_to_utf8(to) + "': " + ec.message());
        }
        return {};
    }

    // Runs quat-cook with `args`; the error quotes the tail of its output.
    std::expected<void, core::Error> run_cook(const std::vector<std::string>& args,
                                              const std::string& what) const {
        core::ProcessOptions opts;
        opts.timeout = k_cook_timeout;
        auto r = core::run_process(*o_.quat_cook, std::span<const std::string>(args), opts);
        if (!r || !r->succeeded()) {
            std::string out_text = r ? r->output : r.error().message;
            if (out_text.size() > k_cook_log_tail) {
                out_text = out_text.substr(out_text.size() - k_cook_log_tail);
            }
            return fail("quat-cook failed on " + what + ":\n" + out_text);
        }
        return {};
    }

    // Cooks every model when quat-cook is available. The cooked file replaces
    // the original at the same path; its own sidecar files (buffers, KTX2
    // images) come along, and the original's sidecars are no longer shipped
    // unless an uncooked model still needs them.
    std::expected<void, core::Error> cook_models() {
        if (!o_.quat_cook) return {};
        for (const PackFile& f : o_.files.files) {
            if (f.kind != FileKind::model) continue;
            const fs::path out = dst(f.path);
            if (auto ok = make_parent(out); !ok) return ok;
            log("cook " + f.path);
            // --project: the model's .meta import settings drive the cook (E2.4).
            if (auto ok = run_cook({core::path_to_utf8(src(f.path)), core::path_to_utf8(out), "--project",
                                    core::path_to_utf8(o_.project_root)},
                                   "'" + f.path + "'");
                !ok) {
                return ok;
            }
            entries_[f.path] = {FileKind::model, true};
            cooked_.insert(f.path);
            auto uris = gltf_file_uris(out);
            if (!uris) return fail("cooked '" + f.path + "': " + uris.error().message);
            const fs::path dir = core::path_from_utf8(f.path).parent_path();
            for (const std::string& uri : *uris) {
                const std::string rel = core::path_to_generic_utf8(
                    (dir / core::path_from_utf8(uri)).lexically_normal());
                std::error_code ec;
                if (!fs::is_regular_file(dst(rel), ec)) {
                    return fail("cooked '" + f.path + "' references '" + uri +
                                "', which quat-cook did not write");
                }
                entries_[rel] = {FileKind::model_data, true};
            }
        }
        return {};
    }

    std::expected<void, core::Error> stage_file(const PackFile& f) {
        if (f.kind == FileKind::model && cooked_.contains(f.path)) return {};
        if (f.kind == FileKind::model && !f.redistributable) {
            // #338: a bought asset's model ships only in quat-cook's form.
            return fail("'" + f.path +
                        "' comes from an import licensed for use only, not redistribution: "
                        "packages carry only its cooked form, and no quat-cook ran (install the "
                        "engine SDK's quat-cook, pass --quat-cook, and do not pass --cook off)");
        }
        if (f.kind == FileKind::model_data && !f.owners.empty() &&
            std::all_of(f.owners.begin(), f.owners.end(),
                        [&](const std::string& m) { return cooked_.contains(m); })) {
            return {}; // superseded by the cooked models' own data
        }
        if (entries_.contains(f.path)) {
            return fail("'" + f.path + "' is both a cooked output and a game file");
        }
        entries_[f.path] = {f.kind, false};
        const auto rewrite = o_.files.scene_rewrites.find(f.path);
        if (rewrite == o_.files.scene_rewrites.end()) return copy(src(f.path), dst(f.path));

        // A scene with absolute in-project paths: ship the relative form.
        std::ifstream in(src(f.path), std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        json doc = json::parse(text, nullptr, /*allow_exceptions=*/false);
        if (doc.is_discarded()) return fail("scene '" + f.path + "': not valid JSON");
        const std::size_t n = rewrite_scene_paths(doc, rewrite->second);
        log("rewrote " + std::to_string(n) + " absolute path(s) in " + f.path);
        if (auto ok = make_parent(dst(f.path)); !ok) return ok;
        std::ofstream out(dst(f.path), std::ios::binary);
        out << doc.dump(2, ' ', false, json::error_handler_t::replace) << '\n';
        if (!out.good()) return fail("cannot write '" + core::path_to_utf8(dst(f.path)) + "'");
        return {};
    }

    // Stages one terrain set file (#187) unless the game ships its own copy.
    std::expected<void, core::Error> stage_set_file(const fs::path& from, const std::string& rel,
                                                    bool cooked) {
        if (entries_.contains(rel) && !cooked) return {}; // the game's own file wins
        entries_[rel] = {FileKind::terrain_set, cooked};
        if (cooked) return {}; // written in place by quat-cook
        return copy(from, dst(rel));
    }

    // A built-in set: the game's own copy when complete (the runtime's rule,
    // has_cooked_texture_set), else the engine's, cooked by
    // scripts/fetch-polyhaven.py with its LICENSE.md.
    std::expected<void, core::Error> stage_builtin_set(const TerrainSetUse& use) {
        const fs::path rel = terrain::texture_set_folder(use.name);
        fs::path from = o_.project_root / rel;
        if (!terrain::has_cooked_texture_set(from) && o_.engine_data_root) {
            from = *o_.engine_data_root / rel;
        }
        const std::string relu = core::path_to_generic_utf8(rel);
        if (!terrain::has_cooked_texture_set(from)) {
            return fail("terrain set '" + use.name + "' (" + use.reason + ") is not cooked in the "
                        "project or the engine root (" + relu + "/{albedo,normal,packed}.ktx2); "
                        "fetch and cook the engine's sets with `python3 scripts/fetch-polyhaven.py "
                        "assets/terrain/layers.json --cook-with <quat-cook>`, or pass "
                        "--terrain-sets off to ship the terrain untextured");
        }
        std::error_code ec;
        if (!fs::is_regular_file(from / "LICENSE.md", ec)) {
            return fail("terrain set '" + use.name + "' at '" + core::path_to_utf8(from) +
                        "' has no LICENSE.md (re-run scripts/fetch-polyhaven.py, which writes it)");
        }
        for (const std::string_view f : terrain::texture_set_cooked_files) {
            if (auto ok = stage_set_file(from / std::string(f), relu + "/" + std::string(f), false); !ok) {
                return ok;
            }
        }
        return stage_set_file(from / "LICENSE.md", relu + "/LICENSE.md", false);
    }

    // A project set: cooked into the package when quat-cook is available and
    // the folder's cook is missing or stale, else its cooked files copied;
    // its LICENSE.md and provenance.json ship with it.
    std::expected<void, core::Error> stage_project_set(const TerrainSetUse& use) {
        const fs::path from = o_.project_root / core::path_from_utf8(use.name);
        const terrain::TextureSetState state = terrain::texture_set_state(from);
        const bool cook = o_.quat_cook && state != terrain::TextureSetState::cooked;
        if (cook) {
            const fs::path out = dst(use.name);
            std::error_code ec;
            fs::create_directories(out, ec);
            log("cook terrain set " + use.name);
            if (auto ok = run_cook({"--terrain-set", core::path_to_utf8(from), "--out",
                                    core::path_to_utf8(out)},
                                   "terrain set '" + use.name + "'");
                !ok) {
                return ok;
            }
        } else if (state != terrain::TextureSetState::cooked &&
                   state != terrain::TextureSetState::stale) {
            return fail("terrain set '" + use.name + "' (" + use.reason + ") is not cooked; run "
                        "`quat-cook --terrain-set " + use.name + "` in the project, or package "
                        "with quat-cook available");
        } else if (state == terrain::TextureSetState::stale) {
            log("warning: terrain set " + use.name + ": the cooked files are not from the current "
                "sources (no quat-cook to re-cook them)");
        }
        for (const std::string_view f : terrain::texture_set_cooked_files) {
            if (auto ok = stage_set_file(from / std::string(f), use.name + "/" + std::string(f), cook);
                !ok) {
                return ok;
            }
        }
        std::error_code ec;
        // A set inside an import licensed for use only (#338): its cooked
        // textures ship, its records (provenance.json with the proof of
        // purchase, LICENSE.md) never do.
        if (const auto import = ImportLicences(o_.project_root).restricted_import(use.name + "/x")) {
            log("warning: terrain set " + use.name + " is part of '" + *import + "', licensed for use "
                "only, not redistribution: its records (LICENSE.md, provenance.json) are not shipped");
            return {};
        }
        for (const char* f : {"LICENSE.md", "provenance.json"}) {
            if (!fs::is_regular_file(from / f, ec)) continue;
            if (auto ok = stage_set_file(from / f, use.name + "/" + f, false); !ok) return ok;
        }
        if (!fs::is_regular_file(from / "LICENSE.md", ec)) {
            log("warning: terrain set " + use.name + " has no LICENSE.md; the package ships "
                "its textures without a licence record");
        }
        return {};
    }

    // The terrain texture sets the game's scenes use (#187).
    std::expected<void, core::Error> stage_terrain_sets() {
        const auto& sets = o_.files.terrain_sets;
        if (sets.empty()) return {};
        if (!o_.terrain_sets) {
            log("terrain sets: none staged (--terrain-sets off): " + std::to_string(sets.size()) +
                " set(s) draw untextured");
            return {};
        }
        for (const TerrainSetUse& use : sets) {
            auto ok = terrain::is_builtin_texture_set(use.name) ? stage_builtin_set(use)
                                                                 : stage_project_set(use);
            if (!ok) return ok;
        }
        log("terrain sets: " + std::to_string(sets.size()));
        return {};
    }

    std::expected<void, core::Error> stage_shaders() {
        std::error_code ec;
        if (!fs::is_directory(o_.shader_dir, ec)) {
            return fail("no cooked shaders at '" + core::path_to_utf8(o_.shader_dir) +
                        "' (build the shaders target, or pass --shaders)");
        }
        std::vector<fs::path> shaders;
        for (const fs::directory_entry& e : fs::directory_iterator(o_.shader_dir, ec)) {
            const fs::path ext = e.path().extension();
            if (e.is_regular_file(ec) && (ext == ".spv" || ext == ".json")) {
                shaders.push_back(e.path());
            }
        }
        if (ec) return fail("cannot list '" + core::path_to_utf8(o_.shader_dir) + "': " + ec.message());
        if (shaders.empty()) {
            return fail("no .spv shaders in '" + core::path_to_utf8(o_.shader_dir) + "'");
        }
        std::sort(shaders.begin(), shaders.end());
        for (const fs::path& s : shaders) {
            const std::string rel = "cooked/shaders/" + core::path_to_utf8(s.filename());
            entries_[rel] = {FileKind::shader, false};
            if (auto ok = copy(s, dst(rel)); !ok) return std::unexpected(ok.error());
        }
        log("shaders: " + std::to_string(shaders.size()) + " files");
        return {};
    }

    // The engine's runtime data (#260): without it a packaged game runs but
    // has no star field at night and no thunder.
    std::expected<void, core::Error> stage_engine_data() {
        if (!o_.engine_data_root) {
            log("engine data: none staged (no engine root)");
            return {};
        }
        std::size_t staged = 0;
        for (const std::string& rel : engine_runtime_data()) {
            if (entries_.contains(rel)) {
                log("engine data: the game's own " + rel + " replaces the engine's");
                continue;
            }
            const fs::path from = *o_.engine_data_root / core::path_from_utf8(rel);
            std::error_code ec;
            if (!fs::is_regular_file(from, ec)) {
                return fail("the engine's runtime data '" + rel + "' is missing from '" +
                            core::path_to_utf8(*o_.engine_data_root) +
                            "' (an incomplete engine SDK? reinstall it, or pass --engine-root)");
            }
            entries_[rel] = {FileKind::engine_data, false};
            if (auto ok = copy(from, dst(rel)); !ok) return ok;
            ++staged;
        }
        log("engine data: " + std::to_string(staged) + " files");
        return {};
    }

    // The GUIDs of what ships, in place of the `.meta` files (D9): the player builds
    // its asset database from this file without scanning. Nothing is written for a
    // project without any.
    std::expected<void, core::Error> write_asset_index() {
        if (o_.files.assets.empty()) return {};
        const std::string text = asset_db::serialize_asset_index(o_.files.assets);
        const std::string rel(asset_db::k_asset_index_name);
        if (auto ok = make_parent(dst(rel)); !ok) return ok;
        std::ofstream out(dst(rel), std::ios::binary);
        out << text;
        out.close();
        if (!out.good()) return fail("cannot write " + rel);
        entries_[rel] = {FileKind::project, false};
        log("asset index: " + std::to_string(o_.files.assets.size()) + " assets");
        return {};
    }

    std::expected<project::PackageManifest, core::Error> write_manifest() {
        project::PackageManifest m;
        m.game_id = o_.project.id;
        m.game_name = o_.project.name;
        m.game_version = o_.project.version;
        m.config = o_.config;
        m.target = o_.target;
        m.build_id = o_.build_id;
        m.engine = o_.engine_version;
        // Every file in the staged tree (not only the ones recorded): what
        // the manifest describes is what ships.
        std::vector<std::string> paths;
        std::error_code ec;
        fs::recursive_directory_iterator it(o_.data_dir, ec);
        for (const fs::recursive_directory_iterator end; !ec && it != end; it.increment(ec)) {
            if (it->is_regular_file(ec)) {
                paths.push_back(core::path_to_generic_utf8(it->path().lexically_relative(o_.data_dir)));
            }
        }
        if (ec) return fail("cannot list the staged data: " + ec.message());
        std::sort(paths.begin(), paths.end());
        for (const std::string& p : paths) {
            if (p == project::k_package_manifest_file) continue;
            project::ManifestFile mf;
            mf.path = p;
            auto digest = sha256_file(dst(p), mf.bytes);
            if (!digest) return std::unexpected(digest.error());
            mf.sha256 = std::move(*digest);
            if (const auto e = entries_.find(p); e != entries_.end()) {
                mf.kind = e->second.kind;
                mf.cooked = e->second.cooked;
            }
            m.files.push_back(std::move(mf));
        }
        std::ofstream out(dst(std::string(project::k_package_manifest_file)), std::ios::binary);
        out << project::manifest_json(m).dump(2, ' ', false, json::error_handler_t::replace) << '\n';
        if (!out.good()) return fail("cannot write manifest.json");
        return m;
    }

    const StageOptions&         o_;
    std::map<std::string, Entry> entries_;
    std::set<std::string>       cooked_;
};

} // namespace

const std::vector<std::string>& engine_runtime_data() {
    static const std::vector<std::string> list = [] {
        std::vector<std::string> out;
#if defined(QUAT_ENGINE_RUNTIME_DATA)
        const std::string_view all = QUAT_ENGINE_RUNTIME_DATA;
        std::size_t start = 0;
        while (start <= all.size()) {
            const std::size_t bar = all.find('|', start);
            const std::string_view item =
                all.substr(start, bar == std::string_view::npos ? std::string_view::npos
                                                               : bar - start);
            if (!item.empty()) out.emplace_back(item);
            if (bar == std::string_view::npos) break;
            start = bar + 1;
        }
#endif
        return out;
    }();
    return list;
}

std::expected<project::PackageManifest, core::Error> stage_game_data(const StageOptions& options) {
    return Stager(options).run();
}

} // namespace engine::pack
