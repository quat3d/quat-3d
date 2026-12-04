// G21.0: the Lua `sim` and `units` tables (the same surface as the remote
// sim.* / units.* methods, engine/scene/sim_api.hpp).

#include "engine/scene/sim_session.hpp"
#include "script/script_fixture.hpp"

namespace quat::test {
namespace {

using namespace engine::scene;

TEST_F(ScriptTest, SimFromLua) {
    write("rts.lua", R"(
        function on_start(self)
            local st = sim.status()
            print("status", st.running, st.tick, st.tick_hz)
            local s = units.spawn({ def = "rifle", team = 1, positions = { {1, 2}, {3, 4} } })
            print("spawn", s.tick, s.count)
            sim.pause(true)
            local step = sim.step(2)
            print("step", step.tick, sim.tick())
            local q = units.query({ team = 1 })
            print("query", q.total, q.units[1].def, q.units[2].pos[1], q.units[2].pos[2])
            print("hash", #sim.hash().hashes, string.sub(sim.hash({ tick = 1 }).hashes[1].hash, 1, 2))
            print("speed", sim.speed(2).speed)
            local rec = sim.record({ op = "start" })
            sim.step()
            local saved = sim.record({ op = "stop", path = "replays/lua.qreplay" })
            print("record", rec.recording, saved.ticks, saved.end_tick)
            local r = sim.replay({ path = "replays/lua.qreplay" })
            print("replay", r.ok, r.tick)
            local ok, err = pcall(units.spawn, { def = "x" })
            print("bad", ok, err)
            ok, err = pcall(sim.step, "many")
            print("badstep", ok, err)
        end
    )");
    const entt::entity world = scene.create_entity("world");
    scene.registry().emplace<SimWorldSettings>(world, SimWorldSettings{.seed = 3, .tick_hz = 20});
    ASSERT_TRUE(start_sim_if_configured(scene.registry()));
    (void)scripted("rts", "rts.lua");
    start();
    engine::script::ScriptServices services;
    services.project_root = dir.path();
    runtime->set_services(services);
    frames();
    const auto log = script_log();
    EXPECT_TRUE(has_line(log, "status\ttrue\t0\t20")) << ::testing::PrintToString(log);
    EXPECT_TRUE(has_line(log, "spawn\t1\t2"));
    EXPECT_TRUE(has_line(log, "step\t2\t2"));
    EXPECT_TRUE(has_line(log, "query\t2\trifle\t3.0\t4.0"));
    EXPECT_TRUE(has_line(log, "hash\t1\t0x"));
    EXPECT_TRUE(has_line(log, "speed\t2.0"));
    EXPECT_TRUE(has_line(log, "record\ttrue\t1\t3"));
    EXPECT_TRUE(has_line(log, "replay\ttrue\t3"));
    EXPECT_TRUE(has_line(log, "bad\tfalse\tunits.spawn: give exactly one of positions"));
    EXPECT_TRUE(has_line(log, "badstep\tfalse\tsim.step: expected a number of ticks"));
    EXPECT_TRUE(std::filesystem::exists(dir.path() / "replays" / "lua.qreplay"));
    stop_sim_session(scene.registry());
}

TEST_F(ScriptTest, SimWithoutASessionSaysHowToStartOne) {
    write("nosim.lua", R"(
        function on_start(self)
            print("running", sim.status().running)
            local ok, err = pcall(units.query)
            print("query", ok, err)
        end
    )");
    (void)scripted("nosim", "nosim.lua");
    start();
    frames();
    const auto log = script_log();
    EXPECT_TRUE(has_line(log, "running\tfalse")) << ::testing::PrintToString(log);
    EXPECT_TRUE(has_line(log, "query\tfalse\tno simulation is running: add a sim_world component"));
}

} // namespace
} // namespace quat::test
