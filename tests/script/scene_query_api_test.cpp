// scene.query from Lua (issue #326): the remote query language, returning
// the matching entities in order; bad specs raise a precise error.

#include "script/script_fixture.hpp"

namespace quat::test {
namespace {

TEST_F(ScriptTest, SceneQueryFindsEntitiesByComponentFieldAndPosition) {
    write("query.lua", R"(
        function on_start(self)
            for i = 1, 4 do
                scene.spawn({ name = "lamp" .. i, transform = { position = vec3(i * 2, 0, 0) },
                              point_light = { radius = i } })
            end
            scene.spawn({ name = "rock", primitive = { shape = "sphere" } })
            local bright = scene.query({ all = { "point_light" },
                where = { { component = "point_light", field = "radius", op = "ge", value = 3 } } })
            print("bright", #bright, bright[1]:name(), bright[2]:name())
            local close = scene.query({ near = { point = vec3(3, 0, 0), radius = 1.5 }, sort = "distance" })
            print("close", #close, close[1]:name(), close[2]:name())
            local lit = scene.query({ any = { "point_light", "primitive" }, none = { "primitive" }, limit = 2 })
            print("paged", #lit)
            local found, warnings = scene.query({ where = { { component = "point_light", field = "radiu",
                                                               op = "eq", value = 1 } } })
            print("warn", #found, warnings[1])
            local _, none = scene.query({ all = { "point_light" } })
            print("nowarn", none)
            local ok, err = pcall(scene.query, { all = { "lamp" } })
            print("bad", ok, err)
        end
    )");
    scripted("querier", "query.lua");
    start();
    frames();
    const auto log = script_log();
    EXPECT_TRUE(has_line(log, "bright\t2\tlamp3\tlamp4")) << ::testing::PrintToString(log);
    EXPECT_TRUE(has_line(log, "close\t2\tlamp1\tlamp2")) << ::testing::PrintToString(log);
    EXPECT_TRUE(has_line(log, "paged\t2")) << ::testing::PrintToString(log);
    EXPECT_TRUE(has_line(log, "warn\t0\twhere[0]: no 'point_light' component")) << ::testing::PrintToString(log);
    EXPECT_TRUE(has_line(log, "nowarn\tnil")) << ::testing::PrintToString(log);
    EXPECT_TRUE(has_line(log, "bad\tfalse")) << ::testing::PrintToString(log);
    EXPECT_TRUE(has_line(log, "all[0]: unknown component 'lamp'")) << ::testing::PrintToString(log);
}

} // namespace
} // namespace quat::test
