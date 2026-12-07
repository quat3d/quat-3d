// asset.*, sim.*, scene.save/load and nav.bake — the commands that reach the
// running application through WorldServices.

#include <algorithm>
#include <cctype>
#include <string>
#include <system_error>
#include <vector>

#include <nlohmann/json.hpp>

#include "engine/asset/asset_kind.hpp"
#include "engine/asset_db/asset_db_api.hpp"
#include "engine/core/utf8_path.hpp"
#include "engine/scene/component_json.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/edit_history.hpp"
#include "engine/scene/scene.hpp"
#include "engine/core/confined_file.hpp"
#include "internal.hpp"

namespace engine::remote::world {

namespace {

namespace fs = std::filesystem;

constexpr std::size_t k_max_models = 10'000;
constexpr std::uintmax_t k_max_scene_bytes = 256ULL << 20;

[[nodiscard]] std::string lower_extension(const fs::path& p) {
    std::string ext = core::path_to_utf8(p.extension());
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext;
}

[[nodiscard]] bool is_model(const fs::path& p) {
    return asset::asset_kind_from_extension(p) == asset::AssetKind::model;
}

// An existing file may only be overwritten by scene.save when it already is
// a scene file — so a bad path cannot clobber the project's other JSON. Read
// through the same confined walk the save writes with (#385), so the guard
// and the write see the same file.
[[nodiscard]] bool looks_like_scene_file(const fs::path& root, const std::string& relative) {
    auto bytes = core::read_confined(root, relative, k_max_scene_bytes);
    if (!bytes) return false;
    const std::string text(reinterpret_cast<const char*>(bytes->data()), bytes->size());
    const Json doc = Json::parse(text, nullptr, /*allow_exceptions=*/false);
    return !doc.is_discarded() && doc.is_object() && doc.contains("entities") &&
           doc["entities"].is_array();
}

RpcResult list_models(Context& ctx, const Json& params) {
    core::JsonFields f(params, "");
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    if (!ctx.services.project_root) return unavailable("project file access");
    const fs::path root = ctx.services.project_root();
    const fs::path assets = root / "assets";

    std::vector<std::string> models;
    std::error_code ec;
    bool truncated = false;
    fs::recursive_directory_iterator it(assets, fs::directory_options::skip_permission_denied, ec);
    for (const fs::recursive_directory_iterator end; !ec && it != end; it.increment(ec)) {
        std::error_code type_ec;
        if (!it->is_regular_file(type_ec) || !is_model(it->path())) continue;
        if (models.size() == k_max_models) {
            truncated = true;
            break;
        }
        models.push_back(core::path_to_generic_utf8(it->path().lexically_relative(root)));
    }
    std::sort(models.begin(), models.end());
    Json out{{"models", models}};
    if (truncated) out["truncated"] = true;
    return out;
}

RpcResult spawn_model(Context& ctx, const Json& params) {
    scene::Scene& sc = *ctx.scene;
    entt::registry& r = sc.registry();
    core::JsonFields f(params, "");
    std::string relative;
    auto path = project_path(ctx, f, "path", relative);
    std::string name;
    const bool has_name = f.has("name");
    f.string("name", name, 256);
    const Json* parent_ref = f.raw("parent");
    const Json* components = f.raw("components");
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    if (!path) return std::unexpected(path.error());
    if (!is_model(*path)) return bad_params("path: expected a .gltf or .glb file");
    std::error_code ec;
    if (!fs::is_regular_file(*path, ec)) {
        return rpc_fail(rpc_code::not_found, "path: no such file '" + relative + "'");
    }
    entt::entity parent = entt::null;
    if (parent_ref != nullptr) {
        auto p = resolve_parent(r, *parent_ref, "parent");
        if (!p) return std::unexpected(p.error());
        parent = *p;
    }
    const bool has_components = components != nullptr && !components->is_null();
    if (has_components) { // validate before uploading anything
        entt::registry scratch;
        if (auto ok = apply_components_atomic(scratch, scratch.create(), *components); !ok) {
            return std::unexpected(ok.error());
        }
    }
    if (!ctx.services.spawn_model) return unavailable("glTF loading");

    auto roots = ctx.services.spawn_model(*path);
    if (!roots) return rpc_fail(rpc_code::failed, "spawn failed: " + roots.error().message);
    // Several roots get a common group entity, so name/parent/components
    // apply to the model as a whole.
    std::vector<entt::entity> top = *roots;
    if (top.size() > 1 && (has_name || parent != entt::null || has_components)) {
        const entt::entity group =
            sc.create_entity(has_name ? name : core::path_to_utf8(path->stem()));
        for (const entt::entity e : top) (void)sc.set_parent(e, group);
        top = {group};
    }
    if (top.size() == 1) {
        const entt::entity e = top.front();
        if (has_name) r.emplace_or_replace<scene::Name>(e, name);
        if (has_components) {
            if (auto ok = apply_components_atomic(r, e, *components); !ok) {
                return std::unexpected(ok.error());
            }
        }
        if (parent != entt::null && !sc.set_parent(e, parent)) {
            return rpc_fail(rpc_code::failed, "parent: cannot parent the model there");
        }
    }
    Json ids = Json::array();
    Json out = Json::object();
    for (const entt::entity e : top) {
        refresh_world(r, e);
        ids.push_back(entity_json(e));
        // An animated model's Animator sits on its root: report it and the
        // clip names its `animator` component switches between.
        if (r.all_of<scene::Animator>(e) && !out.contains("animator")) {
            out["animator"] = entity_json(e);
            const Json encoded = scene::encode_components(r, e);
            if (const auto it = encoded.find("animator");
                it != encoded.end() && it->contains("clips")) {
                out["clips"] = (*it)["clips"];
            }
        }
    }
    out["roots"] = std::move(ids);
    return out;
}

RpcResult set_playing(Context& ctx, const Json& params, bool play) {
    core::JsonFields f(params, "");
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    if (!ctx.services.set_playing) return unavailable("play mode");
    auto playing = ctx.services.set_playing(play);
    if (!playing) return rpc_fail(rpc_code::failed, playing.error().message);
    return Json{{"playing", *playing}};
}

// Scene files hold the authored scene: while a play session runs, the
// registry holds simulated state (and the session's physics bodies and
// script instances point into it), so saving or loading must wait for Stop.
[[nodiscard]] std::expected<void, RpcError> require_stopped(const Context& ctx) {
    if (ctx.services.playing && ctx.services.playing()) {
        return rpc_fail(rpc_code::failed, "stop play mode first (sim.stop)");
    }
    return {};
}

RpcResult save_scene(Context& ctx, const Json& params) {
    core::JsonFields f(params, "");
    std::string relative;
    auto path = project_path(ctx, f, "path", relative);
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    if (!path) return std::unexpected(path.error());
    if (lower_extension(*path) != ".json") return bad_params("path: scene files end in .json");
    std::error_code ec;
    if (fs::exists(*path, ec) && !looks_like_scene_file(ctx.services.project_root(), relative)) {
        return bad_params("path: '" + relative +
                          "' exists and is not a scene file; refusing to overwrite it");
    }
    if (!ctx.services.save_scene) return unavailable("scene saving");
    if (auto ok = require_stopped(ctx); !ok) return std::unexpected(ok.error());
    if (auto ok = ctx.services.save_scene(*path); !ok) {
        return rpc_fail(rpc_code::failed, "save failed: " + ok.error().message);
    }
    // The file now holds this state (a save-as counts, as in the editor).
    if (ctx.services.edit_history != nullptr) ctx.services.edit_history->mark_saved();
    return Json{{"path", relative}};
}

RpcResult load_scene(Context& ctx, const Json& params) {
    core::JsonFields f(params, "");
    std::string relative;
    auto path = project_path(ctx, f, "path", relative);
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    if (!path) return std::unexpected(path.error());
    std::error_code ec;
    if (!fs::is_regular_file(*path, ec)) {
        return rpc_fail(rpc_code::not_found, "path: no such file '" + relative + "'");
    }
    if (!ctx.services.load_scene) return unavailable("scene loading");
    if (auto ok = require_stopped(ctx); !ok) return std::unexpected(ok.error());
    auto loaded = ctx.services.load_scene(*path);
    if (!loaded) return rpc_fail(rpc_code::failed, "load failed: " + loaded.error().message);
    Json out{{"path", relative}};
    if (!loaded->empty()) out["warnings"] = *loaded;
    return out;
}

RpcResult nav_bake(Context& ctx, const Json& params) {
    core::JsonFields f(params, "");
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    if (!ctx.services.nav_bake) return unavailable("navmesh baking");
    auto polygons = ctx.services.nav_bake();
    if (!polygons) return rpc_fail(rpc_code::failed, "bake failed: " + polygons.error().message);
    return Json{{"polygons", *polygons}};
}

// asset.reload (#305): spawns and scene loads already re-read a file
// overwritten since its last load (AssetManager::refresh_source); this
// forces it, e.g. for a file changed within its timestamp's resolution.
RpcResult reload_model(Context& ctx, const Json& params) {
    // `guid` names the model by identity (it may have moved since the caller saw
    // it): the database, refreshed first, says where it is now.
    Json        effective = params;
    std::string guid_text;
    core::JsonFields g(params, "", /*strict=*/false);
    g.string("guid", guid_text, 64);
    if (!g.ok()) return std::unexpected(finish(g).error());
    if (!guid_text.empty()) {
        if (params.contains("path")) return bad_params("give one of 'path' and 'guid', not both");
        const auto guid = asset_db::guid_from_string(guid_text, /*lenient=*/true);
        if (!guid) return bad_params("guid: expected 32 hex digits");
        if (!ctx.services.project_root) return unavailable("project file access");
        const auto db = asset_db::shared_database(ctx.services.project_root());
        (void)db->rescan();
        const auto where = db->path_of(*guid);
        if (!where) return rpc_fail(rpc_code::not_found, "guid: no asset has GUID " + asset_db::guid_to_string(*guid));
        effective = Json{{"path", *where}};
    }
    core::JsonFields f(effective, "");
    std::string relative;
    auto path = project_path(ctx, f, "path", relative);
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    if (!path) return std::unexpected(path.error());
    if (!is_model(*path)) return bad_params("path: expected a .gltf or .glb file");
    if (!ctx.services.reload_model) return unavailable("glTF loading");
    const std::size_t dropped = ctx.services.reload_model(*path);
    Json              out{{"path", relative}, {"dropped", dropped}};
    if (ctx.services.project_root) {
        if (const auto known = asset_db::shared_database(ctx.services.project_root())->guid_of(relative)) {
            out["guid"] = asset_db::guid_to_string(*known);
        }
    }
    return out;
}

} // namespace

void register_app_commands(RpcServer& server, const ContextPtr& ctx) {
    server.add_method("asset.list_models",
                      "glTF/GLB models under assets/: {models:[project-relative paths]}.",
                      [ctx](const Json& p) { return list_models(*ctx, p); });
    server.add_method("asset.spawn_model",
                      "Instantiate a model: {path, name?, parent?, components?} -> {roots:[ids], "
                      "animator?: id, clips?: [names]}. An animated model has one animator on "
                      "its root. A multi-root model is grouped under one entity when animated "
                      "or when name/parent/components are given.",
                      [ctx](const Json& p) { return spawn_model(*ctx, p); });
    server.add_method("asset.reload",
                      "Forget a model's cached meshes, textures and clips so the next spawn or "
                      "scene load reads the file again: {path | guid} -> {path, guid?, dropped}. The asset "
                      "index is refreshed first, so a moved or newly given GUID is followed. "
                      "Entities already spawned keep the old data until respawned.",
                      [ctx](const Json& p) { return reload_model(*ctx, p); });
    server.add_method("sim.play", "Enter play mode (physics, AI): {playing}.",
                      [ctx](const Json& p) { return set_playing(*ctx, p, true); });
    server.add_method("sim.stop", "Leave play mode, restoring the edited scene: {playing}.",
                      [ctx](const Json& p) { return set_playing(*ctx, p, false); });
    server.add_method("scene.save",
                      "Save the scene: {path} (project-relative .json; only scene files are "
                      "overwritten) -> {path}.",
                      [ctx](const Json& p) { return save_scene(*ctx, p); });
    server.add_method("scene.load", "Replace the scene with a saved one: {path} -> {path}.",
                      [ctx](const Json& p) { return load_scene(*ctx, p); });
    server.add_method("nav.bake",
                      "Bake the navmesh from terrain + static colliders: {polygons}.",
                      [ctx](const Json& p) { return nav_bake(*ctx, p); });
}

} // namespace engine::remote::world
