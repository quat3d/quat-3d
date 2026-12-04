// Breakpoints and watches for gameplay scripts (ROADMAP A14.2, #331): see
// engine/script/script_runtime.hpp and docs/scripting.md ("Breakpoints and
// watches").
//
// A breakpoint cannot suspend the frame: callbacks run inside the frame loop,
// on the main thread, under protected calls. So the line hook only records a
// hit (the stack and its locals, as data), the callback runs to its end, and
// at the end of update() the first hit whose condition holds becomes the
// stop: the simulation clock pauses, so the frame finishes and the game holds
// before the next one. That is deterministic, and continuing resumes exactly
// where the game was. Conditions and watches run then, on copies of the
// values, in an environment with the pure libraries only (LuaVm::
// load_expression), so evaluating them cannot change the game.

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <format>
#include <string>
#include <string_view>
#include <utility>

#include <entt/entity/registry.hpp>

#include "engine/core/log.hpp"
#include "engine/core/sim_clock.hpp"
#include "engine/core/utf8_path.hpp"
#include "engine/script/script_source.hpp"
#include "engine/scene/scene.hpp"
#include "engine/scene/scene_changes.hpp"
#include "lua_snapshot.hpp"
#include "runtime_impl.hpp"

namespace engine::script {

namespace {

using Json = nlohmann::json;

constexpr int           k_max_frames = 16;    // stack frames captured per hit
constexpr int           k_max_locals = 64;    // locals captured per frame
constexpr std::size_t   k_local_entries = 64; // table entries per frame's locals
constexpr std::size_t   k_local_depth = 2;
constexpr std::size_t   k_max_breakpoints = 256;
constexpr std::size_t   k_max_watches = 64;
constexpr std::size_t   k_max_expression = 1024; // characters
constexpr std::uint64_t k_eval_instructions = 100'000;

[[nodiscard]] std::unexpected<core::Error> fail(std::string message) {
    return std::unexpected(core::Error{std::move(message)});
}

// One stack frame's locals as JSON; temporaries ("(temporary)", "(for
// state)") are left out. Called from the hook: nothing here allocates in Lua
// or raises.
[[nodiscard]] Json frame_locals(lua_State* L, lua_Debug* frame) {
    Json locals = Json::object();
    if (lua_checkstack(L, detail::Snapshot::stack_slots(k_local_depth) + 2) == 0) return locals;
    detail::Snapshot snap(L, k_local_depth, k_local_entries);
    for (int i = 1; i <= k_max_locals; ++i) {
        const char* name = lua_getlocal(L, frame, i);
        if (name == nullptr) break;
        if (name[0] != '(') locals[name] = snap.value(-1, 0);
        lua_pop(L, 1);
    }
    return locals;
}

// The call stack at a hook, innermost first.
[[nodiscard]] Json capture_stack(lua_State* L) {
    Json stack = Json::array();
    lua_Debug frame{};
    for (int level = 0; level < k_max_frames && lua_getstack(L, level, &frame) != 0; ++level) {
        if (lua_getinfo(L, "Sln", &frame) == 0) break;
        const std::string_view what = frame.what != nullptr ? frame.what : "";
        if (what == "C") {
            stack.push_back(Json{{"function", frame.name != nullptr ? frame.name : "<engine>"}});
            continue;
        }
        const char* source = frame.source != nullptr ? frame.source : "";
        const char* path = source[0] == '@' ? source + 1 : source;
        // Callbacks the engine calls have no name: label them as Lua's
        // traceback does, by where they are defined.
        Json f{{"function", frame.name != nullptr ? std::string(frame.name)
                            : what == "main"     ? std::string("<chunk>")
                                                 : std::format("<{}:{}>", path, frame.linedefined)}};
        f["path"] = path;
        f["line"] = frame.currentline;
        f["locals"] = frame_locals(L, &frame);
        stack.push_back(std::move(f));
    }
    return stack;
}

// Compiles `expr` as an expression in a scratch state: errors are reported
// when the breakpoint or watch is set, not first at a hit.
[[nodiscard]] std::expected<void, core::Error> check_expression(std::string_view what,
                                                                std::string_view expr) {
    if (expr.size() > k_max_expression) {
        return fail(std::format("{}: at most {} characters", what, k_max_expression));
    }
    lua_State* L = luaL_newstate();
    if (L == nullptr) return fail("cannot create a Lua state");
    const std::string code = "return (" + std::string(expr) + "\n)";
    const int status = luaL_loadbufferx(L, code.data(), code.size(), "=expression", "t");
    std::string message;
    if (status != LUA_OK) message = lua_tostring(L, -1) != nullptr ? lua_tostring(L, -1) : "error";
    lua_close(L);
    if (status != LUA_OK) return fail(std::format("{}: not a Lua expression: {}", what, message));
    return {};
}

// The line count of a script path as script.list shows it. The file is read
// through the confined walk (read_script: core::read_confined below
// assets/scripts/), so a symlink cannot lead it out of the folder; the
// lexical checks first give the precise errors.
[[nodiscard]] std::expected<int, core::Error> script_lines(const core::ConfinedRoot& root,
                                                           std::string_view path) {
    if (!core::is_valid_utf8(path)) return fail("file: not valid UTF-8");
    const std::filesystem::path rel = core::path_from_utf8(path);
    if (path.empty() || rel.is_absolute() || rel.has_root_name() || rel.has_root_directory() ||
        std::ranges::any_of(rel, [](const std::filesystem::path& part) { return part == ".."; })) {
        return fail("file: a script path relative to assets/scripts/ (as script.list shows it)");
    }
    if (rel.extension() != ".lua") return fail("file: expected a .lua script");
    auto source = read_script(root, path);
    if (!source) return fail("file: " + source.error().message);
    int lines = 0;
    for (const char c : *source) lines += c == '\n' ? 1 : 0;
    if (!source->empty() && source->back() != '\n') ++lines; // a last line without newline
    return lines;
}

[[nodiscard]] Json watches_json(const std::vector<ScriptWatch>& watches) {
    Json out = Json::array();
    for (const ScriptWatch& w : watches) {
        Json entry{{"id", w.id}, {"expr", w.expr}, {"value", w.value}};
        if (!w.error.empty()) entry["error"] = w.error;
        out.push_back(std::move(entry));
    }
    return out;
}

} // namespace

void detail::Debugger::rebuild_lines() {
    lines.clear();
    for (const ScriptBreakpoint& bp : breakpoints) lines.push_back(bp.line);
    std::ranges::sort(lines);
    lines.erase(std::ranges::unique(lines).begin(), lines.end());
}

// The line hook: records a hit when a breakpoint's line runs. It never
// raises a Lua error and allocates nothing in Lua (Snapshot reads raw);
// native_enter keeps lua_checkstack's growth from tripping the call's memory
// budget while C++ objects are alive.
void ScriptRuntime::Impl::on_line(lua_State* L, lua_Debug* ar, void* user) {
    auto& impl = *static_cast<Impl*>(user);
    detail::Debugger& d = impl.debugger;
    if (d.evaluating || !d.in_frame || d.stop || impl.session == nullptr) return;
    if (!std::binary_search(d.lines.begin(), d.lines.end(), ar->currentline)) return;
    if (lua_getinfo(L, "S", ar) == 0 || ar->source == nullptr || ar->source[0] != '@') return;
    const std::string_view path(ar->source + 1);
    for (ScriptBreakpoint& bp : d.breakpoints) {
        if (bp.line != ar->currentline || bp.path != path) continue;
        ++bp.hits;
        if (d.hits.size() >= detail::Debugger::k_max_hits) continue;
        // An unconditional breakpoint stops at its first hit: later ones in
        // the frame add nothing.
        const bool decided = std::ranges::any_of(d.hits, [&](const detail::Debugger::Hit& h) {
            return h.breakpoint == bp.id && bp.condition.empty();
        });
        if (decided) continue;
        detail::native_enter(L);
        d.hits.push_back({bp.id, impl.session->ctx.current_entity, capture_stack(L)});
        (void)detail::native_leave(L);
    }
}

void ScriptRuntime::Impl::sync_line_hook() {
    if (!session) return;
    session->vm->set_line_hook(debugger.breakpoints.empty() ? nullptr : &on_line, this);
}

bool ScriptRuntime::Impl::holding() const {
    const core::SimClock* clock = services.sim_clock;
    return debugger.stop && clock != nullptr && clock->state().sim_frames == debugger.stop->frame;
}

void ScriptRuntime::Impl::debug_frame_begin() {
    // update() runs past holding() only once the simulation advanced to a
    // new frame (continue, step, debug.resume), or without a clock: the
    // previous stop is history.
    debugger.hits.clear();
    debugger.stop.reset();
    debugger.in_frame = true;
}

void ScriptRuntime::Impl::debug_frame_end() {
    detail::Debugger& d = debugger;
    d.in_frame = false; // the frame's lines have run
    if (!session || (d.hits.empty() && d.watches.empty())) return;
    detail::Session& s = *session;
    detail::LuaVm&   vm = *s.vm;
    lua_State*       L = vm.state();
    d.evaluating = true;
    const std::uint64_t previous_budget = vm.set_call_instructions(k_eval_instructions);

    // Evaluates `expr` with `bind` filling its environment; the value as JSON.
    const auto evaluate = [&](std::string_view expr, std::string_view name,
                              auto&& bind) -> std::expected<Json, std::string> {
        const int base = lua_gettop(L);
        auto env = vm.load_expression(expr, name);
        if (!env) return std::unexpected(env.error());
        bind(*env);
        if (auto ok = vm.call_on_stack(base, 0); !ok) return std::unexpected(ok.error());
        Json value = nullptr;
        if (lua_gettop(L) > base && lua_checkstack(L, detail::Snapshot::stack_slots(3)) != 0) {
            detail::Snapshot snap(L, 3, 200);
            value = snap.value(base + 1, 0);
        }
        lua_settop(L, base);
        return value;
    };

    std::optional<ScriptStop> stop;
    for (const detail::Debugger::Hit& hit : d.hits) {
        auto bp = std::ranges::find(d.breakpoints, hit.breakpoint, &ScriptBreakpoint::id);
        if (bp == d.breakpoints.end()) continue;
        bool fire = bp->condition.empty();
        if (!fire) {
            const Json& locals = hit.stack.empty() ? Json::object() : hit.stack[0].value("locals", Json::object());
            auto r = evaluate(bp->condition, "condition", [&](sol::table& env) {
                for (auto it = locals.begin(); it != locals.end(); ++it) {
                    env[it.key()] = detail::json_to_lua(L, *it);
                }
            });
            if (r) {
                fire = !r->is_null() && *r != false;
                bp->last_error.clear();
            } else {
                bp->last_error = r.error();
            }
        }
        if (!fire) continue;
        stop.emplace();
        stop->reason = "breakpoint";
        stop->source = bp->id;
        stop->entity = hit.entity;
        stop->path = bp->path;
        stop->line = bp->line;
        stop->stack = hit.stack;
        break;
    }
    d.hits.clear();

    for (ScriptWatch& w : d.watches) {
        detail::Instance* inst = s.find(w.entity);
        if (inst == nullptr) {
            w.error = "no running script on the entity";
            continue;
        }
        Json self_copy = nullptr;
        {
            const int base = lua_gettop(L);
            inst->self.push(L);
            if (lua_checkstack(L, detail::Snapshot::stack_slots(3)) != 0) {
                detail::Snapshot snap(L, 3, 200);
                self_copy = snap.value(-1, 0);
            }
            lua_settop(L, base);
        }
        auto r = evaluate(w.expr, "watch",
                          [&](sol::table& env) { env["self"] = detail::json_to_lua(L, self_copy); });
        if (!r) {
            w.error = r.error();
            continue;
        }
        w.error.clear();
        const bool changed = w.evaluated && *r != w.value;
        w.value = std::move(*r);
        const bool first = !w.evaluated;
        w.evaluated = true;
        const bool truthy = !w.value.is_null() && w.value != false;
        const bool fire = (w.mode == WatchBreak::change && changed && !first) ||
                          (w.mode == WatchBreak::truthy && truthy);
        if (fire && !stop) {
            stop.emplace();
            stop->reason = "watch";
            stop->source = w.id;
            stop->entity = w.entity;
            stop->path = inst->path;
        }
    }
    (void)vm.set_call_instructions(previous_budget);
    d.evaluating = false;
    if (!stop) return;

    stop->id = d.next_stop++;
    stop->watches = watches_json(d.watches);
    if (services.sim_clock != nullptr) {
        stop->frame = services.sim_clock->state().sim_frames;
        // A stop ends a debug.step run too: the steps queued behind it would
        // carry the game past the stop (their debug.step reply says so).
        services.sim_clock->pause();
        services.sim_clock->cancel_steps();
    }
    entt::registry&     r = s.ctx.scene->registry();
    const auto          id = static_cast<std::uint32_t>(entt::to_integral(stop->entity));
    const std::string   where = stop->reason == "breakpoint"
                                    ? std::format("{}:{} (breakpoint {})", stop->path, stop->line, stop->source)
                                    : std::format("watch {} on {}", stop->source, stop->path);
    core::log_message(core::LogLevel::info, "script",
                      std::format("stopped at {}, entity {}", where, detail::describe_entity(r, stop->entity)),
                      id);
    if (scene::SceneChangeLog* log = scene::change_log(r)) {
        log->note(core::EventKind::script_stopped, id, stop->id);
    }
    d.stop = std::move(stop);
}

std::expected<ScriptBreakpoint, core::Error>
ScriptRuntime::add_breakpoint(std::string_view path, int line, std::string_view condition) {
    detail::Debugger& d = impl_->debugger;
    if (d.breakpoints.size() >= k_max_breakpoints) {
        return fail(std::format("at most {} breakpoints (remove some)", k_max_breakpoints));
    }
    auto counted = script_lines(impl_->options.scripts, path);
    if (!counted) return std::unexpected(counted.error());
    const int lines = *counted;
    if (line < 1 || line > lines) {
        return fail(std::format("line: {} has {} lines", path, lines));
    }
    if (!condition.empty()) {
        if (auto ok = check_expression("condition", condition); !ok) return std::unexpected(ok.error());
    }
    ScriptBreakpoint bp;
    bp.id = d.next_id++;
    bp.path = core::path_to_generic_utf8(core::path_from_utf8(path));
    bp.line = line;
    bp.condition = std::string(condition);
    d.breakpoints.push_back(bp);
    d.rebuild_lines();
    impl_->sync_line_hook();
    return bp;
}

bool ScriptRuntime::remove_breakpoint(std::uint32_t id) {
    detail::Debugger& d = impl_->debugger;
    const auto erased = std::erase_if(d.breakpoints, [&](const ScriptBreakpoint& b) { return b.id == id; });
    d.rebuild_lines();
    impl_->sync_line_hook();
    return erased > 0;
}

void ScriptRuntime::clear_breakpoints() {
    impl_->debugger.breakpoints.clear();
    impl_->debugger.rebuild_lines();
    impl_->sync_line_hook();
}

const std::vector<ScriptBreakpoint>& ScriptRuntime::breakpoints() const {
    return impl_->debugger.breakpoints;
}

std::expected<ScriptWatch, core::Error> ScriptRuntime::add_watch(std::string_view expr,
                                                                 entt::entity entity,
                                                                 WatchBreak mode) {
    detail::Debugger& d = impl_->debugger;
    if (d.watches.size() >= k_max_watches) {
        return fail(std::format("at most {} watches (remove some)", k_max_watches));
    }
    if (expr.empty()) return fail("expr: a Lua expression over self, e.g. self.hp < 10");
    if (auto ok = check_expression("expr", expr); !ok) return std::unexpected(ok.error());
    ScriptWatch w;
    w.id = d.next_id++;
    w.expr = std::string(expr);
    w.entity = entity;
    w.mode = mode;
    d.watches.push_back(w);
    return w;
}

bool ScriptRuntime::remove_watch(std::uint32_t id) {
    return std::erase_if(impl_->debugger.watches, [&](const ScriptWatch& w) { return w.id == id; }) > 0;
}

void ScriptRuntime::clear_watches() { impl_->debugger.watches.clear(); }

const std::vector<ScriptWatch>& ScriptRuntime::watches() const { return impl_->debugger.watches; }

const std::optional<ScriptStop>& ScriptRuntime::stopped() const { return impl_->debugger.stop; }

void ScriptRuntime::clear_stop() { impl_->debugger.stop.reset(); }

} // namespace engine::script
