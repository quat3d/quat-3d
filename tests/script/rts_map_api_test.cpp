// G21.0b: the Lua `rts.map` table (the same surface as the remote
// rts.map.* methods, engine/scene/rts_map_api.hpp).

#include <chrono>
#include <filesystem>
#include <memory>
#include <thread>

#include "engine/scene/rts_map_api.hpp"
#include "script/script_fixture.hpp"

namespace quat::test {
namespace {

TEST_F(ScriptTest, RtsMapBakeJobAndStatusFromLua) {
    write("map.lua", R"(
        local job
        function on_start(self)
            local started = rts.map.bake({ path = "maps/lua.rtsmap", origin = {0, 0}, size = {64, 40} })
            job = started.job
            print("started", started.state)
            local ok, err = pcall(rts.map.bake, { path = "maps/bad.json", size = {4, 4} })
            print("bad", ok, err)
            ok, err = pcall(rts.map.status, { path = "maps/missing.rtsmap" })
            print("missing", ok, err)
            ok, err = pcall(rts.map.job, { job = 999 })
            print("unknown", ok, err)
        end
        function on_update(self, dt)
            if job == nil then return end
            local j = rts.map.job({ job = job })
            if j.state == "running" then return end
            job = nil
            local r = j.result
            print("done", j.state, r.width, r.height, r.sectors[1], r.sectors[2], j.rows_done, j.rows_total)
            local status = rts.map.status({ path = "maps/lua.rtsmap" })
            print("status", status.stale, status.hash == r.hash)
        end
    )");
    (void)scripted("map", "map.lua");
    start();
    const auto jobs = std::make_shared<engine::scene::RtsMapJobs>();
    engine::script::ScriptServices services;
    services.project_root = dir.path();
    services.rts_map_terrain = [] { return engine::scene::RtsMapTerrain{}; };
    services.rts_map_jobs = jobs;
    runtime->set_services(services);
    // The application polls the jobs once per frame; here, by hand.
    std::vector<std::string> log;
    for (int i = 0; i < 4000 && !has_line(log, "status\t"); ++i) {
        jobs->poll();
        frames();
        const auto lines = script_log();
        log.insert(log.end(), lines.begin(), lines.end());
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    EXPECT_TRUE(has_line(log, "started\trunning")) << ::testing::PrintToString(log);
    EXPECT_TRUE(has_line(log, "done\tdone\t64\t40\t2\t2\t2\t2")) << ::testing::PrintToString(log);
    EXPECT_TRUE(has_line(log, "status\tfalse\ttrue"));
    EXPECT_TRUE(has_line(log, "bad\tfalse\trts.map.bake.path: expected a path ending in .rtsmap"));
    EXPECT_TRUE(has_line(log, "missing\tfalse\trts.map.status.path: 'maps/missing.rtsmap': "));
    EXPECT_TRUE(has_line(log, "unknown\tfalse\trts.map.job.job: no job 999"));
    EXPECT_TRUE(std::filesystem::exists(dir.path() / "maps" / "lua.rtsmap"));
}

} // namespace
} // namespace quat::test
