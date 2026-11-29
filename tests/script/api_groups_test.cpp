// The Lua API groups (ROADMAP S9.7): the group table is generated from
// src/script/api/, one file per group; groups are independent of each other
// and expose distinct globals, so the generated (alphabetical) order is safe
// and a new group never edits a shared list.

#include <algorithm>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <string_view>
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

// The globals one group exposes when it registers into a fresh state alone.
std::vector<std::string> exposed_by(const detail::ApiGroup& group, const std::filesystem::path& root) {
    engine::scene::Scene scene;
    detail::ApiContext ctx;
    ctx.scene = &scene;
    auto vm = detail::LuaVm::create(root, {});
    EXPECT_OK(vm);
    if (!vm) return {};
    group.register_fn(**vm, ctx);
    return {(*vm)->exposed().begin(), (*vm)->exposed().end()};
}

// Each group registers on its own and exposes names no other group exposes
// (globals through vm.expose; a group may also bind only usertypes):
// the order the generated table runs them in cannot change what scripts see.
TEST(ScriptApiGroups, GroupsAreIndependentAndExposeDistinctNames) {
    TempDir dir("script-api-groups");
    std::map<std::string, std::string> owner; // exposed name -> group
    for (const detail::ApiGroup& group : detail::api_groups()) {
        const std::vector<std::string> names = exposed_by(group, dir.path());
        for (const std::string& name : names) {
            const auto [it, fresh] = owner.emplace(name, std::string(group.name));
            EXPECT_TRUE(fresh) << "'" << name << "' is exposed by both " << it->second << " and " << group.name;
        }
    }
    // A group may expose no global (entity only binds the Entity usertype that
    // scene.spawn / scene.find return). Spot checks that the split kept each
    // table with its group:
    EXPECT_EQ(owner["vec3"], "math");
    EXPECT_EQ(owner["scene"], "scene");
    EXPECT_EQ(owner["season"], "season");
    EXPECT_EQ(owner["print"], "services");
    EXPECT_EQ(owner["terrain"], "terrain");
}

// register_api runs every group: the full state exposes the union.
TEST(ScriptApiGroups, RegisterApiExposesEveryGroup) {
    TempDir dir("script-api-all");
    std::set<std::string> expected;
    for (const detail::ApiGroup& group : detail::api_groups()) {
        for (std::string& name : exposed_by(group, dir.path())) expected.insert(std::move(name));
    }
    engine::scene::Scene scene;
    detail::ApiContext ctx;
    ctx.scene = &scene;
    auto vm = detail::LuaVm::create(dir.path(), {});
    ASSERT_OK(vm);
    detail::register_api(**vm, ctx);
    const std::set<std::string> all((*vm)->exposed().begin(), (*vm)->exposed().end());
    EXPECT_EQ(all, expected);
    EXPECT_EQ(all.size(), (*vm)->exposed().size()) << "a name was exposed twice";
}

} // namespace
} // namespace quat::test
