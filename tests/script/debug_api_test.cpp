// Script debugging (ROADMAP A10.3 / A14.2, #327): ScriptRuntime::inspect,
// call and eval, and the sandbox they keep: eval sees exactly what scripts
// see, cannot change what they see, and cannot catch its way past the
// instruction or memory budget.

#include <string>

#include <nlohmann/json.hpp>

#include "script/script_fixture.hpp"

namespace quat::test {
namespace {

using Json = nlohmann::json;
using engine::script::ScriptRuntime;

constexpr const char* k_probe = R"(
    local M = {}
    function M.on_start(self)
        self.hp = 7
        self.label = "guard"
        self.pos = vec3(1, 2, 3)
        self.path = { vec3(0, 0, 0), vec3(4, 0, 0) }
        self.deep = { a = { b = { c = { d = 1 } } } }
        self.me = self
        self.f = function() end
        self.calls = 0
    end
    function M.add(self, a, b)
        self.calls = self.calls + 1
        return a + b, self.calls
    end
    function M.explode(self) error("boom") end
    M.print_alias = print
    function M.uses_string(self) return string.rep("ab", 2) end
    function M.many(self, n)
        local t = {}
        for i = 1, n do t[i] = i end
        return table.unpack(t, 1, n)
    end
    return M
)";

class ScriptDebug : public ScriptTest {
protected:
    entt::entity guard = entt::null;

    ScriptRuntime& boot(engine::script::ScriptLimits limits = {}) {
        write("probe.lua", k_probe);
        guard = scripted("guard", "probe.lua");
        ScriptRuntime& r = start(limits);
        frames();
        return r;
    }

    Json eval_ok(const std::string& code, std::optional<entt::entity> e = std::nullopt) {
        auto r = runtime->eval(code, e, 1'000'000);
        EXPECT_TRUE(r.has_value()) << code << ": " << (r ? "" : r.error().message);
        return r ? r->values : Json();
    }
    std::string eval_error(const std::string& code, std::uint64_t instructions = 1'000'000) {
        auto r = runtime->eval(code, std::nullopt, instructions);
        EXPECT_FALSE(r.has_value()) << code << " succeeded";
        return r ? std::string() : r.error().message;
    }
};

bool has(const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; }

TEST_F(ScriptDebug, InspectReadsSelfRawAndBounded) {
    ScriptRuntime& r = boot();
    auto all = r.inspect(guard, {});
    ASSERT_TRUE(all.has_value()) << all.error().message;
    const Json& v = (*all)["value"];
    EXPECT_EQ((*all)["script"], "probe.lua");
    EXPECT_EQ(v["hp"], 7);
    EXPECT_EQ(v["label"], "guard");
    EXPECT_EQ(v["pos"], (Json::array({1.0, 2.0, 3.0})));
    EXPECT_EQ(v["path"][1], (Json::array({4.0, 0.0, 0.0})));
    EXPECT_EQ(v["me"], "<cycle>");
    EXPECT_EQ(v["f"], "<function>");
    EXPECT_EQ(v["deep"]["a"]["b"], "<table>"); // depth 3
    EXPECT_TRUE((*all)["truncated"].get<bool>());

    auto sub = r.inspect(guard, {.path = {"deep", "a"}, .depth = 8, .max_entries = 200});
    ASSERT_TRUE(sub.has_value());
    EXPECT_EQ((*sub)["value"]["b"]["c"]["d"], 1);
    auto small = r.inspect(guard, {.path = {}, .depth = 3, .max_entries = 2});
    ASSERT_TRUE(small.has_value());
    EXPECT_TRUE((*small)["truncated"].get<bool>());

    EXPECT_FALSE(r.inspect(guard, {.path = {"hp", "x"}, .depth = 3, .max_entries = 200}).has_value());
    EXPECT_FALSE(r.inspect(scene.create_entity("plain"), {}).has_value());
}

TEST_F(ScriptDebug, CallReachesOnlyTheScriptsOwnLuaFunctions) {
    ScriptRuntime& r = boot();
    auto sum = r.call(guard, "add", Json::array({2, 3}));
    ASSERT_TRUE(sum.has_value()) << sum.error().message;
    EXPECT_EQ((*sum)["results"], (Json::array({5, 1})));
    EXPECT_EQ((*r.inspect(guard, {.path = {"calls"}, .depth = 3, .max_entries = 200}))["value"], 1);

    // Dotted paths, globals, libraries and C functions are refused.
    for (const char* bad : {"string.rep", "print", "math", "M.add", "add()", "", "on_start; os"}) {
        auto refused = r.call(guard, bad, Json::array());
        EXPECT_FALSE(refused.has_value()) << bad;
    }
    auto alias = r.call(guard, "print_alias", Json::array());
    ASSERT_FALSE(alias.has_value());
    EXPECT_TRUE(has(alias.error().message, "not a Lua function")) << alias.error().message;
    EXPECT_FALSE(r.call(guard, "add", Json::object()).has_value()) << "args must be an array";

    // A Lua error disables the instance, as for a callback.
    auto boom = r.call(guard, "explode", Json::array());
    ASSERT_FALSE(boom.has_value());
    EXPECT_TRUE(has(boom.error().message, "boom"));
    EXPECT_TRUE((*r.inspect(guard, {}))["failed"].get<bool>());
    EXPECT_FALSE(r.call(guard, "add", Json::array({1, 1})).has_value());
}

TEST_F(ScriptDebug, EvalReturnsValuesCapturesPrintAndBindsSelf) {
    ScriptRuntime& r = boot();
    auto out = r.eval("print('hello', 42, nil, true) return 1 + 1, 'two', vec3(1, 0, 0)", std::nullopt,
                      100'000);
    ASSERT_TRUE(out.has_value()) << out.error().message;
    EXPECT_EQ(out->values, (Json::array({2, "two", Json::array({1.0, 0.0, 0.0})})));
    ASSERT_EQ(out->output.size(), 1U);
    EXPECT_EQ(out->output[0], "hello\t42\tnil\ttrue");
    EXPECT_EQ(eval_ok("self.hp = self.hp * 2 return self.hp", guard), (Json::array({14})));
    EXPECT_EQ(eval_ok("return self"), (Json::array({nullptr}))) << "no self without an entity";
    // New globals stay in the eval's own environment.
    eval_ok("leaked = 1");
    EXPECT_EQ(eval_ok("return leaked"), (Json::array({nullptr})));
    EXPECT_TRUE(has(eval_error("return +"), "compile error"));
}

// Condition 2: eval cannot change what game scripts see.
TEST_F(ScriptDebug, EvalSeesTheSandboxAndCannotChangeIt) {
    ScriptRuntime& r = boot();
    EXPECT_EQ(eval_ok("return io, os, debug, package, load, loadfile, dofile, collectgarbage"),
              Json::array({nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr}));
    EXPECT_TRUE(has(eval_error("string.rep = nil"), "read-only"));
    EXPECT_TRUE(has(eval_error("math.random = function() return 4 end"), "read-only"));
    EXPECT_TRUE(has(eval_error("rawset(string, 'rep', nil)"), "read-only"));
    EXPECT_TRUE(has(eval_error("scene.find = nil"), "read-only"));
    EXPECT_EQ(eval_ok("return getmetatable(vec3(1, 2, 3)), getmetatable('x'), getmetatable(_ENV)"),
              (Json::array({nullptr, nullptr, false})));
    EXPECT_FALSE(r.eval("setmetatable(_ENV, nil)", std::nullopt, 100'000).has_value());
    EXPECT_FALSE(r.eval("getmetatable(string).__index = {}", std::nullopt, 100'000).has_value());
    // Bytecode never loads: the chunk is text only.
    EXPECT_FALSE(r.eval(std::string("\x1bLua\x54\x00", 6), std::nullopt, 100'000).has_value());
    // The game script still sees the real library.
    auto still = r.call(guard, "uses_string", Json::array());
    ASSERT_TRUE(still.has_value()) << still.error().message;
    EXPECT_EQ((*still)["results"], (Json::array({"abab"})));
}

// Condition 1: pcall, xpcall and coroutines cannot swallow the budget.
TEST_F(ScriptDebug, EvalCannotCatchItsWayPastTheLimits) {
    engine::script::ScriptLimits limits;
    limits.call_instructions = 200'000;
    limits.call_memory_bytes = 8U << 20;
    ScriptRuntime& r = boot(limits);
    EXPECT_TRUE(has(eval_error("while true do end"), "instruction limit"));
    EXPECT_TRUE(has(eval_error("while true do pcall(function() while true do end end) end"),
                    "instruction limit"));
    EXPECT_TRUE(has(eval_error("while true do xpcall(function() while true do end end, function() end) end"),
                    "instruction limit"));
    EXPECT_TRUE(has(eval_error("while true do coroutine.resume(coroutine.create(function() "
                               "while true do end end)) end"),
                    "limit"));
    const std::string memory = eval_error(
        "local t = {} while true do pcall(function() t[#t + 1] = string.rep('x', 1 << 20) end) end");
    EXPECT_TRUE(has(memory, "limit")) << memory;
    // The requested budget applies when below the callback's.
    EXPECT_TRUE(has(eval_error("for i = 1, 100000 do end", 5'000), "instruction limit"));
    // The session survives: evals and the game's callbacks run on.
    EXPECT_EQ(eval_ok("return 3"), (Json::array({3})));
    frames();
    auto sum = r.call(guard, "add", Json::array({1, 2}));
    ASSERT_TRUE(sum.has_value()) << sum.error().message;
}

// A print kept past its eval writes nowhere (it captured into a stack object
// before; now into the session's capture, inactive outside an eval).
TEST_F(ScriptDebug, AKeptPrintIsHarmlessAfterTheEval) {
    ScriptRuntime& r = boot();
    eval_ok("self.say = print", guard);
    auto kept = r.call(guard, "add", Json::array({0, 0})); // any call; then use the kept print
    ASSERT_TRUE(kept.has_value());
    auto out = r.eval("self.say('later') return 1", guard, 100'000);
    ASSERT_TRUE(out.has_value()) << out.error().message;
    EXPECT_EQ(out->values, (Json::array({1})));
    EXPECT_TRUE(r.eval("return 1", std::nullopt, 100'000).has_value());
}

// Results are bounded on the C++ side too: a snippet can return a huge
// number of values for almost no instructions (table.move and table.unpack
// are C), and the main thread must not turn them all into JSON (#379
// review).
TEST_F(ScriptDebug, ResultsAreBoundedInCountAndBytes) {
    ScriptRuntime& r = boot();
    auto out = r.eval(R"(
        local s = ('x'):rep(1000)
        local t = { s }
        for _ = 1, 19 do table.move(t, 1, #t, #t + 1) end
        return table.unpack(t, 1, 500000)
    )",
                      std::nullopt, 1'000'000);
    ASSERT_TRUE(out.has_value()) << out.error().message;
    EXPECT_EQ(out->values.size(), 64U);
    EXPECT_EQ(out->values[0].get<std::string>().size(), 1000U);
    EXPECT_TRUE(out->output_truncated);
    EXPECT_LT(out->values.dump().size(), std::size_t{1} << 20);

    auto many = r.call(guard, "many", Json::array({5000}));
    ASSERT_TRUE(many.has_value()) << many.error().message;
    EXPECT_EQ((*many)["results"].size(), 64U);
    EXPECT_EQ((*many)["results"][63], 64);
    EXPECT_TRUE((*many)["truncated"].get<bool>());

    // Inside tables the entry budget still applies, and short results are
    // complete.
    EXPECT_EQ(eval_ok("return 1, 2, 3"), (Json::array({1, 2, 3})));
}

// print() makes no Lua allocation (numbers are formatted in C++), so it can
// never raise a memory error with a C++ string alive (lua_vm.cpp's rule for
// C callbacks); its output matches Lua's tostring (#379 review).
TEST_F(ScriptDebug, PrintMakesNoLuaAllocations) {
    engine::script::ScriptLimits limits;
    limits.call_memory_bytes = 32U << 10;
    ScriptRuntime& r = boot(limits);
    auto out = r.eval("for i = 1, 20000 do print(i + 0.5, i, 'x', 2^63, 1e100, -1/0) end return 1",
                      std::nullopt, 5'000'000);
    ASSERT_TRUE(out.has_value()) << out.error().message;
    EXPECT_EQ(out->values, (Json::array({1})));
    ASSERT_FALSE(out->output.empty());
    EXPECT_EQ(out->output[0], "1.5\t1\tx\t9.2233720368548e+18\t1e+100\t-inf");
    EXPECT_TRUE(out->output_truncated) << "20000 lines are capped";

    // One huge string is refused whole, not copied first.
    auto big = r.eval("local s = string.rep('y', 4000) for _ = 1, 5 do print(s) end", std::nullopt, 1'000'000);
    ASSERT_TRUE(big.has_value()) << big.error().message;
    EXPECT_EQ(big->output.size(), 4U) << "16 KiB of output";
    EXPECT_TRUE(big->output_truncated);
    EXPECT_EQ(eval_ok("print(3.0, 0.1, -0.0) return 1"), (Json::array({1})));
}

TEST_F(ScriptDebug, NeedsARunningSession) {
    write("probe.lua", k_probe);
    runtime.emplace(engine::script::ScriptRuntime::Options{engine::core::ConfinedRoot{dir.path(), {}}, {}, false});
    EXPECT_FALSE(runtime->eval("return 1", std::nullopt, 1000).has_value());
    EXPECT_FALSE(runtime->inspect(scene.create_entity("x"), {}).has_value());
}

} // namespace
} // namespace quat::test
