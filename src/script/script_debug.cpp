// ScriptRuntime's debugging entry points (ROADMAP A10.3 / A14.2, #327):
// inspect, call and eval — see engine/script/script_runtime.hpp and
// docs/scripting.md ("Debugging scripts").
//
// Threat model: the remote endpoint that reaches these is loopback-only and
// token-gated, and compiled out of shipping players. Everything here acts on
// the play session's own Lua state through the scripts' sandbox: no io, os,
// debug, package, load or dofile; the library and engine tables are
// read-only proxies; limit errors are sticky (lua_vm.cpp), so code cannot
// catch its way past the instruction or memory budget.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "lua_snapshot.hpp"
#include "runtime_impl.hpp"

namespace engine::script {

namespace {

using Json = nlohmann::json;
using detail::Snapshot;
using detail::k_max_string;

constexpr std::size_t k_max_print_lines = 200;
constexpr std::size_t k_max_print_bytes = 16U << 10;
constexpr std::size_t k_max_args = 16;

[[nodiscard]] std::unexpected<core::Error> fail(std::string message) {
    return std::unexpected(core::Error{std::move(message)});
}

[[nodiscard]] bool is_identifier(std::string_view s) {
    if (s.empty() || s.size() > 64) return false;
    const auto alpha = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; };
    if (!alpha(s[0])) return false;
    return std::ranges::all_of(s, [&](char c) { return alpha(c) || (c >= '0' && c <= '9'); });
}


// A number as Lua's tostring writes it (lobject.c, tostringbuff): integers
// with LUA_INTEGER_FMT, floats with LUA_NUMBER_FMT plus ".0" when that
// looks like an integer. Formatted here rather than by lua_tolstring, which
// allocates in the Lua state (see capture_print).
void append_number(lua_State* L, int index, std::string& out) {
    char buf[64];
    int n = 0;
    if (lua_isinteger(L, index) != 0) {
        n = std::snprintf(buf, sizeof buf, LUA_INTEGER_FMT, static_cast<LUAI_UACINT>(lua_tointeger(L, index)));
    } else {
        n = std::snprintf(buf, sizeof buf - 2, LUA_NUMBER_FMT,
                          static_cast<LUAI_UACNUMBER>(lua_tonumber(L, index)));
        if (n > 0 && buf[std::strspn(buf, "-0123456789")] == '\0') {
            buf[n++] = '.';
            buf[n++] = '0';
        }
    }
    if (n > 0) out.append(buf, static_cast<std::size_t>(std::min<int>(n, static_cast<int>(sizeof buf) - 1)));
}

// print() for eval: the line into the session's capture (bounded), not the
// log; nothing once the eval that made it has returned.
//
// It must never raise a Lua error: a longjmp out of here would skip the
// std::string's destructor (lua_vm.cpp: C callbacks hold no C++ objects
// with destructors where they raise). So it makes no Lua allocation:
// strings are read in place, numbers formatted in C++, and no __tostring
// runs (that would also run script code outside this function's budget).
int capture_print(lua_State* L) {
    auto* capture = static_cast<detail::EvalOutput*>(lua_touserdata(L, lua_upvalueindex(1)));
    if (!capture->active) return 0;
    const std::size_t room = capture->bytes < k_max_print_bytes ? k_max_print_bytes - capture->bytes : 0;
    if (capture->lines.size() >= k_max_print_lines || room == 0) {
        capture->truncated = true;
        return 0;
    }
    std::string line;
    const int n = lua_gettop(L);
    for (int i = 1; i <= n; ++i) {
        if (i > 1) line += '\t';
        switch (lua_type(L, i)) {
        case LUA_TSTRING: {
            std::size_t len = 0;
            const char* s = lua_tolstring(L, i, &len); // a string already: no conversion
            line.append(s, std::min(len, room + 1)); // never copy more than can be kept
            break;
        }
        case LUA_TNUMBER: append_number(L, i, line); break;
        case LUA_TBOOLEAN: line += lua_toboolean(L, i) != 0 ? "true" : "false"; break;
        case LUA_TNIL: line += "nil"; break;
        default: line += std::string("<") + luaL_typename(L, i) + ">"; break;
        }
        if (line.size() > room) {
            capture->truncated = true;
            return 0;
        }
    }
    capture->bytes += line.size();
    capture->lines.push_back(std::move(line));
    return 0;
}

} // namespace

std::expected<nlohmann::json, core::Error> ScriptRuntime::inspect(entt::entity entity,
                                                                  const InspectOptions& options) const {
    if (!impl_->session) return fail("no script session is running (start play mode: sim.play)");
    detail::Instance* inst = impl_->session->find(entity);
    if (inst == nullptr) return fail("entity: no running script on it (script.list shows them)");
    lua_State* L = impl_->session->vm->state();
    const int base = lua_gettop(L);
    inst->self.push(L);
    for (std::size_t i = 0; i < options.path.size(); ++i) {
        if (lua_type(L, -1) != LUA_TTABLE) {
            lua_settop(L, base);
            return fail("path[" + std::to_string(i) + "]: '" + (i > 0 ? options.path[i - 1] : "self") +
                        "' is not a table");
        }
        lua_pushlstring(L, options.path[i].data(), options.path[i].size());
        lua_rawget(L, -2);
        lua_remove(L, -2);
    }
    Snapshot snap(L, std::max<std::size_t>(options.depth, 1), options.max_entries);
    if (lua_checkstack(L, Snapshot::stack_slots(std::max<std::size_t>(options.depth, 1))) == 0) {
        lua_settop(L, base);
        return fail("out of Lua stack space");
    }
    Json value = snap.value(-1, 0);
    lua_settop(L, base);
    return Json{{"entity", entt::to_integral(entity)},
                {"script", inst->path},
                {"failed", inst->failed},
                {"value", std::move(value)},
                {"truncated", snap.truncated()}};
}

std::expected<nlohmann::json, core::Error> ScriptRuntime::call(entt::entity entity, std::string_view fn,
                                                               const nlohmann::json& args) {
    if (!impl_->session) return fail("no script session is running (start play mode: sim.play)");
    if (!is_identifier(fn)) {
        return fail("fn: expected the name of a function the script defines (an identifier, not a "
                    "path or expression)");
    }
    if (!args.is_array() || args.size() > k_max_args) {
        return fail("args: expected an array of at most " + std::to_string(k_max_args) + " values");
    }
    detail::Instance* inst = impl_->session->find(entity);
    if (inst == nullptr) return fail("entity: no running script on it (script.list shows them)");
    if (inst->failed) return fail("entity: its script failed and is disabled (script.list says why)");
    // Raw lookups on the script's own tables: never a global, a library or
    // an engine function reached through an __index fallback.
    const std::string name(fn);
    sol::object f = inst->self.raw_get<sol::object>(name);
    if (f.get_type() == sol::type::lua_nil) f = inst->module.raw_get<sol::object>(name);
    lua_State* L = impl_->session->vm->state();
    const int base = lua_gettop(L);
    f.push(L);
    const bool lua_function = lua_type(L, -1) == LUA_TFUNCTION && lua_iscfunction(L, -1) == 0;
    if (!lua_function) {
        lua_settop(L, base);
        return fail("fn: '" + name + "' is not a Lua function of " + inst->path +
                    " (call only what the script defines on self or its module)");
    }
    inst->self.push(L);
    for (const Json& a : args) detail::json_to_lua(L, a).push(L);
    // Tag log lines with the script and its entity, as a callback does
    // (debug.log {entity}).
    impl_->session->ctx.current_path = inst->path;
    impl_->session->ctx.current_entity = inst->entity;
    auto ok = impl_->session->vm->call_on_stack(base, static_cast<int>(args.size()) + 1);
    impl_->session->ctx.current_path.clear();
    impl_->session->ctx.current_entity = entt::null;
    if (!ok) {
        impl_->fail_instance(*inst, name + " (script.call): " + ok.error());
        impl_->flush_destroys(); // scene.destroy queued before the error
        return fail(name + ": " + ok.error());
    }
    Snapshot snap(L, 3, 200);
    Json results = snap.results(base + 1, lua_gettop(L));
    lua_settop(L, base);
    impl_->flush_destroys();
    return Json{{"results", std::move(results)}, {"truncated", snap.truncated()}};
}

std::expected<ScriptRuntime::EvalResult, core::Error>
ScriptRuntime::eval(std::string_view code, std::optional<entt::entity> entity, std::uint64_t instructions) {
    if (!impl_->session) return fail("no script session is running (start play mode: sim.play)");
    detail::Instance* inst = nullptr;
    if (entity) {
        inst = impl_->session->find(*entity);
        if (inst == nullptr) return fail("entity: no running script on it (script.list shows them)");
    }
    detail::LuaVm& vm = *impl_->session->vm;
    lua_State* L = vm.state();
    const int base = lua_gettop(L);
    auto env = vm.load_chunk(code, "eval");
    if (!env) return fail("compile error: " + env.error());
    detail::EvalOutput& capture = impl_->session->eval_output;
    capture = detail::EvalOutput{};
    // `print` and `self` live in the eval's own environment.
    env->push(L);
    lua_pushlightuserdata(L, &capture);
    lua_pushcclosure(L, &capture_print, 1);
    lua_setfield(L, -2, "print");
    if (inst != nullptr) {
        inst->self.push(L);
        lua_setfield(L, -2, "self");
    }
    lua_pop(L, 1); // the environment; the function is on top
    const std::uint64_t cap = std::min(instructions, vm.limits().call_instructions);
    const std::uint64_t previous = vm.set_call_instructions(std::max<std::uint64_t>(cap, 1));
    if (inst != nullptr) {
        impl_->session->ctx.current_path = inst->path;
        impl_->session->ctx.current_entity = inst->entity;
    }
    capture.active = true;
    auto ok = vm.call_on_stack(base, 0);
    capture.active = false;
    impl_->session->ctx.current_path.clear();
    impl_->session->ctx.current_entity = entt::null;
    (void)vm.set_call_instructions(previous);
    if (!ok) {
        impl_->flush_destroys(); // scene.destroy queued before the error
        return fail(ok.error());
    }
    Snapshot snap(L, 3, 200);
    EvalResult result;
    result.values = snap.results(base + 1, lua_gettop(L));
    lua_settop(L, base);
    impl_->flush_destroys();
    result.output = std::move(capture.lines);
    result.output_truncated = capture.truncated || snap.truncated();
    return result;
}

} // namespace engine::script
