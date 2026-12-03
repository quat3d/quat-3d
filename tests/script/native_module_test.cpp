// Native Lua modules of game modules (ROADMAP G17.1): require("<name>")
// returns the module's functions; arguments and results cross as JSON, and
// a failure is a Lua error with the message. A function runs with the
// game's SystemContext (the calling script's scene), built by the
// runtime's module_call.

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "engine/game/module.hpp"
#include "engine/scene/components.hpp"
#include "script_fixture.hpp"

namespace {

using quat::test::ScriptTest;
using nlohmann::json;

class NativeModule : public ScriptTest {
protected:
    engine::script::ScriptRuntime& start_with_module(bool with_call = true) {
        engine::script::ScriptRuntime::Options options{engine::core::ConfinedRoot{dir.path(), {}}, {}, false};
        options.modules.push_back(
            {.name = "town",
             .functions = {{.name = "sum",
                            .fn = [](engine::game::SystemContext&, const json& args)
                                -> std::expected<json, engine::core::Error> {
                                double total = 0.0;
                                for (const json& a : args) {
                                    if (!a.is_number()) return std::unexpected(engine::core::Error{"numbers only"});
                                    total += a.get<double>();
                                }
                                return json{{"total", total}, {"count", args.size()}};
                            }},
                           // Reads the world: how many entities of the scene are named.
                           {.name = "names",
                            .fn = [](engine::game::SystemContext& context, const json&)
                                -> std::expected<json, engine::core::Error> {
                                return json{{"count", context.registry().view<engine::scene::Name>().size()}};
                            }}}});
        if (with_call) {
            options.module_call = [this](engine::scene::Scene& s, std::uint64_t frame,
                                         const engine::script::LuaFunction& fn, const json& args) {
                engine::game::SystemContext context(s, services, frame);
                return fn(context, args);
            };
        }
        runtime.emplace(std::move(options));
        EXPECT_OK(runtime->start(scene));
        return *runtime;
    }

    engine::game::Services services;
};

TEST_F(NativeModule, RequireReturnsTheModule) {
    write("m.lua", R"(
local town = require("town")
local M = {}
function M:on_start()
    local r = town.sum(1, 2, 3.5)
    print("total=" .. r.total .. " count=" .. r.count)
    local ok, err = pcall(town.sum, "x")
    print("failed=" .. tostring(not ok) .. " " .. tostring(err))
end
return M
)");
    start_with_module();
    scripted("E", "m.lua");
    frames(1);
    const auto lines = script_log();
    EXPECT_TRUE(has_line(lines, "total=6.5 count=3")) << (lines.empty() ? "" : lines.back());
    EXPECT_TRUE(has_line(lines, "failed=true")) << (lines.empty() ? "" : lines.back());
    EXPECT_TRUE(has_line(lines, "town.sum: numbers only")) << (lines.empty() ? "" : lines.back());
}

TEST_F(NativeModule, FunctionReachesTheScene) {
    write("m.lua", R"(
local town = require("town")
local M = {}
function M:on_start()
    print("entities=" .. town.names().count)
end
return M
)");
    start_with_module();
    scene.create_entity("Lamp");
    scene.create_entity("Well");
    scripted("E", "m.lua");
    frames(1);
    const auto lines = script_log();
    EXPECT_TRUE(has_line(lines, "entities=3")) << (lines.empty() ? "" : lines.back());
}

TEST_F(NativeModule, WithoutAModuleCallAFunctionFails) {
    write("m.lua", R"(
local town = require("town")
local M = {}
function M:on_start()
    local ok, err = pcall(town.sum, 1)
    print("failed=" .. tostring(not ok) .. " " .. tostring(err))
end
return M
)");
    start_with_module(false);
    scripted("E", "m.lua");
    frames(1);
    const auto lines = script_log();
    EXPECT_TRUE(has_line(lines, "town.sum: no game module runtime to call it with"))
        << (lines.empty() ? "" : lines.back());
}

} // namespace
