// script.inspect / script.call / script.eval (issue #327) through
// RpcServer::call on a real ScriptRuntime: the reply shapes, the parameter
// checks, and the errors outside play mode. The sandbox and the limits are
// covered by tests/script/debug_api_test.cpp.

#include <filesystem>
#include <fstream>
#include <optional>
#include <string>

#include <gtest/gtest.h>

#include "engine/core/sim_clock.hpp"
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
    engine::core::SimClock clock;
    entt::entity guard = entt::null;

    void SetUp() override {
        fs::create_directories(root.path() / "assets" / "scripts");
        std::ofstream(root.path() / "assets" / "scripts" / "guard.lua")
            << "local M = {}\n"
               "function M.on_start(self)\n"
               "    self.hp = 10 self.target = { x = 1 }\n"
               "end\n"
               "function M.hurt(self, n) self.hp = self.hp - n return self.hp end\n"
               "return M\n";
        runtime.emplace(engine::script::ScriptRuntime::Options{
            .scripts = engine::script::project_scripts(root.path())});
        engine::script::ScriptServices script_services;
        script_services.sim_clock = &clock;
        runtime->set_services(script_services);
        services.scripts = [this] { return &*runtime; };
        services.sim_clock = &clock;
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
    EXPECT_TRUE(has(err("script.call", {{"entity", "guard"}, {"fn", "string.rep"}}, code::invalid_params),
                    "identifier"));
    EXPECT_TRUE(has(err("script.call", {{"entity", "guard"}, {"fn", "hurt"}, {"args", 3}},
                        code::invalid_params),
                    "args"));
    EXPECT_TRUE(has(err("script.call", {{"entity", "guard"}, {"fn", "hurt"}, {"args", Json(std::vector<int>(17, 1))}},
                        code::invalid_params),
                    "at most 16"));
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

// script.break / script.watch / script.debug (#331).
TEST_F(WorldScriptDebug, BreakpointsStopTheGameAndReportWhere) {
    // Breakpoints can be set before play: they name files, not entities.
    Json r = ok("script.break", {{"file", "guard.lua"}, {"line", 3}});
    EXPECT_EQ(r["breakpoint"]["file"], "guard.lua");
    const int id = r["breakpoint"]["id"];
    play(); // on_start runs line 3
    r = ok("script.debug", Json::object());
    EXPECT_EQ(r["running"], true);
    EXPECT_EQ(r["paused"], true);
    ASSERT_TRUE(r["stopped"].is_object()) << r.dump();
    EXPECT_EQ(r["stopped"]["reason"], "breakpoint");
    EXPECT_EQ(r["stopped"]["breakpoint"], id);
    EXPECT_EQ(r["stopped"]["file"], "guard.lua");
    EXPECT_EQ(r["stopped"]["line"], 3);
    EXPECT_EQ(r["stopped"]["entity"], static_cast<std::uint32_t>(guard));
    EXPECT_EQ(r["stopped"]["stack"][0]["function"], "<guard.lua:2>"); // called by the engine
    EXPECT_EQ(r["breakpoints"][0]["hits"], 1);
    r = ok("script.break", {{"remove", "all"}});
    EXPECT_EQ(r["removed"], 1);
    EXPECT_TRUE(r["breakpoints"].empty());
}

TEST_F(WorldScriptDebug, WatchesReportEachFrame) {
    EXPECT_TRUE(has(err("script.watch", {{"expr", "self.hp"}, {"entity", "guard"}}, code::failed), "sim.play"));
    play();
    Json r = ok("script.watch", {{"expr", "self.hp * 2"}, {"entity", "guard"}, {"break", "never"}});
    EXPECT_EQ(r["watch"]["break"], "never");
    const int id = r["watch"]["id"];
    runtime->update(1.0F / 60.0F);
    r = ok("script.debug", Json::object());
    EXPECT_EQ(r["watches"][0]["value"], 20);
    EXPECT_TRUE(r["stopped"].is_null());
    r = ok("script.watch", {{"remove", id}});
    EXPECT_EQ(r["removed"], 1);
}

TEST_F(WorldScriptDebug, BreakAndWatchCheckTheirParameters) {
    EXPECT_TRUE(has(err("script.break", {{"line", 2}}, code::invalid_params), "file"));
    EXPECT_TRUE(has(err("script.break", {{"file", "guard.lua"}}, code::invalid_params), "line"));
    EXPECT_TRUE(has(err("script.break", {{"file", "../guard.lua"}, {"line", 2}}, code::invalid_params),
                    "relative"));
    EXPECT_TRUE(has(err("script.break", {{"file", "nope.lua"}, {"line", 2}}, code::invalid_params),
                    "cannot read nope.lua"));
    EXPECT_TRUE(has(err("script.break", {{"file", "guard.lua"}, {"line", 99}}, code::invalid_params),
                    "6 lines"));
    EXPECT_TRUE(has(err("script.break", {{"file", "guard.lua"}, {"line", 2}, {"condition", "self.hp >"}},
                        code::invalid_params),
                    "not a Lua expression"));
    EXPECT_TRUE(has(err("script.break", {{"remove", 42}}, code::invalid_params), "no id 42"));
    EXPECT_TRUE(has(err("script.break", {{"remove", "some"}}, code::invalid_params), "\"all\""));
    play();
    EXPECT_TRUE(has(err("script.watch", {{"entity", "guard"}}, code::invalid_params), "expr"));
    EXPECT_TRUE(has(err("script.watch", {{"expr", "self.hp"}, {"entity", "guard"}, {"break", "sometimes"}},
                        code::invalid_params),
                    "break"));
    EXPECT_TRUE(has(err("script.watch", {{"expr", "self.hp ="}, {"entity", "guard"}}, code::invalid_params),
                    "not a Lua expression"));
    EXPECT_TRUE(has(err("script.debug", {{"extra", 1}}, code::invalid_params), "extra"));
}

} // namespace
