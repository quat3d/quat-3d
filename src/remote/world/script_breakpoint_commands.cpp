// script.break / script.watch / script.debug — breakpoints and watches that
// stop the game (ROADMAP A14.2, issue #331). The work is ScriptRuntime's
// (src/script/script_breakpoints.cpp): a stop pauses the simulation clock at
// the end of the frame, so debug.resume continues and debug.step advances
// frame by frame. Conditions and watches are Lua expressions evaluated on
// copies of the values in an environment of pure functions: they cannot
// change the game (docs/scripting.md, "Breakpoints and watches").

#include <cstdint>
#include <limits>
#include <string>

#include <nlohmann/json.hpp>

#include "engine/core/sim_clock.hpp"
#include "engine/scene/scene.hpp"
#include "engine/script/script_runtime.hpp"
#include "internal.hpp"

namespace engine::remote::world {

namespace {

constexpr std::size_t k_max_expression = 1024;

[[nodiscard]] std::expected<script::ScriptRuntime*, RpcError> scripts_of(const Context& ctx) {
    script::ScriptRuntime* rt = ctx.services.scripts ? ctx.services.scripts() : nullptr;
    if (rt == nullptr) return std::unexpected(unavailable("gameplay scripts").error());
    return rt;
}

[[nodiscard]] const char* mode_name(script::WatchBreak mode) {
    switch (mode) {
    case script::WatchBreak::change: return "change";
    case script::WatchBreak::truthy: return "true";
    case script::WatchBreak::never: return "never";
    }
    return "never";
}

// A stop at a module's first run (a line outside any callback) has no entity.
[[nodiscard]] Json maybe_entity(entt::entity e) { return e == entt::null ? Json(nullptr) : entity_json(e); }

[[nodiscard]] Json breakpoint_json(const script::ScriptBreakpoint& b) {
    Json out{{"id", b.id}, {"file", b.path}, {"line", b.line}, {"hits", b.hits}};
    if (!b.condition.empty()) out["condition"] = b.condition;
    if (!b.last_error.empty()) out["error"] = b.last_error;
    return out;
}

[[nodiscard]] Json watch_json(const script::ScriptWatch& w) {
    Json out{{"id", w.id},
             {"expr", w.expr},
             {"entity", entity_json(w.entity)},
             {"break", mode_name(w.mode)},
             {"value", w.value},
             {"evaluated", w.evaluated}};
    if (!w.error.empty()) out["error"] = w.error;
    return out;
}

[[nodiscard]] Json stop_json(const script::ScriptStop& s) {
    Json out{{"id", s.id},
             {"reason", s.reason},
             {"entity", maybe_entity(s.entity)},
             {"file", s.path},
             {"watches", s.watches}};
    out[s.reason == "breakpoint" ? "breakpoint" : "watch"] = s.source;
    if (s.reason == "breakpoint") {
        out["line"] = s.line;
        out["stack"] = s.stack;
    }
    return out;
}

[[nodiscard]] Json breakpoints_json(const script::ScriptRuntime& rt) {
    Json out = Json::array();
    for (const auto& b : rt.breakpoints()) out.push_back(breakpoint_json(b));
    return out;
}

[[nodiscard]] Json watches_json(const script::ScriptRuntime& rt) {
    Json out = Json::array();
    for (const auto& w : rt.watches()) out.push_back(watch_json(w));
    return out;
}

// `remove`: an id, or "all". Returns how many went.
template <typename RemoveOne, typename RemoveAll>
[[nodiscard]] std::expected<std::size_t, RpcError> remove_by(const Json& ref, std::size_t count,
                                                             RemoveOne&& one, RemoveAll&& all) {
    if (ref.is_string() && ref.get_ref<const std::string&>() == "all") {
        all();
        return count;
    }
    if (ref.is_number()) {
        // Through JsonFields like every external value: integral, in range.
        const Json wrapped{{"remove", ref}}; // JsonFields reads it by reference
        core::JsonFields f(wrapped, "");
        std::uint32_t id = 0;
        f.integer("remove", id, std::uint32_t{1}, std::numeric_limits<std::uint32_t>::max());
        if (auto ok = f.finish(); !ok) return std::unexpected(bad_params(ok.error().message).error());
        if (one(id)) return 1;
        return std::unexpected(
            bad_params("remove: no id " + std::to_string(id) + " (script.debug lists them)").error());
    }
    return std::unexpected(bad_params("remove: expected an id or \"all\"").error());
}

RpcResult script_break(Context& ctx, const Json& params) {
    auto rt = scripts_of(ctx);
    if (!rt) return std::unexpected(rt.error());
    core::JsonFields f(params, "");
    if (const Json* remove = f.raw("remove"); remove != nullptr) {
        if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
        auto n = remove_by(
            *remove, (*rt)->breakpoints().size(), [&](std::uint32_t id) { return (*rt)->remove_breakpoint(id); },
            [&] { (*rt)->clear_breakpoints(); });
        if (!n) return std::unexpected(n.error());
        return Json{{"removed", *n}, {"breakpoints", breakpoints_json(**rt)}};
    }
    std::string file;
    std::string condition;
    int line = 0;
    if (!f.has("file")) f.fail("file", "required (a script path as script.list shows it, e.g. guard.lua)");
    if (!f.has("line")) f.fail("line", "required (1-based line number)");
    f.string("file", file, 512).integer("line", line, 1, 1'000'000).string("condition", condition, k_max_expression);
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    auto bp = (*rt)->add_breakpoint(file, line, condition);
    if (!bp) return bad_params(bp.error().message);
    return Json{{"breakpoint", breakpoint_json(*bp)}, {"breakpoints", breakpoints_json(**rt)}};
}

RpcResult script_watch(Context& ctx, const Json& params) {
    auto rt = scripts_of(ctx);
    if (!rt) return std::unexpected(rt.error());
    core::JsonFields f(params, "");
    if (const Json* remove = f.raw("remove"); remove != nullptr) {
        if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
        auto n = remove_by(
            *remove, (*rt)->watches().size(), [&](std::uint32_t id) { return (*rt)->remove_watch(id); },
            [&] { (*rt)->clear_watches(); });
        if (!n) return std::unexpected(n.error());
        return Json{{"removed", *n}, {"watches", watches_json(**rt)}};
    }
    const entt::registry& r = ctx.scene->registry();
    auto e = required_entity(f, r, "entity");
    std::string expr;
    std::string mode = "change";
    if (!f.has("expr")) f.fail("expr", "required (a Lua expression over self, e.g. self.hp < 10)");
    f.string("expr", expr, k_max_expression).string("break", mode, 16);
    if (mode != "change" && mode != "true" && mode != "never") {
        f.fail("break", "expected change (stop when the value changes), true (stop while it holds) "
                        "or never (only report it)");
    }
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    if (!e) return std::unexpected(e.error());
    if (!(*rt)->running()) {
        return rpc_fail(rpc_code::failed, "no script session is running: watches read a running "
                                          "script's self (sim.play first)");
    }
    const script::WatchBreak m = mode == "change" ? script::WatchBreak::change
                                 : mode == "true" ? script::WatchBreak::truthy
                                                  : script::WatchBreak::never;
    auto w = (*rt)->add_watch(expr, *e, m);
    if (!w) return bad_params(w.error().message);
    return Json{{"watch", watch_json(*w)}, {"watches", watches_json(**rt)}};
}

RpcResult script_debug(Context& ctx, const Json& params) {
    core::JsonFields f(params, "");
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    auto rt = scripts_of(ctx);
    if (!rt) return std::unexpected(rt.error());
    const auto& stop = (*rt)->stopped();
    Json out{{"running", (*rt)->running()},
             {"breakpoints", breakpoints_json(**rt)},
             {"watches", watches_json(**rt)},
             {"stopped", stop ? stop_json(*stop) : Json(nullptr)}};
    if (ctx.services.sim_clock != nullptr) out["paused"] = ctx.services.sim_clock->state().paused;
    return out;
}

} // namespace

void register_script_breakpoint_commands(RpcServer& server, const ContextPtr& ctx) {
    server.add_method("script.break",
                      "Set a script breakpoint: {file, line, condition?} -> {breakpoint, breakpoints}; "
                      "or {remove: id|\"all\"} -> {removed, breakpoints}. A hit pauses the game at the "
                      "end of the frame (debug.resume / debug.step continue).",
                      [ctx](const Json& p) { return script_break(*ctx, p); });
    server.add_method("script.watch",
                      "Watch a Lua expression over a running script's self each frame: {expr, entity, "
                      "break?=change|true|never} -> {watch, watches}; or {remove: id|\"all\"}.",
                      [ctx](const Json& p) { return script_watch(*ctx, p); });
    server.add_method("script.debug",
                      "Breakpoints, watches and where the game stopped: {} -> {running, breakpoints, "
                      "watches, stopped: {id, reason, entity, file, line?, stack?, watches}|null, paused}.",
                      [ctx](const Json& p) { return script_debug(*ctx, p); });
}

} // namespace engine::remote::world
