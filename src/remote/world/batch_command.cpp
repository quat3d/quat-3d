// scene.batch — many commands in one round trip, with "@N" back-references,
// optionally atomic (issue #334): all of them apply, or none does.

#include <algorithm>
#include <array>
#include <memory>
#include <optional>
#include <charconv>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include "engine/scene/scene.hpp"
#include "engine/scene/scene_changes.hpp"
#include "engine/scene/scene_snapshot.hpp"
#include "internal.hpp"

namespace engine::remote::world {

// The scene.* module (scene_commands.cpp): the dry run of an atomic batch
// registers only it.
void register_scene_commands(RpcServer& server, const ContextPtr& ctx);

namespace {

constexpr std::size_t k_max_commands = 4096;

// What an atomic batch may run: the methods whose whole effect is on the
// scene's entities and components, which a scene snapshot captures and
// restores. Anything reaching further (assets, files, the environment,
// terrain tiles, physics bodies) could not be undone by one. Add a method
// only if it has no effect outside the registry, the scene module registers
// it (the dry run registers only that module), and the rollback test
// (world_atomic_batch_test.cpp) runs it.
constexpr std::array<std::string_view, 7> k_atomic_methods = {
    "scene.create",  "scene.update",    "scene.remove_components", "scene.destroy",
    "scene.set_parent", "scene.duplicate", "scene.clear"};

[[nodiscard]] std::string atomic_method_list() {
    std::string out;
    for (std::string_view m : k_atomic_methods) out += (out.empty() ? "" : ", ") + std::string(m);
    return out;
}

struct Command {
    std::string method;
    Json        params = Json::object();
};

[[nodiscard]] Json error_json(const RpcError& e) {
    return Json{{"code", e.code}, {"message", e.message}};
}

// "@N" -> N, or -1 when `s` is not a back-reference.
[[nodiscard]] long back_reference(const std::string& s) {
    if (s.size() < 2 || s[0] != '@') return -1;
    long n = -1;
    const auto [end, ec] = std::from_chars(s.data() + 1, s.data() + s.size(), n);
    if (ec != std::errc{} || end != s.data() + s.size() || n < 0) return -1;
    return n;
}

// The entity id a finished command produced: its `id`, or the single entry
// of `roots` (asset.spawn_model).
[[nodiscard]] const Json* produced_id(const Json& result) {
    if (!result.is_object()) return nullptr;
    if (const auto it = result.find("id"); it != result.end() && it->is_number_integer()) {
        return &*it;
    }
    if (const auto it = result.find("roots");
        it != result.end() && it->is_array() && !it->empty() && (*it)[0].is_number_integer()) {
        return &(*it)[0];
    }
    return nullptr;
}

// Replaces "@N" in the top-level `entity` / `parent` fields with the id
// command N returned.
[[nodiscard]] std::expected<void, RpcError> substitute(Json& params, std::size_t self,
                                                       const std::vector<RpcResult>& done) {
    for (const char* key : {"entity", "parent"}) {
        const auto it = params.find(key);
        if (it == params.end() || !it->is_string()) continue;
        const long n = back_reference(it->get_ref<const std::string&>());
        if (n < 0) continue;
        const std::string where = std::string(key) + ": \"@" + std::to_string(n) + "\"";
        if (static_cast<std::size_t>(n) >= self) {
            return bad_params(where + " must refer to an earlier command (commands are numbered "
                                      "from 0)");
        }
        const RpcResult& prior = done[static_cast<std::size_t>(n)];
        if (!prior) return bad_params(where + " refers to a command that failed");
        const Json* id = produced_id(*prior);
        if (id == nullptr) return bad_params(where + " refers to a command that returned no id");
        *it = *id;
    }
    return {};
}

struct BatchRun {
    Json        results = Json::array();
    std::size_t first_failure = 0; // == commands.size() when every command succeeded
};

// Runs `commands` in order on `server`, resolving "@N" against the earlier
// results of this run.
[[nodiscard]] BatchRun run_commands(RpcServer& server, std::vector<Command> commands,
                                    bool stop_on_error) {
    BatchRun run;
    std::vector<RpcResult> done;
    done.reserve(commands.size());
    run.first_failure = commands.size();
    for (std::size_t i = 0; i < commands.size(); ++i) {
        if (run.first_failure < i && stop_on_error) {
            const RpcError skipped{rpc_code::failed,
                                   "not run: command " + std::to_string(run.first_failure) +
                                       " failed and stop_on_error is set",
                                   nullptr};
            run.results.push_back({{"ok", false}, {"error", error_json(skipped)}});
            done.emplace_back(std::unexpected(skipped));
            continue;
        }
        Command& cmd = commands[i];
        RpcResult r = substitute(cmd.params, i, done).and_then([&]() {
            return server.call(cmd.method, cmd.params);
        });
        if (r) {
            run.results.push_back({{"ok", true}, {"result", *r}});
        } else {
            run.results.push_back({{"ok", false}, {"error", error_json(r.error())}});
            if (run.first_failure == commands.size()) run.first_failure = i;
        }
        done.push_back(std::move(r));
    }
    return run;
}

[[nodiscard]] Json atomic_failure(const BatchRun& run, bool rolled_back) {
    // The results of a run that was not kept: successes carry no result (their
    // ids never existed in the scene), failures their error.
    Json results = Json::array();
    for (const Json& r : run.results) {
        results.push_back(r["ok"] == true ? Json{{"ok", true}, {"applied", false}} : r);
    }
    Json out = {{"atomic", true},
                {"applied", false},
                {"failed_command", run.first_failure},
                {"error", run.results[run.first_failure]["error"]},
                {"results", std::move(results)}};
    if (rolled_back) out["rolled_back"] = true;
    return out;
}

// All or nothing: the batch first runs on a copy of the scene (a scratch
// Scene restored from a snapshot, with no application services, so it touches
// nothing else). Only when every command succeeds there does it run on the
// real scene; were that run to diverge anyway, the snapshot restores the
// scene (outside play mode, where the runtime owns physics bodies).
[[nodiscard]] RpcResult run_atomic(Context& ctx, const std::vector<Command>& commands) {
    // Exact: the rollback must give back session state too (a playing audio
    // preview), not Play / Stop's reset copy.
    const scene::SceneSnapshot before =
        scene::capture_scene(*ctx.scene, scene::SnapshotMode::exact);
    {
        // Only the scene methods can run in an atomic batch: register just
        // their module on the scratch copy.
        scene::Scene scratch;
        scene::restore_scene(scratch, before);
        RpcServer dry_server;
        auto dry_ctx = std::make_shared<Context>();
        dry_ctx->server = &dry_server;
        dry_ctx->scene = &scratch;
        register_scene_commands(dry_server, dry_ctx);
        const BatchRun dry = run_commands(dry_server, commands, true);
        if (dry.first_failure < commands.size()) return atomic_failure(dry, false);
    }
    // Observers (events.poll, resource subscriptions) read the change log
    // once the frame ends: keep its state, so a rolled-back batch leaves no
    // trace there either.
    scene::SceneChangeLog* log = scene::change_log(ctx.scene->registry());
    const std::optional<scene::SceneChangeLog> log_before =
        log != nullptr ? std::optional<scene::SceneChangeLog>(*log) : std::nullopt;
    BatchRun real = run_commands(*ctx.server, commands, true);
    if (real.first_failure == commands.size()) {
        return Json{{"atomic", true}, {"applied", true}, {"results", std::move(real.results)}};
    }
    const bool playing = ctx.services.playing && ctx.services.playing();
    if (playing) {
        return rpc_fail(rpc_code::failed,
                        "atomic batch: command " + std::to_string(real.first_failure) +
                            " failed on the live scene after succeeding on its copy, and play mode "
                            "prevents restoring the scene: commands before it stay applied (" +
                            real.results[real.first_failure]["error"]["message"].get<std::string>() +
                            ")");
    }
    scene::restore_scene(*ctx.scene, before);
    // The scene is as it was, ids included: observers are owed nothing (not
    // even restore_scene's scene_loaded).
    if (log != nullptr && log_before) *log = *log_before;
    return atomic_failure(real, true);
}

RpcResult scene_batch(Context& ctx, const Json& params) {
    core::JsonFields f(params, "");
    const Json* list = f.raw("commands");
    bool stop_on_error = true;
    bool atomic = false;
    const bool stop_given = f.has("stop_on_error");
    f.boolean("stop_on_error", stop_on_error).boolean("atomic", atomic);
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    if (atomic && stop_given && !stop_on_error) {
        return bad_params("stop_on_error: an atomic batch always stops at the first failure "
                          "(omit stop_on_error, or set atomic: false)");
    }
    if (list == nullptr || !list->is_array()) {
        return bad_params("commands: expected an array of {method, params}");
    }
    if (list->size() > k_max_commands) {
        return bad_params("commands: at most " + std::to_string(k_max_commands) +
                          " commands per batch");
    }

    // Validate the whole batch's shape before running any of it.
    std::vector<Command> commands;
    commands.reserve(list->size());
    for (std::size_t i = 0; i < list->size(); ++i) {
        const std::string ctx_name = "commands[" + std::to_string(i) + "]";
        core::JsonFields c((*list)[i], ctx_name);
        Command cmd;
        c.string("method", cmd.method, 128);
        const Json* p = c.raw("params");
        if (auto ok = finish(c); !ok) return std::unexpected(ok.error());
        if (cmd.method.empty()) return bad_params(ctx_name + ".method: required");
        if (cmd.method == "scene.batch") return bad_params(ctx_name + ": batches cannot nest");
        if (cmd.method.starts_with("edit.")) {
            return bad_params(ctx_name + ".method: '" + cmd.method +
                              "' cannot run in a batch (the batch is one undo step)");
        }
        if (atomic && std::ranges::find(k_atomic_methods, cmd.method) == k_atomic_methods.end()) {
            return bad_params(ctx_name + ".method: '" + cmd.method +
                              "' cannot run in an atomic batch, which can only undo scene edits "
                              "(allowed: " + atomic_method_list() + ")");
        }
        if (p != nullptr && !p->is_null()) {
            if (!p->is_object()) return bad_params(ctx_name + ".params: expected an object");
            cmd.params = *p;
        }
        commands.push_back(std::move(cmd));
    }

    if (!atomic) return Json{{"results", run_commands(*ctx.server, commands, stop_on_error).results}};
    return run_atomic(ctx, commands);
}

} // namespace

void register_batch_command(RpcServer& server, const ContextPtr& ctx) {
    server.add_method(
        "scene.batch",
        "Run several commands in order: {commands:[{method, params}], stop_on_error?=true, "
        "atomic?=false} -> {results:[{ok, result} | {ok:false, error}]}. \"@N\" in an "
        "entity/parent field is the id returned by command N (0-based). atomic: scene.* edits "
        "only, applied all or none ({atomic, applied, failed_command?, error?}). Deferred "
        "methods cannot be batched.",
        [ctx](const Json& p) { return scene_batch(*ctx, p); });
}

} // namespace engine::remote::world
