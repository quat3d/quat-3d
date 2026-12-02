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

#include "runtime_impl.hpp"

namespace engine::script {

namespace {

using Json = nlohmann::json;

constexpr std::size_t k_max_string = 1024;
constexpr std::size_t k_max_print_lines = 200;
constexpr std::size_t k_max_print_bytes = 16U << 10;
constexpr std::size_t k_max_args = 16;
// What one inspect / call / eval may hand back: top-level results, and the
// bytes of every string and key in them (with the entry budget, this caps
// the JSON the main thread builds, whatever the Lua side returned).
constexpr std::size_t k_max_results = 64;
constexpr std::size_t k_max_snapshot_bytes = std::size_t{1} << 20;

[[nodiscard]] std::unexpected<core::Error> fail(std::string message) {
    return std::unexpected(core::Error{std::move(message)});
}

[[nodiscard]] bool is_identifier(std::string_view s) {
    if (s.empty() || s.size() > 64) return false;
    const auto alpha = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; };
    if (!alpha(s[0])) return false;
    return std::ranges::all_of(s, [&](char c) { return alpha(c) || (c >= '0' && c <= '9'); });
}

// Lua -> JSON for inspection: raw reads only (lua_next, lua_rawget), so no
// metamethod and no script code runs; bounded in depth and size; cycles and
// non-data values become descriptive strings.
class Snapshot {
public:
    Snapshot(lua_State* L, std::size_t depth, std::size_t max_entries)
        : L_(L), depth_(depth), budget_(max_entries) {}

    // Lua stack slots a snapshot of this depth may need above the top (a
    // table level holds a key, a value and sol's usertype checks). After a
    // LUA_MULTRET call there may be none free, so callers reserve them.
    [[nodiscard]] static int stack_slots(std::size_t depth) { return static_cast<int>(depth) * 4 + 16; }

    // The values at stack indices first..last, as a JSON array: at most
    // k_max_results of them, each charged to the entry budget.
    [[nodiscard]] Json results(int first, int last) {
        Json out = Json::array();
        if (first <= last && lua_checkstack(L_, stack_slots(depth_)) == 0) {
            truncated_ = true;
            return out;
        }
        for (int i = first; i <= last; ++i) {
            if (out.size() >= k_max_results || budget_ == 0) {
                truncated_ = true;
                break;
            }
            --budget_;
            out.push_back(value(i, 0));
        }
        return out;
    }

    [[nodiscard]] Json value(int index, std::size_t level) {
        index = lua_absindex(L_, index);
        switch (lua_type(L_, index)) {
        case LUA_TNIL: return nullptr;
        case LUA_TBOOLEAN: return lua_toboolean(L_, index) != 0;
        case LUA_TNUMBER: {
            if (lua_isinteger(L_, index) != 0) return static_cast<std::int64_t>(lua_tointeger(L_, index));
            const double d = lua_tonumber(L_, index);
            if (std::isfinite(d)) return d;
            return std::isnan(d) ? "nan" : (d > 0 ? "inf" : "-inf");
        }
        case LUA_TSTRING: {
            std::size_t len = 0;
            const char* s = lua_tolstring(L_, index, &len);
            if (!charge(std::min(len, k_max_string))) return "<truncated>";
            if (len <= k_max_string) return std::string(s, len);
            truncated_ = true;
            return std::string(s, k_max_string) + "...";
        }
        case LUA_TTABLE: return table(index, level);
        case LUA_TFUNCTION: return lua_iscfunction(L_, index) != 0 ? "<engine function>" : "<function>";
        case LUA_TTHREAD: return "<coroutine>";
        case LUA_TUSERDATA:
        case LUA_TLIGHTUSERDATA: return userdata(index);
        default: return "<value>";
        }
    }

    [[nodiscard]] bool truncated() const { return truncated_; }

private:
    // Takes `size` bytes from the byte budget; false (and truncated) once
    // it is spent.
    [[nodiscard]] bool charge(std::size_t size) {
        if (size > bytes_) {
            bytes_ = 0;
            truncated_ = true;
            return false;
        }
        bytes_ -= size;
        return true;
    }

    [[nodiscard]] Json userdata(int index) {
        if (sol::stack::check<detail::ScriptEntity>(L_, index, sol::no_panic)) {
            const auto e = sol::stack::get<detail::ScriptEntity>(L_, index);
            return Json{{"entity", e.id == entt::null ? Json(nullptr) : Json(entt::to_integral(e.id))}};
        }
        if (sol::stack::check<glm::vec3>(L_, index, sol::no_panic)) {
            const glm::vec3 v = sol::stack::get<glm::vec3>(L_, index);
            return Json::array({v.x, v.y, v.z});
        }
        if (sol::stack::check<glm::quat>(L_, index, sol::no_panic)) {
            const glm::quat q = sol::stack::get<glm::quat>(L_, index);
            return Json{{"quat", Json::array({q.x, q.y, q.z, q.w})}};
        }
        return "<userdata>";
    }

    [[nodiscard]] Json table(int index, std::size_t level) {
        const void* id = lua_topointer(L_, index);
        if (open_.contains(id)) return "<cycle>";
        const std::size_t length = lua_rawlen(L_, index);
        if (level >= depth_) {
            truncated_ = true;
            return "<table>";
        }
        open_.insert(id);
        // An array when its keys are exactly 1..#t.
        std::size_t keys = 0;
        bool array = true;
        lua_pushnil(L_);
        while (lua_next(L_, index) != 0) {
            ++keys;
            if (lua_type(L_, -2) != LUA_TNUMBER || lua_isinteger(L_, -2) == 0 ||
                lua_tointeger(L_, -2) < 1 || static_cast<std::size_t>(lua_tointeger(L_, -2)) > length) {
                array = false;
            }
            lua_pop(L_, 1);
        }
        array = array && keys == length && length > 0;
        Json out = array ? Json::array() : Json::object();
        if (array) {
            for (std::size_t i = 1; i <= length; ++i) {
                if (budget_ == 0) {
                    truncated_ = true;
                    break;
                }
                --budget_;
                lua_rawgeti(L_, index, static_cast<lua_Integer>(i));
                out.push_back(value(-1, level + 1));
                lua_pop(L_, 1);
            }
        } else {
            lua_pushnil(L_);
            while (lua_next(L_, index) != 0) {
                if (budget_ == 0) {
                    truncated_ = true;
                    lua_pop(L_, 2);
                    break;
                }
                --budget_;
                // Keys are copied before converting: lua_tolstring on a number
                // key in place would break lua_next.
                std::string key;
                switch (lua_type(L_, -2)) {
                case LUA_TSTRING: {
                    std::size_t len = 0;
                    const char* s = lua_tolstring(L_, -2, &len);
                    key.assign(s, std::min(len, k_max_string));
                    break;
                }
                case LUA_TNUMBER:
                    key = lua_isinteger(L_, -2) != 0 ? std::to_string(lua_tointeger(L_, -2))
                                                     : std::to_string(lua_tonumber(L_, -2));
                    break;
                case LUA_TBOOLEAN: key = lua_toboolean(L_, -2) != 0 ? "true" : "false"; break;
                default: key = std::string("<") + luaL_typename(L_, -2) + ">"; break;
                }
                if (!charge(key.size())) {
                    lua_pop(L_, 2);
                    break;
                }
                out[key] = value(-1, level + 1);
                lua_pop(L_, 1);
            }
        }
        open_.erase(id);
        return out;
    }

    lua_State*                      L_;
    std::size_t                     depth_;
    std::size_t                     budget_;
    std::size_t                     bytes_ = k_max_snapshot_bytes;
    bool                            truncated_ = false;
    std::unordered_set<const void*> open_; // tables on the current path
};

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
    impl_->session->ctx.current_path = inst->path;
    auto ok = impl_->session->vm->call_on_stack(base, static_cast<int>(args.size()) + 1);
    impl_->session->ctx.current_path.clear();
    if (!ok) {
        impl_->fail_instance(*inst, name + " (script.call): " + ok.error());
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
    if (inst != nullptr) impl_->session->ctx.current_path = inst->path;
    capture.active = true;
    auto ok = vm.call_on_stack(base, 0);
    capture.active = false;
    impl_->session->ctx.current_path.clear();
    (void)vm.set_call_instructions(previous);
    if (!ok) return fail(ok.error());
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
