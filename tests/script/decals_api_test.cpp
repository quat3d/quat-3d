// R24.1: the Lua `decals` table (the same surface as the remote decal.*
// commands): place, edit, get, query and remove.

#include "engine/scene/decal.hpp"
#include "script/script_fixture.hpp"

namespace quat::test {
namespace {

using namespace engine::scene;

TEST_F(ScriptTest, DecalsFromLua) {
    write("decals.lua", R"(
        function on_start(self)
            local a = decals.place({ position = { 0, 0, 0 }, size = { 2, 2 }, name = "oil",
                                     sort_order = 3, color = "#202020" })
            local b = decals.place({ position = { 0.5, 0, 0 }, size = 2 })
            print("names", a:name(), b:name())
            local d = decals.edit(a, { position = { 0.2, 0, 0 }, opacity = 0.5 })
            -- Three-number arrays reach Lua as vec3.
            print("edit", string.format("%.1f %.1f", d.position.x, d.decal.opacity))
            local hits = decals.query({ at = { 0.4, 0, 0 } })
            print("query", #hits, hits[1].name, hits[2].name)
            print("get", decals.get(a).decal.sort_order)
            local ok, err = pcall(decals.edit, a, { roughness = 3 })
            print("bad", ok, err)
            print("removed", decals.remove(b), #decals.query())
        end
    )");
    (void)scripted("painter", "decals.lua");
    start();
    frames();
    const auto log = script_log();
    EXPECT_TRUE(has_line(log, "names\toil\tdecal")) << ::testing::PrintToString(log);
    EXPECT_TRUE(has_line(log, "edit\t0.2 0.5"));
    EXPECT_TRUE(has_line(log, "query\t2\tdecal\toil")); // draw order: sort_order 0 first
    EXPECT_TRUE(has_line(log, "get\t3"));
    EXPECT_TRUE(has_line(log, "bad\tfalse\tdecals.edit: "));
    EXPECT_TRUE(has_line(log, "roughness"));
    EXPECT_TRUE(has_line(log, "removed\ttrue\t1"));
    EXPECT_EQ(scene.registry().view<Decal>().size(), 1U);
}

// With a project root the Lua table checks texture paths like decal.place
// does over MCP: a typo is an error in the script, not a decal that never
// draws; a path with ':' (an NTFS alternate data stream) is refused up front.
TEST_F(ScriptTest, DecalsFromLuaCheckTexturePaths) {
    write("mark.png", "not really a png"); // only existence and extension are checked
    write("decals.lua", R"(
        function on_start(self)
            local ok, err = pcall(decals.place, { position = { 0, 0, 0 }, albedo = "none.png" })
            print("missing", ok, err)
            print("present", pcall(decals.place, { position = { 0, 0, 0 }, albedo = "mark.png" }))
            local sok, serr = pcall(decals.place, { position = { 0, 0, 0 }, albedo = "mark.png:stream" })
            print("stream", sok, serr)
            local eok, eerr = pcall(decals.place, { position = { 0, 0, 0 }, albedo = "../outside.png" })
            print("escape", eok, eerr)
        end
    )");
    (void)scripted("painter", "decals.lua");
    start();
    engine::script::ScriptServices services;
    services.project_root = dir.path();
    runtime->set_services(services);
    frames();
    const auto log = script_log();
    EXPECT_TRUE(has_line(log, "missing\tfalse\tdecals.place: albedo: no file 'none.png' in the project"))
        << ::testing::PrintToString(log);
    EXPECT_TRUE(has_line(log, "present\ttrue"));
    EXPECT_TRUE(has_line(log, "stream\tfalse\tdecals.place: albedo: the path contains ':'"));
    EXPECT_TRUE(has_line(log, "escape\tfalse\tdecals.place: albedo: "));
    EXPECT_EQ(scene.registry().view<Decal>().size(), 1U) << "only the valid one was placed";
}

} // namespace
} // namespace quat::test
