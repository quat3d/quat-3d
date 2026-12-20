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

TEST_F(ScriptTest, AssetsMoveDuplicateAndDeleteRefuseWhatBreaks) {
    write("assets/a.png", "png");
    write("assets/a.png.meta", R"({"format":1,"guid":"5f0c3e9a4b7d4c2e8a1d6b93f27e40c3","kind":"texture"})");
    write("assets/scenes/s.json", R"({"version":3,"entities":[{"name":"d","parent":-1,"decal":{"albedo":{"guid":"5f0c3e9a4b7d4c2e8a1d6b93f27e40c3","path":"assets/a.png"}}}]})");
    write("assets.lua", R"(
        function on_start(self)
            local m = assets.move{ from = "assets/a.png", to = "assets/b.png" }
            print("moved", m.moved[1].from, m.moved[1].to)
            local d = assets.delete{ path = "assets/b.png" }
            print("refused", d.deleted, #d.referenced_by.scenes)
            local c = assets.duplicate{ from = "assets/b.png", to = "assets/c.png" }
            print("copied", #c.created, c.created[1].guid ~= m.moved[1].guid)
            local f = assets.delete{ path = "assets/b.png", force = true }
            print("forced", f.deleted)
            local ok, err = pcall(assets.move, { from = "assets/c.png", to = "../x.png" })
            print("bad", ok)
        end
    )");
    (void)scripted("assets", "assets.lua");
    start();
    engine::script::ScriptServices services;
    services.project_root = dir.path();
    runtime->set_services(services);
    frames();
    const auto log = script_log();
    EXPECT_TRUE(has_line(log, "moved\tassets/a.png\tassets/b.png")) << ::testing::PrintToString(log);
    EXPECT_TRUE(has_line(log, "refused\tfalse\t1")) << ::testing::PrintToString(log);
    EXPECT_TRUE(has_line(log, "copied\t1\ttrue")) << ::testing::PrintToString(log);
    EXPECT_TRUE(has_line(log, "forced\ttrue")) << ::testing::PrintToString(log);
    EXPECT_TRUE(has_line(log, "bad\tfalse")) << ::testing::PrintToString(log);
    EXPECT_TRUE(std::filesystem::exists(dir.path() / "assets" / "c.png"));
    EXPECT_FALSE(std::filesystem::exists(dir.path() / "assets" / "b.png"));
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

TEST_F(ScriptTest, PrefabsReadAndCreateVariant) {
    write("assets/u.prefab.json", R"({"format":1,"nodes":[{"id":"a1b2c3d4","parent":null,"name":"Unit","components":{"point_light":{"radius":4}}}]})");
    write("assets/u.prefab.json.meta", R"({"format":1,"guid":"5f0c3e9a4b7d4c2e8a1d6b93f27e40c9","kind":"prefab"})");
    write("prefabs.lua", R"(
        function on_start(self)
            local r = prefabs.read{ prefab = "assets/u.prefab.json", resolved = true }
            print("read", r.guid, r.variant, r.resolved.node_count, r.resolved.nodes[1].name)
            local v = prefabs.create_variant{ base = "assets/u.prefab.json", path = "assets/vet.prefab.json",
                                              overrides = { overrides = { [""] = { name = "Veteran" } } } }
            print("variant", v.path, #v.guid)
            local back = prefabs.read{ prefab = v.path, resolved = true }
            print("back", back.variant, back.resolved.nodes[1].name)
            local ok, err = pcall(prefabs.read, { prefab = "assets/none.prefab.json" })
            print("bad", ok, string.find(err, "not in the project", 1, true) ~= nil)
        end
    )");
    (void)scripted("prefabs", "prefabs.lua");
    start();
    engine::script::ScriptServices services;
    services.project_root = dir.path();
    runtime->set_services(services);
    frames();
    const auto log = script_log();
    EXPECT_TRUE(has_line(log, "read\t5f0c3e9a4b7d4c2e8a1d6b93f27e40c9\tfalse\t1\tUnit")) << ::testing::PrintToString(log);
    EXPECT_TRUE(has_line(log, "variant\tassets/vet.prefab.json\t32")) << ::testing::PrintToString(log);
    EXPECT_TRUE(has_line(log, "back\ttrue\tVeteran")) << ::testing::PrintToString(log);
    EXPECT_TRUE(has_line(log, "bad\tfalse\ttrue")) << ::testing::PrintToString(log);
}

} // namespace
} // namespace quat::test
