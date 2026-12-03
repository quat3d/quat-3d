#pragma once

// Snapshot — Lua values as JSON for the debugging entry points (script.inspect,
// script.call / eval results, breakpoint stacks and locals; #327, #331).
// Private to engine_script.
//
// Raw reads only (lua_next, lua_rawget, lua_tolstring on strings), so no
// metamethod and no script code runs and the Lua side allocates nothing
// (beyond lua_checkstack): it is safe inside a debug hook. Bounded in depth,
// entries and bytes; cycles and non-data values become descriptive strings.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_set>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <nlohmann/json.hpp>

#include "script_api.hpp"

namespace engine::script::detail {

inline constexpr std::size_t k_max_string = 1024;
// What one inspect / call / eval may hand back: top-level results, and the
// bytes of every string and key in them (with the entry budget, this caps
// the JSON the main thread builds, whatever the Lua side returned).
inline constexpr std::size_t k_max_results = 64;
inline constexpr std::size_t k_max_snapshot_bytes = std::size_t{1} << 20;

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
    [[nodiscard]] nlohmann::json results(int first, int last) {
        nlohmann::json out = nlohmann::json::array();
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

    [[nodiscard]] nlohmann::json value(int index, std::size_t level) {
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

    [[nodiscard]] nlohmann::json userdata(int index) {
        if (sol::stack::check<detail::ScriptEntity>(L_, index, sol::no_panic)) {
            const auto e = sol::stack::get<detail::ScriptEntity>(L_, index);
            return nlohmann::json{{"entity", e.id == entt::null ? nlohmann::json(nullptr) : nlohmann::json(entt::to_integral(e.id))}};
        }
        if (sol::stack::check<glm::vec3>(L_, index, sol::no_panic)) {
            const glm::vec3 v = sol::stack::get<glm::vec3>(L_, index);
            return nlohmann::json::array({v.x, v.y, v.z});
        }
        if (sol::stack::check<glm::quat>(L_, index, sol::no_panic)) {
            const glm::quat q = sol::stack::get<glm::quat>(L_, index);
            return nlohmann::json{{"quat", nlohmann::json::array({q.x, q.y, q.z, q.w})}};
        }
        return "<userdata>";
    }

    [[nodiscard]] nlohmann::json table(int index, std::size_t level) {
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
        nlohmann::json out = array ? nlohmann::json::array() : nlohmann::json::object();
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

} // namespace engine::script::detail
