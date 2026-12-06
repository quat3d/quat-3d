// edit.undo / edit.redo / edit.history and the recording call filter (E1.3):
// scene.* edits made over the remote endpoint become undo steps in the shared
// history; a batch is one step; nothing records while playing; the methods are
// unavailable without a history.

#include <expected>
#include <filesystem>
#include <fstream>
#include <vector>
#include <string>

#include <gtest/gtest.h>

#include "engine/scene/edit_history.hpp"
#include "engine/scene/scene_changes.hpp"
#include "engine/terrain/vista_params.hpp"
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

TEST_F(EditHistoryCommands, ARolledBackAtomicBatchRecordsNothingAndKeepsTheRedoBranch) {
    ok("scene.create", {{"name", "a"}});
    ok("edit.undo"); // a redo step exists
    ASSERT_EQ(history.stack.redo_count(), 1U);
    const Json commands = {{{"method", "scene.create"}, {"params", {{"name", "b"}}}},
                           {{"method", "scene.destroy"}, {"params", {{"entity", 999999}}}}};
    const Json r = ok("scene.batch", {{"commands", commands}, {"atomic", true}});
    EXPECT_EQ(r["applied"], false);
    EXPECT_EQ(entity_count(), 0U);
    EXPECT_EQ(history.stack.undo_count(), 0U);
    EXPECT_EQ(history.stack.redo_count(), 1U) << "a no-op batch must not drop the redo branch";
}

TEST_F(EditHistoryCommands, ABatchWhoseFirstCommandFailsRecordsNothing) {
    const Json commands = {{{"method", "scene.destroy"}, {"params", {{"entity", 999999}}}},
                           {{"method", "scene.create"}, {"params", {{"name", "never"}}}}};
    ok("scene.batch", {{"commands", commands}}); // stop_on_error: nothing ran
    EXPECT_EQ(entity_count(), 0U);
    EXPECT_EQ(history.stack.undo_count(), 0U);
}

TEST_F(EditHistoryCommands, ANoOpStructuralCallRecordsNothing) {
    ok("scene.clear", {{"keep_lights", false}}); // an empty scene
    EXPECT_EQ(history.stack.undo_count(), 0U);
}

TEST_F(EditHistoryCommands, EditMethodsCannotRunInsideABatch) {
    const Json commands = {{{"method", "edit.undo"}, {"params", Json::object()}}};
    err("scene.batch", {{"commands", commands}}, code::invalid_params);
}

TEST_F(EditHistoryCommands, ReparentDuplicateRemoveAndClearUndo) {
    const Json a = ok("scene.create", {{"name", "a"}, {"components", {{"point_light", {{"radius", 2}}}}}});
    const Json b = ok("scene.create", {{"name", "b"}});
    ok("scene.set_parent", {{"entity", b["id"]}, {"parent", a["id"]}});
    ASSERT_TRUE(reg().all_of<s::Parent>(entity(b["id"])));
    ok("edit.undo");
    EXPECT_FALSE(reg().all_of<s::Parent>(entity(b["id"])));
    ok("edit.redo");
    EXPECT_EQ(reg().get<s::Parent>(entity(b["id"])).entity, entity(a["id"]));

    const std::size_t before_dup = entity_count();
    ok("scene.duplicate", {{"entity", a["id"]}, {"recursive", false}}); // a has a child: copy only a
    EXPECT_EQ(entity_count(), before_dup + 1);
    ok("edit.undo");
    EXPECT_EQ(entity_count(), before_dup);

    ok("scene.remove_components", {{"entity", a["id"]}, {"components", {"point_light"}}});
    EXPECT_FALSE(reg().all_of<s::PointLight>(entity(a["id"])));
    ok("edit.undo");
    EXPECT_TRUE(reg().all_of<s::PointLight>(entity(a["id"])));

    ok("scene.clear", {{"keep_lights", false}});
    EXPECT_EQ(entity_count(), 0U);
    ok("edit.undo");
    EXPECT_EQ(entity_count(), before_dup);
}

TEST_F(EditHistoryCommands, ARemoteEditAndAnEditorStepShareOneHistory) {
    const Json made = ok("scene.create", {{"name", "lamp"}});
    // The editor records a rename of the same entity into the same history.
    reg().get<s::Name>(entity(made["id"])).value = "sun";
    history.record_rename(scene, entity(made["id"]), "lamp", "sun");
    EXPECT_EQ(ok("edit.history")["undo"][0], "Rename");
    ok("edit.undo"); // the editor's step, taken back remotely
    EXPECT_EQ(reg().get<s::Name>(entity(made["id"])).value, "lamp");
    ok("edit.undo"); // the remote create
    EXPECT_EQ(entity_count(), 0U);
}

TEST_F(EditHistoryCommands, AWholeSceneStepPastTheCapForgetsTheHistory) {
    ok("scene.create", {{"name", "first"}});
    ASSERT_EQ(history.stack.undo_count(), 1U);
    for (int i = 0; i < 20'001; ++i) (void)scene.create_entity("filler");
    history.begin_frame(&scene, true, true);
    // A batch snapshots the whole scene: past the cap the edit happens and the
    // history is dropped rather than left stale.
    const Json commands = {{{"method", "scene.create"}, {"params", {{"name", "last"}}}}};
    ok("scene.batch", {{"commands", commands}});
    EXPECT_EQ(history.stack.undo_count(), 0U);
}

TEST_F(EditHistoryCommands, ASubtreeStepRecordsInALargeScene) {
    for (int i = 0; i < 20'001; ++i) (void)scene.create_entity("filler");
    history.begin_frame(&scene, true, true);
    const Json made = ok("scene.create", {{"name", "last"}});
    EXPECT_EQ(history.stack.undo_count(), 1U) << "a step that names what it touches has no size cap";
    ok("edit.undo");
    EXPECT_FALSE(reg().valid(entity(made["id"])));
    EXPECT_EQ(entity_count(), 20'001U);
}

TEST_F(EditHistoryCommands, AStructuralUndoLeavesEditsElsewhereAlone) {
    const Json a = ok("scene.create", {{"name", "a"}});
    const Json lamp = ok("scene.create", {{"name", "lamp"}, {"components", {{"point_light", {{"radius", 3}}}}}});
    // An edit the history does not track (a panel, a script) on an entity the
    // next steps never touch.
    reg().get<s::PointLight>(entity(lamp["id"])).radius = 42.0F;
    const Json kid = ok("scene.create", {{"name", "kid"}, {"parent", a["id"]}});
    ok("edit.undo"); // takes back the create of `kid`
    EXPECT_FALSE(reg().valid(entity(kid["id"])));
    EXPECT_FLOAT_EQ(reg().get<s::PointLight>(entity(lamp["id"])).radius, 42.0F)
        << "undo restores the entities the step touched, not the whole scene";
    ASSERT_TRUE(reg().all_of<s::Children>(entity(a["id"])) ? reg().get<s::Children>(entity(a["id"])).entities.empty() : true);
}

TEST_F(EditHistoryCommands, ADeleteUndoRestoresTheSubtreeAndTheParentsChildren) {
    const Json root = ok("scene.create", {{"name", "root"}});
    const Json mid = ok("scene.create", {{"name", "mid"}, {"parent", root["id"]}});
    const Json leaf = ok("scene.create", {{"name", "leaf"}, {"parent", mid["id"]},
                                          {"components", {{"point_light", {{"radius", 5}}}}}});
    ok("scene.destroy", {{"entity", mid["id"]}});
    EXPECT_FALSE(reg().valid(entity(mid["id"])));
    EXPECT_FALSE(reg().valid(entity(leaf["id"])));
    EXPECT_TRUE(reg().get<s::Children>(entity(root["id"])).entities.empty());
    ok("edit.undo");
    ASSERT_TRUE(reg().valid(entity(leaf["id"])));
    EXPECT_EQ(reg().get<s::Parent>(entity(leaf["id"])).entity, entity(mid["id"]));
    EXPECT_FLOAT_EQ(reg().get<s::PointLight>(entity(leaf["id"])).radius, 5.0F);
    ASSERT_EQ(reg().get<s::Children>(entity(root["id"])).entities.size(), 1U);
    ok("edit.redo");
    EXPECT_FALSE(reg().valid(entity(mid["id"])));
    EXPECT_TRUE(reg().get<s::Children>(entity(root["id"])).entities.empty());
}

TEST_F(EditHistoryCommands, ASpawnedModelUnderAParentUndoesAndRelinksTheParent) {
    services.project_root = [] { return std::filesystem::temp_directory_path(); };
    services.spawn_model = [this](const std::filesystem::path&)
        -> std::expected<std::vector<entt::entity>, engine::core::Error> {
        const entt::entity root = scene.create_entity("model");
        const entt::entity child = scene.create_entity("model child");
        scene.set_parent(child, root);
        return std::vector<entt::entity>{root};
    };
    register_commands();
    history.begin_frame(&scene, true, false);
    {
        std::ofstream(std::filesystem::temp_directory_path() / "e1_spawn_test.glb") << "x";
    }
    const Json holder = ok("scene.create", {{"name", "holder"}});
    reg().emplace<s::PointLight>(entity(holder["id"])).lumens = 5.0F;
    const Json r = ok("asset.spawn_model", {{"path", "e1_spawn_test.glb"}, {"parent", holder["id"]}});
    const entt::entity root = entity(r["roots"][0]);
    ASSERT_EQ(reg().get<s::Children>(entity(holder["id"])).entities.size(), 1U);
    EXPECT_EQ(history.stack.undo_count(), 2U);

    reg().get<s::PointLight>(entity(holder["id"])).lumens = 6.0F; // outside the step
    ok("edit.undo");
    EXPECT_FALSE(reg().valid(root));
    EXPECT_TRUE(!reg().all_of<s::Children>(entity(holder["id"])) ||
                reg().get<s::Children>(entity(holder["id"])).entities.empty())
        << "the parent no longer lists the model";
    EXPECT_FLOAT_EQ(reg().get<s::PointLight>(entity(holder["id"])).lumens, 6.0F)
        << "the parent is relinked, not rebuilt";
    ok("edit.redo");
    ASSERT_TRUE(reg().valid(root));
    EXPECT_EQ(reg().get<s::Parent>(root).entity, entity(holder["id"]));
    EXPECT_EQ(reg().get<s::Children>(entity(holder["id"])).entities.size(), 1U);
    std::filesystem::remove(std::filesystem::temp_directory_path() / "e1_spawn_test.glb");
}

TEST_F(EditHistoryCommands, ABatchMixingACreateAndAnUpdateIsOneStep) {
    const Json lamp = ok("scene.create", {{"name", "lamp"}, {"components", {{"point_light", {{"radius", 3}}}}}});
    ASSERT_EQ(history.stack.undo_count(), 1U);
    const Json commands = {
        {{"method", "scene.create"}, {"params", {{"name", "extra"}}}},
        {{"method", "scene.update"},
         {"params", {{"entity", lamp["id"]}, {"components", {{"point_light", {{"radius", 9}}}}}}}}};
    ok("scene.batch", {{"commands", commands}});
    EXPECT_EQ(history.stack.undo_count(), 2U);
    ok("edit.undo");
    EXPECT_FLOAT_EQ(reg().get<s::PointLight>(entity(lamp["id"])).radius, 3.0F);
    EXPECT_EQ(entity_count(), 1U);
}

TEST_F(EditHistoryCommands, DestroyUndoKeepsAReferenceToTheDestroyedEntityValid) {
    const Json a = ok("scene.create", {{"name", "a"}});
    const Json b = ok("scene.create", {{"name", "b"}});
    reg().emplace<s::Joint>(entity(b["id"])).target = entity(a["id"]);
    ok("scene.destroy", {{"entity", a["id"]}});
    ok("edit.undo");
    ASSERT_TRUE(reg().valid(entity(a["id"])));
    EXPECT_TRUE(reg().get<s::Joint>(entity(b["id"])).target == entity(a["id"]));
}

TEST_F(EditHistoryCommands, ATerrainEditIsAStep) {
    const entt::entity terrain = reg().create();
    reg().emplace<s::Terrain>(terrain).regenerate = false;
    reg().emplace<s::Transform>(terrain);
    const auto synthesis_before = reg().get<s::Terrain>(terrain).params.synthesis;
    ASSERT_EQ(synthesis_before, engine::terrain::Synthesis::classic);
    ok("terrain.set", {{"fields", {{"synthesis", "vista"}, {"relief", 2800}}}});
    EXPECT_EQ(reg().get<s::Terrain>(terrain).params.synthesis, engine::terrain::Synthesis::vista);
    EXPECT_EQ(ok("edit.history")["undo"][0], "Edit Terrain");
    ok("edit.undo");
    EXPECT_EQ(reg().get<s::Terrain>(terrain).params.synthesis, synthesis_before)
        << "the terrain is back to what it was";
    ok("edit.redo");
    EXPECT_EQ(reg().get<s::Terrain>(terrain).params.synthesis, engine::terrain::Synthesis::vista);
}

TEST_F(EditHistoryCommands, ASaveMarksTheHistoryClean) {
    services.save_scene = [](const std::filesystem::path&) -> std::expected<void, engine::core::Error> {
        return {};
    };
    services.project_root = [] { return std::filesystem::temp_directory_path(); };
    register_commands();
    history.begin_frame(&scene, true, false);
    ok("scene.create", {{"name", "x"}});
    EXPECT_FALSE(history.is_clean());
    ok("scene.save", {{"path", "e1_clean_test_scene.json"}});
    EXPECT_TRUE(history.is_clean());
}

TEST_F(EditHistoryCommands, ARefusedSaveLeavesTheHistoryDirty) {
    services.save_scene = [](const std::filesystem::path&) -> std::expected<void, engine::core::Error> {
        return std::unexpected(engine::core::Error{"disk full"});
    };
    services.project_root = [] { return std::filesystem::temp_directory_path(); };
    register_commands();
    history.begin_frame(&scene, true, false);
    ok("scene.create", {{"name", "x"}});
    err("scene.save", {{"path", "e1_dirty_test_scene.json"}}, code::failed);
    EXPECT_FALSE(history.is_clean());
}

} // namespace
