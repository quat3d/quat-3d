// The Lua API groups (ROADMAP S9.7): the group table is generated from
// src/script/api/, one file per group; groups are independent of each other
// and add distinct names (scripts' globals and usertypes) without reading each
// other's, so the generated (alphabetical) order is safe and a new group
// never edits a shared list.

#include <algorithm>
#include <filesystem>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "engine/scene/scene.hpp"
#include "script/runtime_impl.hpp"
#include "support/expect_ok.hpp"
#include "support/temp_dir.hpp"

namespace quat::test {
namespace {

namespace detail = engine::script::detail;

// Every src/script/api/<group>.cpp is a registered group, and nothing else is.
TEST(ScriptApiGroups, GeneratedFromTheApiDirectory) {
    std::vector<std::string> files;
    for (const auto& entry :
         std::filesystem::directory_iterator(std::filesystem::path(QUAT_PROJECT_ROOT) / "src" / "script" / "api")) {
        if (entry.path().extension() == ".cpp") files.push_back(entry.path().stem().string());
    }
    std::ranges::sort(files);
    std::vector<std::string> groups;
    for (const detail::ApiGroup& g : detail::api_groups()) {
        groups.emplace_back(g.name);
        EXPECT_NE(g.register_fn, nullptr) << g.name;
    }
    EXPECT_EQ(groups, files) << "each src/script/api/<group>.cpp registers group <group>";
    EXPECT_TRUE(std::ranges::is_sorted(groups));
}

// What one group adds when it registers into a fresh state alone: the keys
// it puts in the scripts' globals (the sandbox, through vm.expose) and in the
// state's own globals (sol2 usertypes: vec3, quat, Entity), and the globals
// it read that were not defined (other groups' names) while registering.
struct Registered {
    std::set<std::string> sandbox;   // scripts' globals
    std::set<std::string> globals;   // the state's _G (usertype tables)
    std::set<std::string> undefined; // reads of undefined globals
};

std::set<std::string> string_keys(lua_State* L, int table) {
    std::set<std::string> keys;
    lua_pushnil(L);
    while (lua_next(L, table) != 0) {
        lua_pop(L, 1);
        if (lua_type(L, -1) == LUA_TSTRING) keys.emplace(lua_tostring(L, -1));
    }
    return keys;
}

std::set<std::string> added(const std::set<std::string>& before,
                            const std::set<std::string>& after) {
    std::set<std::string> out;
    std::ranges::set_difference(after, before, std::inserter(out, out.end()));
    return out;
}

// A strict __index on `table` that records each undefined key read into the
// `log` table at `log_index` (rather than raising, which registration code
// running outside a protected call could not survive).
//
// Limits of the probe: a read with rawget (lua_rawget / sol's raw_get)
// bypasses __index, and a read deferred to call time (a binding that looks
// up another group's global when a script calls it) happens after
// registration; neither is caught here.
void make_strict(lua_State* L, int table, int log_index) {
    lua_newtable(L);
    lua_pushvalue(L, log_index);
    lua_pushcclosure(
        L,
        [](lua_State* S) -> int {
            // sol2 probes the globals for its own "sol."-prefixed
            // bookkeeping names while binding a usertype: not API globals.
            if (lua_type(S, 2) == LUA_TSTRING &&
                std::string_view(lua_tostring(S, 2)).rfind("sol.", 0) != 0) {
                lua_pushvalue(S, lua_upvalueindex(1));
                lua_pushvalue(S, 2);
                lua_pushboolean(S, 1);
                lua_rawset(S, -3);
                lua_pop(S, 1);
            }
            lua_pushnil(S);
            return 1;
        },
        1);
    lua_setfield(L, -2, "__index");
    lua_setmetatable(L, table);
}

Registered register_alone(const detail::ApiGroup& group, const std::filesystem::path& root) {
    engine::scene::Scene scene;
    detail::ApiContext ctx;
    ctx.scene = &scene;
    auto vm = detail::LuaVm::create(engine::core::ConfinedRoot{root, {}}, {});
    EXPECT_OK(vm);
    if (!vm) return {};
    lua_State* L = (*vm)->state();
    const int base = lua_gettop(L);
    lua_getfield(L, LUA_REGISTRYINDEX, "quat.sandbox");
    const int sandbox = lua_gettop(L);
    lua_pushglobaltable(L);
    const int globals = lua_gettop(L);
    lua_newtable(L);
    const int log = lua_gettop(L);
    const std::set<std::string> sandbox_before = string_keys(L, sandbox);
    const std::set<std::string> globals_before = string_keys(L, globals);
    EXPECT_FALSE(lua_getmetatable(L, sandbox)) << "the sandbox has no metatable to replace";
    EXPECT_FALSE(lua_getmetatable(L, globals)) << "_G has no metatable to replace";
    make_strict(L, sandbox, log);
    make_strict(L, globals, log);

    group.register_fn(**vm, ctx);

    lua_pushnil(L);
    lua_setmetatable(L, sandbox);
    lua_pushnil(L);
    lua_setmetatable(L, globals);
    Registered out;
    out.sandbox = added(sandbox_before, string_keys(L, sandbox));
    out.globals = added(globals_before, string_keys(L, globals));
    out.undefined = string_keys(L, log);
    lua_settop(L, base);
    return out;
}

// Each group registers on its own: it never reads a global it did not define
// (another group's name, which would make the generated order matter) ...
TEST(ScriptApiGroups, GroupsRegisterWithoutReadingOtherGroupsGlobals) {
    TempDir dir("script-api-strict");
    for (const detail::ApiGroup& group : detail::api_groups()) {
        const Registered r = register_alone(group, dir.path());
        EXPECT_TRUE(r.undefined.empty())
            << group.name << " read undefined globals while registering: "
            << ::testing::PrintToString(r.undefined);
    }
}

// ... and adds names no other group adds, scripts' globals and usertypes
// alike: the order the generated table runs them in cannot change what
// scripts see.
TEST(ScriptApiGroups, GroupsAddDistinctNames) {
    TempDir dir("script-api-groups");
    std::map<std::string, std::string> sandbox_owner; // name -> group
    std::map<std::string, std::string> globals_owner;
    for (const detail::ApiGroup& group : detail::api_groups()) {
        const Registered r = register_alone(group, dir.path());
        for (const auto& [names, owner] :
             {std::pair{&r.sandbox, &sandbox_owner}, std::pair{&r.globals, &globals_owner}}) {
            for (const std::string& name : *names) {
                const auto [it, fresh] = owner->emplace(name, std::string(group.name));
                EXPECT_TRUE(fresh) << "'" << name << "' is added by both " << it->second
                                   << " and " << group.name;
            }
        }
    }
    // Spot checks that the split kept each name with its group:
    EXPECT_EQ(sandbox_owner["vec3"], "math");
    EXPECT_EQ(globals_owner["vec3"], "math");
    EXPECT_EQ(globals_owner["quat"], "math");
    EXPECT_EQ(globals_owner["Entity"], "entity");
    EXPECT_EQ(sandbox_owner["scene"], "scene");
    EXPECT_EQ(sandbox_owner["season"], "season");
    EXPECT_EQ(sandbox_owner["print"], "services");
    EXPECT_EQ(sandbox_owner["terrain"], "terrain");
}

// register_api runs every group: the full state has the union.
TEST(ScriptApiGroups, RegisterApiAddsEveryGroup) {
    TempDir dir("script-api-all");
    std::set<std::string> expected;
    for (const detail::ApiGroup& group : detail::api_groups()) {
        const Registered r = register_alone(group, dir.path());
        expected.insert(r.sandbox.begin(), r.sandbox.end());
    }
    engine::scene::Scene scene;
    detail::ApiContext ctx;
    ctx.scene = &scene;
    auto vm = detail::LuaVm::create(engine::core::ConfinedRoot{dir.path(), {}}, {});
    ASSERT_OK(vm);
    lua_State* L = (*vm)->state();
    lua_getfield(L, LUA_REGISTRYINDEX, "quat.sandbox");
    const std::set<std::string> before = string_keys(L, lua_gettop(L));
    detail::register_api(**vm, ctx);
    EXPECT_EQ(added(before, string_keys(L, lua_gettop(L))), expected);
    lua_pop(L, 1);
}

} // namespace
} // namespace quat::test
