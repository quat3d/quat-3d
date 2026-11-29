// The `scatter` script table (ROADMAP R9.5): strokes in world space, seeds,
// undo, info and parameter errors.

#include "engine/scene/scatter.hpp"
#include "script/script_fixture.hpp"

namespace quat::test {
namespace {

namespace s = engine::scene;

TEST_F(ScriptTest, ScatterStrokesAndUndo) {
    write("painter.lua", R"(
        function on_start(self)
            local e = self.entity
            e:set("instanced_mesh", { shape = "sphere" })
            print("none", scatter.info(e))
            local seed = scatter.stroke(e, vec3(3, 0, 4), { radius = 2, density = 1 })
            print("seeded", seed ~= 0)
            print("given", scatter.stroke(e, vec3(3, 0, 4), { op = "erase", strength = 0.5, seed = 9 }))
            print("info", scatter.info(e).strokes)
            print("undo", scatter.undo(e), scatter.info(e).strokes)
            local ok, err = pcall(scatter.stroke, e, vec3(0, 0, 0), { radius = 0 })
            print("bad", ok, err)
            ok, err = pcall(scatter.stroke, e, vec3(0, 0, 0), { op = "paint" })
            print("op", ok, err)
            ok, err = pcall(scatter.stroke, e, vec3(0, 0, 0), { size = 2 })
            print("key", ok, err)
        end
    )");
    const entt::entity e = scripted("painter", "painter.lua");
    start();
    frames();
    const auto log = script_log();
    EXPECT_TRUE(has_line(log, "none\tnil")) << ::testing::PrintToString(log);
    EXPECT_TRUE(has_line(log, "seeded\ttrue")) << ::testing::PrintToString(log);
    EXPECT_TRUE(has_line(log, "given\t9")) << ::testing::PrintToString(log);
    EXPECT_TRUE(has_line(log, "info\t2")) << ::testing::PrintToString(log);
    EXPECT_TRUE(has_line(log, "undo\t1\t1")) << ::testing::PrintToString(log);
    EXPECT_TRUE(has_line(log, "bad\tfalse\tscatter.stroke.radius: expected a number in [0.001, 1000]"))
        << ::testing::PrintToString(log);
    EXPECT_TRUE(has_line(log, "op\tfalse\tscatter.stroke.op: expected one of \"add\", \"erase\""))
        << ::testing::PrintToString(log);
    EXPECT_TRUE(has_line(log, "key\tfalse\tscatter.stroke.size: unknown field")) << ::testing::PrintToString(log);
    const auto& brush = scene.registry().get<s::ScatterBrush>(e);
    ASSERT_EQ(brush.strokes.size(), 1U);
    EXPECT_FLOAT_EQ(brush.strokes[0].centre.x, 3.0F); // the entity sits at the origin
    EXPECT_FLOAT_EQ(brush.strokes[0].centre.y, 4.0F);
    EXPECT_FLOAT_EQ(brush.strokes[0].radius, 2.0F);
}

} // namespace
} // namespace quat::test
