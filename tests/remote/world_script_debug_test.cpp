// script.inspect / script.call / script.eval (issue #327) through
// RpcServer::call on a real ScriptRuntime: the reply shapes, the parameter
// checks, and the errors outside play mode. The sandbox and the limits are
// covered by tests/script/debug_api_test.cpp.

#include <filesystem>
#include <fstream>
#include <optional>
#include <string>

#include <gtest/gtest.h>

#include "engine/script/script_runtime.hpp"
#include "engine/script/script_source.hpp"
#include "remote/world_fixture.hpp"
#include "support/temp_dir.hpp"

namespace {

namespace fs = std::filesystem;
using quat::test::Json;
namespace code = engine::remote::rpc_code;

class WorldScriptDebug : public quat::test::WorldCommands {
protected:
    quat::test::TempDir root{"script-debug"};
    std::optional<engine::script::ScriptRuntime> runtime;
    entt::entity guard = entt::null;

    void SetUp() override {
        fs::create_directories(root.path() / "assets" / "scripts");
        std::ofstream(root.path() / "assets" / "scripts" / "guard.lua")
            << "local M = {}\n"
               "function M.on_start(self) self.hp = 10 self.target = { x = 1 } end\n"
               "function M.hurt(self, n) self.hp = self.hp - n return self.hp end\n"
               "return M\n";
        runtime.emplace(engine::script::ScriptRuntime::Options{
            .scripts = engine::script::project_scripts(root.path())});
        services.scripts = [this] { return &*runtime; };
        register_commands();
        guard = scene.create_entity("guard");
        ok("scene.update", {{"entity", static_cast<std::uint32_t>(guard)},
                            {"components", {{"script", {{"path", "guard.lua"}}}}}});
    }

    void play() {
        ASSERT_TRUE(runtime->start(scene).has_value());
        runtime->update(1.0F / 60.0F);
    }
};

bool has(const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; }

TEST_F(WorldScriptDebug, NeedPlayMode) {
    EXPECT_TRUE(has(err("script.eval", {{"code", "return 1"}}, code::failed), "sim.play"));
    EXPECT_TRUE(has(err("script.inspect", {{"entity", "guard"}}, code::failed), "sim.play"));
}

TEST_F(WorldScriptDebug, InspectCallAndEval) {
    play();
    Json r = ok("script.inspect", {{"entity", "guard"}});
    EXPECT_EQ(r["script"], "guard.lua");
    EXPECT_EQ(r["value"]["hp"], 10);
    r = ok("script.inspect", {{"entity", "guard"}, {"path", "target.x"}});
    EXPECT_EQ(r["value"], 1);
    r = ok("script.call", {{"entity", "guard"}, {"fn", "hurt"}, {"args", {3}}});
    EXPECT_EQ(r["results"], (Json::array({7})));
    r = ok("script.eval", {{"code", "print(self.hp) return self.hp * 2"}, {"entity", "guard"}});
    EXPECT_EQ(r["values"], (Json::array({14})));
    EXPECT_EQ(r["output"], (Json::array({"7"})));
    EXPECT_EQ(r["truncated"], false);
}

TEST_F(WorldScriptDebug, PreciseErrors) {
    play();
    EXPECT_TRUE(has(err("script.call", {{"entity", "guard"}, {"fn", "string.rep"}}, code::failed),
                    "identifier"));
    EXPECT_TRUE(has(err("script.call", {{"entity", "guard"}}, code::invalid_params), "fn"));
    EXPECT_TRUE(has(err("script.eval", {{"code", "while true do end"}, {"instructions", 10000}},
                        code::failed),
                    "instruction limit"));
    EXPECT_TRUE(has(err("script.eval", Json::object(), code::invalid_params), "code"));
    EXPECT_TRUE(has(err("script.eval", {{"code", std::string(20000, ' ')}}, code::invalid_params),
                    "code"));
    EXPECT_TRUE(has(err("script.inspect", {{"entity", "guard"}, {"depth", 9}}, code::invalid_params),
                    "depth"));
    EXPECT_TRUE(has(err("script.inspect", {{"entity", "guard"}, {"path", "a..b"}}, code::invalid_params),
                    "empty key"));
    const entt::entity plain = scene.create_entity("rock");
    (void)plain;
    EXPECT_TRUE(has(err("script.inspect", {{"entity", "rock"}}, code::invalid_params), "no running script"));
}

} // namespace
