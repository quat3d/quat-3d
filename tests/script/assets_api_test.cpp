// The Lua `assets` table (ROADMAP E2.1): assets.info and assets.resolve behave
// as the remote asset.info / asset.resolve methods.

#include <filesystem>

#include "script/script_fixture.hpp"

namespace quat::test {
namespace {

TEST_F(ScriptTest, AssetsInfoAndResolveReportIdentity) {
    write("assets/a.png", "png");
    write("assets/a.png.meta", R"({"format":1,"guid":"5f0c3e9a4b7d4c2e8a1d6b93f27e40c1","kind":"texture"})");
    write("assets/bare.wav", "wav");
    write("assets.lua", R"(
        function on_start(self)
            local info = assets.info{ path = "assets/a.png" }
            print("info", info.guid, info.path, info.kind, info.managed)
            local bare = assets.info{ path = "assets/bare.wav" }
            print("bare", bare.managed, bare.guid == nil)
            local plan = assets.migrate{}
            print("migrate", plan.dry_run, plan.changed)
            local minted = assets.mint{ path = "assets/bare.wav" }
            print("minted", minted.created, #minted.guid, assets.mint{ path = "assets/bare.wav" }.created)
            local r = assets.resolve{ refs = { "assets/a.png", { guid = info.guid, path = "assets/old.png" }, "assets/none.png" } }
            print("resolve", r.resolved[1].state, r.resolved[2].state, r.resolved[2].path, r.resolved[3].state)
            local refs = assets.references{ path = "assets/a.png" }
            print("refs", refs.path, #refs.scenes, #refs.scripts)
            local ok, err = pcall(assets.info, { path = "../x" })
            print("bad", ok, string.find(err, "leaves the project root", 1, true) ~= nil)
        end
    )");
    (void)scripted("assets", "assets.lua");
    start();
    engine::script::ScriptServices services;
    services.project_root = dir.path();
    runtime->set_services(services);
    frames();
    const auto log = script_log();
    EXPECT_TRUE(has_line(log, "info\t5f0c3e9a4b7d4c2e8a1d6b93f27e40c1\tassets/a.png\ttexture\ttrue"))
        << ::testing::PrintToString(log);
    EXPECT_TRUE(has_line(log, "bare\tfalse\ttrue"));
    EXPECT_TRUE(has_line(log, "minted\ttrue\t32\tfalse"));
    EXPECT_TRUE(has_line(log, "resolve\tok\tstale_hint\tassets/a.png\tmissing"));
    EXPECT_TRUE(has_line(log, "migrate\ttrue\ttrue")) << ::testing::PrintToString(log);
    EXPECT_TRUE(has_line(log, "refs\tassets/a.png\t0\t0"));
    EXPECT_TRUE(has_line(log, "bad\tfalse\ttrue"));
    EXPECT_TRUE(std::filesystem::exists(dir.path() / "assets" / "bare.wav.meta"));
}

TEST_F(ScriptTest, AssetsSetImportStoresOverridesAndRejectsBadSettings) {
    write("assets/m.glb", "glb");
    write("assets/m.glb.meta", R"({"format":1,"guid":"5f0c3e9a4b7d4c2e8a1d6b93f27e40c2","kind":"model"})");
    write("assets.lua", R"(
        function on_start(self)
            local r = assets.set_import{ path = "assets/m.glb", import = { lods = 3, scale = 1 } }
            print("set", r.import.lods, r.import.scale == nil, r.settings.scale, r.changed, r.cook, r.stale)
            local info = assets.info{ path = "assets/m.glb" }
            print("info", info.import.lods, info.settings.up_axis)
            local ok, err = pcall(assets.set_import, { path = "assets/m.glb", import = { lod = 3 } })
            print("bad", ok, string.find(err, "lods", 1, true) ~= nil)
            print("jobs", #assets.cook_job{}.jobs >= 0)
        end
    )");
    (void)scripted("assets", "assets.lua");
    start();
    engine::script::ScriptServices services;
    services.project_root = dir.path();
    runtime->set_services(services);
    frames();
    const auto log = script_log();
    EXPECT_TRUE(has_line(log, "set\t3\ttrue\t1.0\ttrue\tuncooked\tfalse")) << ::testing::PrintToString(log);
    EXPECT_TRUE(has_line(log, "info\t3\ty")) << ::testing::PrintToString(log);
    EXPECT_TRUE(has_line(log, "bad\tfalse\ttrue")) << ::testing::PrintToString(log);
    EXPECT_TRUE(has_line(log, "jobs\ttrue")) << ::testing::PrintToString(log);
}

} // namespace
} // namespace quat::test
