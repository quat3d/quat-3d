// scatter.* world commands (ROADMAP R9.5): strokes in world coordinates,
// undo, info, and their parameter errors.

#include <cstdint>
#include <string>
#include <vector>

#include "engine/core/event_ring.hpp"
#include "engine/scene/scatter.hpp"
#include "engine/scene/scene_changes.hpp"
#include "world_fixture.hpp"

namespace quat::test {
namespace {

namespace rc = engine::remote::rpc_code;
namespace s = engine::scene;

class WorldScatter : public WorldCommands {
protected:
    void SetUp() override { register_commands(); }

    Json make_bed() {
        return ok("scene.create", {{"name", "flowers"},
                                   {"components",
                                    {{"transform", {{"position", {10, 0, 5}}}},
                                     {"instanced_mesh", {{"shape", "sphere"}}}}}})["id"];
    }
};

TEST_F(WorldScatter, StrokesAreStoredRelativeToTheEntityAndUndo) {
    const Json id = make_bed();
    Json out = ok("scatter.stroke", {{"entity", id}, {"centre", {12, 5}}, {"radius", 3}, {"density", 1}});
    EXPECT_EQ(out["strokes"], 1);
    const auto first_seed = out["seed"].get<std::uint32_t>();
    EXPECT_NE(first_seed, 0U);
    const auto& brush = reg().get<s::ScatterBrush>(entity(id));
    ASSERT_EQ(brush.strokes.size(), 1U);
    EXPECT_FLOAT_EQ(brush.strokes[0].centre.x, 2.0F); // world 12 - entity 10
    EXPECT_FLOAT_EQ(brush.strokes[0].centre.y, 0.0F);
    EXPECT_EQ(brush.strokes[0].op, s::ScatterStrokeOp::add);

    out = ok("scatter.stroke", {{"entity", id}, {"centre", {10, 5}}, {"op", "erase"}, {"strength", 0.5}, {"seed", 42}});
    EXPECT_EQ(out["seed"], 42);
    EXPECT_EQ(reg().get<s::ScatterBrush>(entity(id)).strokes[1].op, s::ScatterStrokeOp::erase);

    (void)s::scatter_system(reg(), {});
    out = ok("scatter.info", {{"entity", id}});
    EXPECT_EQ(out["strokes"], 2);
    EXPECT_GT(out["instances"].get<int>(), 10);
    EXPECT_EQ(out["recent_strokes"].size(), 2U);
    EXPECT_EQ(out["recent_strokes"][1]["op"], "erase");

    out = ok("scatter.undo", {{"entity", id}, {"count", 5}});
    EXPECT_EQ(out["removed"], 2);
    EXPECT_EQ(out["strokes"], 0);
    (void)s::scatter_system(reg(), {});
    EXPECT_EQ(ok("scatter.info", {{"entity", id}})["instances"], 0);
}

TEST_F(WorldScatter, ErrorsNameTheField) {
    const Json id = make_bed();
    EXPECT_EQ(err("scatter.stroke", {{"entity", id}}, rc::invalid_params), "centre: required: [x, z] in world space");
    EXPECT_EQ(err("scatter.stroke", {{"entity", id}, {"centre", {1, 2, 3}}}, rc::invalid_params),
              "centre: expected [x, z] in world space (finite, within 1e6)");
    EXPECT_EQ(err("scatter.stroke", {{"entity", id}, {"centre", {1, 2}}, {"op", "paint"}}, rc::invalid_params),
              "op: expected one of \"add\", \"erase\"");
    EXPECT_EQ(err("scatter.stroke", {{"entity", id}, {"centre", {1, 2}}, {"radius", 0}}, rc::invalid_params),
              "radius: expected a number in [0.001, 1000]");
    EXPECT_NE(err("scatter.undo", {{"entity", id}}, rc::not_found).find("has no scatter_brush"), std::string::npos);
    EXPECT_NE(err("scatter.info", {{"entity", id}}, rc::not_found).find("has no scatter"), std::string::npos);
    err("scatter.stroke", {{"centre", {1, 2}}}, rc::invalid_params);
}

// A11.2: scatter.stroke / scatter.undo write the brush in place (not through
// the codec), so they report it to the scene change log themselves: one
// component_changed per edit, none for a refused stroke or an empty undo.
TEST_F(WorldScatter, StrokesAndUndoAreReportedOnce) {
    engine::core::EventRing ring(64);
    const auto drain = [&] {
        auto* log = s::change_log(reg());
        EXPECT_NE(log, nullptr);
        const std::uint64_t before = ring.last_seq();
        if (log != nullptr) (void)log->flush(ring, 1.0);
        return ring.query(before, 1000).events;
    };
    const Json id = make_bed();
    (void)drain(); // the load and the creation
    const auto expect_brush_change = [&](const std::vector<engine::core::Event>& events) {
        ASSERT_EQ(events.size(), 1U);
        EXPECT_EQ(events[0].kind, engine::core::EventKind::component_changed);
        EXPECT_EQ(events[0].entity_a, static_cast<std::uint32_t>(entt::to_integral(entity(id))));
        EXPECT_NE(s::SceneChangeLog::component_bit("scatter_brush"), 0U);
        EXPECT_EQ(events[0].components, s::SceneChangeLog::component_bit("scatter_brush"));
    };

    (void)ok("scatter.stroke", {{"entity", id}, {"centre", {12, 5}}});
    expect_brush_change(drain());
    (void)ok("scatter.undo", {{"entity", id}});
    expect_brush_change(drain());

    // Nothing written, nothing reported.
    EXPECT_EQ(ok("scatter.undo", {{"entity", id}})["removed"], 0);
    (void)err("scatter.stroke", {{"entity", id}, {"centre", {12, 5}}, {"radius", -1}}, rc::invalid_params);
    (void)ok("scatter.info", {{"entity", id}});
    const Json bare = ok("scene.create", {{"name", "bare"}})["id"];
    (void)drain();
    (void)err("scatter.undo", {{"entity", bare}}, rc::not_found);
    EXPECT_TRUE(drain().empty());
}

} // namespace
} // namespace quat::test
