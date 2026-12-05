// G21.0b: the Lua `rts.map` table (the same surface as the remote
// rts.map.* methods, engine/scene/rts_map_api.hpp).

#include <filesystem>

#include "engine/scene/rts_map_api.hpp"
#include "script/script_fixture.hpp"

namespace quat::test {
namespace {

TEST_F(ScriptTest, RtsMapBakeAndStatusFromLua) {
    write("map.lua", R"(
        function on_start(self)
            local baked = rts.map.bake({ path = "maps/lua.rtsmap", origin = {0, 0}, size = {64, 40} })
            print("bake", baked.width, baked.height, baked.sectors[1], baked.sectors[2])
            local status = rts.map.status({ path = "maps/lua.rtsmap" })
            print("status", status.stale, status.hash == baked.hash)
            local job = rts.map.bake({ path = "maps/async.rtsmap", origin = {0, 0}, size = {40, 40}, async = true })
            local info = rts.map.job({ id = job.job })
            print("job", job.kind, info.state, info.progress)
            print("jobs", #rts.map.job().jobs)
            local cancelled = rts.map.job({ id = job.job, cancel = true })
            print("cancel", cancelled.cancel_requested, cancelled.state)
            local ok, err = pcall(rts.map.bake, { path = "maps/bad.json", size = {4, 4} })
            print("bad", ok, err)
            ok, err = pcall(rts.map.status, { path = "maps/missing.rtsmap" })
            print("missing", ok, err)
        end
    )");
    (void)scripted("map", "map.lua");
    start();
    engine::script::ScriptServices services;
    services.project_root = dir.path();
    services.rts_map_terrain = [] { return engine::scene::RtsMapTerrain{}; };
    runtime->set_services(services);
    frames();
    const auto log = script_log();
    EXPECT_TRUE(has_line(log, "bake\t64\t40\t2\t2")) << ::testing::PrintToString(log);
    EXPECT_TRUE(has_line(log, "status\tfalse\ttrue"));
    EXPECT_TRUE(has_line(log, "job\tbake\tgathering\t0.0"));
    EXPECT_TRUE(has_line(log, "jobs\t1"));
    EXPECT_TRUE(has_line(log, "cancel\ttrue\tcancelled"));
    EXPECT_TRUE(has_line(log, "bad\tfalse\trts.map.bake.path: expected a path ending in .rtsmap"));
    EXPECT_TRUE(has_line(log, "missing\tfalse\trts.map.status.path: 'maps/missing.rtsmap': "));
    EXPECT_TRUE(std::filesystem::exists(dir.path() / "maps" / "lua.rtsmap"));
}

} // namespace
} // namespace quat::test
