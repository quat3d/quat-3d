// Script breakpoints and watches (ROADMAP A14.2, #331): a breakpoint's line
// records the stack, the first hit whose condition holds stops the game (the
// simulation clock pauses at the end of the update), watches stop on a
// change or a truthy value, and neither conditions nor watches can change the
// game.

#include <filesystem>
#include <fstream>
#include <string>

#include <nlohmann/json.hpp>

#include "engine/core/sim_clock.hpp"
#include "engine/core/utf8_path.hpp"
#include "script/script_fixture.hpp"

namespace quat::test {
namespace {

using Json = nlohmann::json;
using engine::script::ScriptRuntime;
using engine::script::WatchBreak;

// Line numbers matter: line 4 is `local doubled`, line 5 the `self.n` store.
constexpr const char* k_counter = "local M = {}\n"                          // 1
                                  "function M.on_update(self, dt)\n"        // 2
                                  "    self.n = (self.n or 0) + 1\n"        // 3
                                  "    local doubled = self.n * 2\n"        // 4
                                  "    self.list = self.list or {}\n"       // 5
                                  "    helper(self, doubled)\n"             // 6
                                  "end\n"                                   // 7
                                  "function helper(self, value)\n"          // 8
                                  "    self.last = value\n"                 // 9
                                  "end\n"                                   // 10
                                  "return M\n";                             // 11

class ScriptBreakpoints : public ScriptTest {
protected:
    engine::core::SimClock clock;
    entt::entity           guard = entt::null;

    ScriptRuntime& boot() {
        write("counter.lua", k_counter);
        guard = scripted("guard", "counter.lua");
        ScriptRuntime& r = start();
        engine::script::ScriptServices services;
        services.sim_clock = &clock;
        r.set_services(services);
        return r;
    }

    // Frames the way the frame loop runs them: the clock advances (nothing
    // while paused), then the scripts update with its dt.
    void tick(int n = 1) {
        for (int i = 0; i < n; ++i) {
            const float dt = clock.advance(1.0F / 60.0F);
            if (dt > 0.0F) runtime->update(dt);
        }
    }

    int run_until_stopped(int max_frames) {
        for (int i = 1; i <= max_frames; ++i) {
            if (clock.state().paused) return i - 1;
            tick();
        }
        return max_frames;
    }

    Json eval_ok(const std::string& code) {
        auto r = runtime->eval(code, guard, 1'000'000);
        EXPECT_TRUE(r.has_value()) << code << ": " << (r ? "" : r.error().message);
        return r ? r->values : Json();
    }
};

TEST_F(ScriptBreakpoints, ABreakpointStopsAtItsLineWithTheStackAndPausesTheClock) {
    ScriptRuntime& r = boot();
    auto bp = r.add_breakpoint("counter.lua", 9, "");
    ASSERT_TRUE(bp.has_value()) << bp.error().message;
    tick();
    const auto& stop = r.stopped();
    ASSERT_TRUE(stop.has_value());
    EXPECT_TRUE(clock.state().paused);
    EXPECT_EQ(stop->reason, "breakpoint");
    EXPECT_EQ(stop->source, bp->id);
    EXPECT_EQ(stop->entity, guard);
    EXPECT_EQ(stop->path, "counter.lua");
    EXPECT_EQ(stop->line, 9);
    ASSERT_GE(stop->stack.size(), 2U);
    EXPECT_EQ(stop->stack[0]["function"], "helper");
    EXPECT_EQ(stop->stack[0]["line"], 9);
    EXPECT_EQ(stop->stack[0]["locals"]["value"], 2);
    EXPECT_EQ(stop->stack[0]["locals"]["self"]["n"], 1);
    EXPECT_EQ(stop->stack[1]["line"], 6);
    EXPECT_EQ(stop->stack[1]["locals"]["doubled"], 2);
    EXPECT_EQ(r.breakpoints()[0].hits, 1U);
    // The callback ran to its end: a breakpoint holds the next frame, not
    // this one.
    EXPECT_EQ(eval_ok("return self.last")[0], 2);
}

// A definition line runs when the module first loads: the stop is in the
// chunk, outside any callback, so it has no entity.
TEST_F(ScriptBreakpoints, ADefinitionLineStopsWhenTheModuleLoads) {
    ScriptRuntime& r = boot();
    ASSERT_TRUE(r.add_breakpoint("counter.lua", 2, "").has_value());
    tick();
    ASSERT_TRUE(r.stopped().has_value());
    EXPECT_EQ(r.stopped()->entity, entt::entity{entt::null});
    EXPECT_EQ(r.stopped()->stack[0]["function"], "<chunk>");
}

// A frame the loop splits into simulation slices (sim dt above 8/120 s)
// calls update() once per slice: a stop in the first slice holds the rest of
// the frame, so no script runs past the breakpoint and the stop survives.
TEST_F(ScriptBreakpoints, AStopHoldsTheRestOfItsFrame) {
    ScriptRuntime& r = boot();
    ASSERT_TRUE(r.add_breakpoint("counter.lua", 4, "").has_value());
    const float dt = clock.advance(0.2F); // one long frame
    ASSERT_GT(dt, 0.0F);
    for (int slice = 0; slice < 3; ++slice) r.update(dt / 3.0F);
    ASSERT_TRUE(r.stopped().has_value()) << "the later slices kept the stop";
    EXPECT_FALSE(r.stopped()->stack.empty());
    EXPECT_EQ(eval_ok("return self.n")[0], 1) << "no script ran past the breakpoint";
    clock.resume(); // continue: the next frame runs and leaves the stop behind
    tick();
    EXPECT_EQ(eval_ok("return self.n")[0], 2);
}

TEST_F(ScriptBreakpoints, TheNextUpdateLeavesTheStopBehind) {
    ScriptRuntime& r = boot();
    ASSERT_TRUE(r.add_breakpoint("counter.lua", 4, "self.n == 2").has_value());
    tick();
    EXPECT_FALSE(r.stopped().has_value());
    tick();
    ASSERT_TRUE(r.stopped().has_value());
    const std::uint64_t first = r.stopped()->id;
    clock.resume(); // script.continue
    tick();
    EXPECT_FALSE(r.stopped().has_value()); // self.n == 3: no stop
    EXPECT_FALSE(clock.state().paused);
    EXPECT_GT(r.breakpoints()[0].hits, 2U);
    (void)first;
}

// #511: a stop ends the debug.step run it interrupts; the queued steps would
// carry the game past it (and the next stepped frame clears the stop).
TEST_F(ScriptBreakpoints, AStopDropsTheStepsQueuedBehindIt) {
    ScriptRuntime& r = boot();
    ASSERT_TRUE(r.add_breakpoint("counter.lua", 4, "self.n == 2").has_value());
    ASSERT_TRUE(clock.step(5).has_value());
    tick(5);
    ASSERT_TRUE(r.stopped().has_value());
    EXPECT_EQ(clock.state().steps_run, 2U) << "the third step never ran";
    EXPECT_EQ(clock.state().pending_steps, 0U);
    EXPECT_TRUE(clock.state().paused);
    EXPECT_EQ(eval_ok("return self.n")[0], 2);
}

// #511: breakpoints fire in simulated frames. A line hit by script.call /
// script.eval (here while the game sits paused) is neither a stop nor a hit.
TEST_F(ScriptBreakpoints, LinesRunOutsideAFrameAreNotHits) {
    ScriptRuntime& r = boot();
    tick(); // the script starts (a call needs a running instance)
    ASSERT_TRUE(r.add_breakpoint("counter.lua", 3, "").has_value());
    clock.pause();
    // script.call runs the module's on_update: line 3, outside any frame.
    auto called = r.call(guard, "on_update", Json::array({0.016}));
    ASSERT_TRUE(called.has_value()) << called.error().message;
    EXPECT_EQ(r.breakpoints()[0].hits, 0U);
    EXPECT_FALSE(r.stopped().has_value());
    clock.resume();
    tick();
    EXPECT_TRUE(r.stopped().has_value()) << "the frame's own line 3 still stops";
    EXPECT_EQ(r.breakpoints()[0].hits, 1U);
}

TEST_F(ScriptBreakpoints, ConditionsSeeTheLocalsOfTheLine) {
    ScriptRuntime& r = boot();
    ASSERT_TRUE(r.add_breakpoint("counter.lua", 6, "doubled >= 6").has_value());
    EXPECT_EQ(run_until_stopped(10), 3);
    ASSERT_TRUE(r.stopped().has_value());
    EXPECT_EQ(r.stopped()->stack[0]["locals"]["doubled"], 6);
}

TEST_F(ScriptBreakpoints, AFailingConditionIsReportedAndDoesNotStop) {
    ScriptRuntime& r = boot();
    ASSERT_TRUE(r.add_breakpoint("counter.lua", 4, "nothing.here > 1").has_value());
    tick(2);
    EXPECT_FALSE(r.stopped().has_value());
    EXPECT_FALSE(r.breakpoints()[0].last_error.empty());
}

TEST_F(ScriptBreakpoints, BreakpointsAreValidatedWhenSet) {
    ScriptRuntime& r = boot();
    EXPECT_FALSE(r.add_breakpoint("../counter.lua", 3, "").has_value());
    EXPECT_FALSE(r.add_breakpoint("/etc/passwd", 3, "").has_value());
    EXPECT_FALSE(r.add_breakpoint("missing.lua", 3, "").has_value());
    EXPECT_FALSE(r.add_breakpoint("counter.txt", 3, "").has_value());
    EXPECT_FALSE(r.add_breakpoint("bad\xff.lua", 3, "").has_value());
    EXPECT_FALSE(r.add_breakpoint("counter.lua", 0, "").has_value());
    EXPECT_FALSE(r.add_breakpoint("counter.lua", 12, "").has_value());
    auto bad = r.add_breakpoint("counter.lua", 3, "self.n ==");
    ASSERT_FALSE(bad.has_value());
    EXPECT_NE(bad.error().message.find("not a Lua expression"), std::string::npos);
    EXPECT_TRUE(r.breakpoints().empty());
}

// Only the confinement refuses these: each names a real .lua file with a
// valid extension, outside assets/scripts/ (and, on POSIX, through a
// symlinked folder inside it).
TEST_F(ScriptBreakpoints, PathsOutsideTheScriptsFolderAreRefused) {
    ScriptRuntime& r = boot();
    std::filesystem::path outside_dir = dir.path();
    outside_dir += "-outside"; // a sibling of the scripts folder
    std::filesystem::create_directories(outside_dir);
    std::ofstream(outside_dir / "secret.lua") << "local x = 1\nreturn x\n";
    const std::string sibling =
        "../" + engine::core::path_to_generic_utf8(outside_dir.filename()) + "/secret.lua";
    EXPECT_FALSE(r.add_breakpoint(sibling, 1, "").has_value()) << sibling;
    const std::string absolute = engine::core::path_to_generic_utf8(outside_dir / "secret.lua");
    EXPECT_FALSE(r.add_breakpoint(absolute, 1, "").has_value()) << absolute;
    std::error_code ec;
    std::filesystem::create_directory_symlink(outside_dir, dir.path() / "linked", ec);
    if (!ec) {
        auto linked = r.add_breakpoint("linked/secret.lua", 1, "");
        ASSERT_FALSE(linked.has_value()) << "a symlinked folder leads outside";
        EXPECT_NE(linked.error().message.find("outside"), std::string::npos) << linked.error().message;
    }
    EXPECT_TRUE(r.breakpoints().empty());
    std::filesystem::remove_all(outside_dir, ec);
}

TEST_F(ScriptBreakpoints, RemovedBreakpointsNoLongerStop) {
    ScriptRuntime& r = boot();
    auto bp = r.add_breakpoint("counter.lua", 3, "");
    ASSERT_TRUE(bp.has_value());
    EXPECT_TRUE(r.remove_breakpoint(bp->id));
    EXPECT_FALSE(r.remove_breakpoint(bp->id));
    tick(3);
    EXPECT_FALSE(r.stopped().has_value());
    ASSERT_TRUE(r.add_breakpoint("counter.lua", 3, "").has_value());
    r.clear_breakpoints();
    tick();
    EXPECT_FALSE(r.stopped().has_value());
}

TEST_F(ScriptBreakpoints, BreakpointsOutliveARestart) {
    ScriptRuntime& r = boot();
    ASSERT_TRUE(r.add_breakpoint("counter.lua", 3, "").has_value());
    r.stop();
    ASSERT_TRUE(r.start(scene).has_value());
    tick();
    EXPECT_TRUE(r.stopped().has_value());
}

TEST_F(ScriptBreakpoints, AChangeWatchStopsWhenItsValueChanges) {
    ScriptRuntime& r = boot();
    auto w = r.add_watch("self.n // 2", guard, WatchBreak::change);
    ASSERT_TRUE(w.has_value()) << w.error().message;
    // n: 1 -> 0 (first value, no stop), 2 -> 1 (changed: stop).
    EXPECT_EQ(run_until_stopped(10), 2);
    ASSERT_TRUE(r.stopped().has_value());
    EXPECT_EQ(r.stopped()->reason, "watch");
    EXPECT_EQ(r.stopped()->source, w->id);
    EXPECT_EQ(r.stopped()->watches[0]["value"], 1);
}

TEST_F(ScriptBreakpoints, ATruthyWatchStopsWhenItHolds) {
    ScriptRuntime& r = boot();
    ASSERT_TRUE(r.add_watch("self.n >= 4", guard, WatchBreak::truthy).has_value());
    EXPECT_EQ(run_until_stopped(10), 4);
}

TEST_F(ScriptBreakpoints, AReportOnlyWatchNeverStops) {
    ScriptRuntime& r = boot();
    ASSERT_TRUE(r.add_watch("self.last", guard, WatchBreak::never).has_value());
    tick(5);
    EXPECT_FALSE(r.stopped().has_value());
    EXPECT_EQ(r.watches()[0].value, 10);
    EXPECT_TRUE(r.watches()[0].error.empty());
}

TEST_F(ScriptBreakpoints, WatchesAndConditionsCannotChangeTheGame) {
    ScriptRuntime& r = boot();
    // They see copies: changing one changes nothing the script sees.
    ASSERT_TRUE(r.add_watch("table.insert(self.list, 1)", guard, WatchBreak::never).has_value());
    ASSERT_TRUE(r.add_breakpoint("counter.lua", 6, "rawget(self, 'n') and table.insert(self.list, 2)")
                    .has_value());
    // No engine API, no require, no print, no globals to set.
    ASSERT_TRUE(r.add_watch("print('x')", guard, WatchBreak::never).has_value());
    ASSERT_TRUE(r.add_watch("require('counter')", guard, WatchBreak::never).has_value());
    tick(3);
    EXPECT_EQ(eval_ok("return #self.list")[0], 0);
    EXPECT_FALSE(r.watches()[1].error.empty());
    EXPECT_FALSE(r.watches()[2].error.empty());
    EXPECT_FALSE(r.stopped().has_value());
}

// math.random would advance the generator scripts draw from.
TEST_F(ScriptBreakpoints, WatchesCannotDrawRandomNumbers) {
    ScriptRuntime& r = boot();
    ASSERT_TRUE(r.add_watch("math.random()", guard, WatchBreak::never).has_value());
    ASSERT_TRUE(r.add_watch("math.floor(self.n / 2)", guard, WatchBreak::never).has_value());
    tick(4);
    EXPECT_FALSE(r.watches()[0].error.empty());
    EXPECT_EQ(r.watches()[1].value, 2);
    EXPECT_TRUE(r.watches()[1].error.empty());
}

TEST_F(ScriptBreakpoints, AWatchThatRunsForeverIsCutShort) {
    ScriptRuntime& r = boot();
    ASSERT_TRUE(r.add_watch("(function() while true do end end)()", guard, WatchBreak::never)
                    .has_value());
    tick(2);
    EXPECT_FALSE(r.watches()[0].error.empty());
    EXPECT_EQ(eval_ok("return self.n")[0], 2); // the game went on
}

TEST_F(ScriptBreakpoints, AWatchOnAnEntityWithoutAScriptReportsIt) {
    ScriptRuntime& r = boot();
    const entt::entity plain = scene.create_entity("plain");
    ASSERT_TRUE(r.add_watch("self", plain, WatchBreak::change).has_value());
    tick();
    EXPECT_FALSE(r.watches()[0].error.empty());
    EXPECT_FALSE(r.stopped().has_value());
}

TEST_F(ScriptBreakpoints, WatchesAreValidatedWhenSet) {
    ScriptRuntime& r = boot();
    EXPECT_FALSE(r.add_watch("", guard, WatchBreak::change).has_value());
    EXPECT_FALSE(r.add_watch("self.n +", guard, WatchBreak::change).has_value());
    EXPECT_FALSE(r.add_watch(std::string(2000, 'a'), guard, WatchBreak::change).has_value());
    EXPECT_TRUE(r.watches().empty());
}

} // namespace
} // namespace quat::test
