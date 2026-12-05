// edit.undo / edit.redo / edit.history and the recording call filter (E1.3):
// scene.* edits made over the remote endpoint become undo steps in the shared
// history; a batch is one step; nothing records while playing; the methods are
// unavailable without a history.

#include <string>

#include <gtest/gtest.h>

#include "engine/scene/edit_history.hpp"
#include "remote/world_fixture.hpp"

namespace {

using quat::test::Json;
namespace code = engine::remote::rpc_code;
namespace s = engine::scene;

class EditHistoryCommands : public quat::test::WorldCommands {
protected:
    s::EditHistory history;

    void SetUp() override {
        services.edit_history = &history;
        register_commands();
        history.begin_frame(&scene, true, false);
    }

    [[nodiscard]] std::size_t entity_count() { return reg().view<s::Transform>().size(); }
};

TEST_F(EditHistoryCommands, ARemoteCreateIsOneUndoableStep) {
    const Json made = ok("scene.create", {{"name", "crate"}});
    EXPECT_EQ(entity_count(), 1U);
    const Json h = ok("edit.history");
    EXPECT_EQ(h["can_undo"], true);
    EXPECT_EQ(h["undo"].size(), 1U);
    EXPECT_EQ(h["undo"][0], "Create Entity");

    const Json u = ok("edit.undo");
    EXPECT_EQ(u["done"][0], "Create Entity");
    EXPECT_EQ(entity_count(), 0U);
    EXPECT_EQ(u["can_redo"], true);

    ok("edit.redo");
    EXPECT_EQ(entity_count(), 1U);
    EXPECT_TRUE(reg().valid(entity(made["id"])));
}

TEST_F(EditHistoryCommands, AnUpdateRestoresTheOldValues) {
    const Json made = ok("scene.create", {{"name", "lamp"}, {"components", {{"point_light", {{"radius", 3}}}}}});
    ok("scene.update", {{"entity", made["id"]}, {"components", {{"point_light", {{"radius", 9}}}}}});
    EXPECT_FLOAT_EQ(reg().get<s::PointLight>(entity(made["id"])).radius, 9.0F);
    ok("edit.undo");
    EXPECT_FLOAT_EQ(reg().get<s::PointLight>(entity(made["id"])).radius, 3.0F);
    ok("edit.redo");
    EXPECT_FLOAT_EQ(reg().get<s::PointLight>(entity(made["id"])).radius, 9.0F);
}

TEST_F(EditHistoryCommands, ABatchIsOneStep) {
    const Json commands = {{{"method", "scene.create"}, {"params", {{"name", "a"}}}},
                           {{"method", "scene.create"}, {"params", {{"name", "b"}}}}};
    ok("scene.batch", {{"commands", commands}});
    EXPECT_EQ(entity_count(), 2U);
    EXPECT_EQ(ok("edit.history")["undo_count"], 1U);
    ok("edit.undo");
    EXPECT_EQ(entity_count(), 0U);
}

TEST_F(EditHistoryCommands, AFailedCallRecordsNothing) {
    err("scene.destroy", {{"entity", 999999}}, code::not_found);
    EXPECT_EQ(ok("edit.history")["undo_count"], 0U);
    err("edit.undo", Json::object(), code::failed);
}

TEST_F(EditHistoryCommands, StepsUndoSeveralAtOnce) {
    ok("scene.create", {{"name", "a"}});
    ok("scene.create", {{"name", "b"}});
    const Json u = ok("edit.undo", {{"steps", 5}});
    EXPECT_EQ(u["done"].size(), 2U); // only two existed
    EXPECT_EQ(entity_count(), 0U);
    err("edit.undo", {{"steps", 0}}, code::invalid_params);
}

TEST_F(EditHistoryCommands, NothingRecordsWhilePlaying) {
    history.begin_frame(&scene, false, true);
    ok("scene.create", {{"name", "ghost"}});
    EXPECT_EQ(history.stack.undo_count(), 0U);
    err("edit.undo", Json::object(), code::failed);
    EXPECT_EQ(ok("edit.history")["recording"], false);
}

TEST_F(EditHistoryCommands, ANewEditDropsTheRedoBranch) {
    ok("scene.create", {{"name", "a"}});
    ok("edit.undo");
    ok("scene.create", {{"name", "b"}});
    EXPECT_EQ(ok("edit.history")["redo_count"], 0U);
    err("edit.redo", Json::object(), code::failed);
}

TEST_F(EditHistoryCommands, UnavailableWithoutAHistory) {
    services.edit_history = nullptr;
    register_commands();
    err("edit.undo", Json::object(), code::unavailable);
    err("edit.history", Json::object(), code::unavailable);
    ok("scene.create", {{"name", "plain"}}); // edits still work, unrecorded
}

} // namespace
