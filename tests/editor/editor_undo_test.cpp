// E1.2: the editor's undo history — property edits of the selected entity,
// structural edits (create, delete) as scene snapshots, the per-frame rules
// (nothing recorded while playing, a foreign scene load clears the history,
// a Play / Stop swap does not) and the edit labels. No ImGui: the shell's
// frame scope only decides when to capture.

#ifdef ENGINE_EDITOR

#include <string>

#include <entt/entity/registry.hpp>
#include <gtest/gtest.h>

#include "editor/shell/editor_undo.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/scene.hpp"
#include "engine/scene/scene_changes.hpp"

namespace {

namespace s = engine::scene;
namespace sh = engine::editor::shell;

// One frame of editing: capture, `edit`, record.
template <class Edit>
void edit_frame(sh::EditorUndo& undo, s::Scene& scene, entt::entity e, std::uint64_t merge,
                Edit&& edit) {
    undo.begin_frame(&scene, /*recording=*/true, /*scene_swap_expected=*/false);
    sh::PendingPropertyEdit pending = undo.begin_property_edit(scene, e, /*armed=*/true);
    edit();
    undo.end_property_edit(pending, merge);
}

TEST(EditorUndo, APropertyEditUndoesAndRedoes) {
    s::Scene scene;
    sh::EditorUndo undo;
    const entt::entity e = scene.create_entity("lamp");
    scene.registry().emplace<s::PointLight>(e).lumens = 800.0F;
    undo.begin_frame(&scene, true, false);
    EXPECT_TRUE(undo.is_clean());

    edit_frame(undo, scene, e, 0, [&] { scene.registry().get<s::PointLight>(e).lumens = 1600.0F; });
    EXPECT_FALSE(undo.is_clean());
    EXPECT_EQ(undo.undo_label(), "Edit Point Light");
    ASSERT_TRUE(undo.undo(scene).has_value());
    EXPECT_FLOAT_EQ(scene.registry().get<s::PointLight>(e).lumens, 800.0F);
    EXPECT_TRUE(undo.is_clean());
    EXPECT_EQ(undo.redo_label(), "Edit Point Light");
    ASSERT_TRUE(undo.redo(scene).has_value());
    EXPECT_FLOAT_EQ(scene.registry().get<s::PointLight>(e).lumens, 1600.0F);
}

TEST(EditorUndo, AFrameWithNoChangeRecordsNothing) {
    s::Scene scene;
    sh::EditorUndo undo;
    const entt::entity e = scene.create_entity("e");
    edit_frame(undo, scene, e, 5, [] {});
    EXPECT_FALSE(undo.can_undo());
    // And an unarmed frame never captures.
    undo.begin_frame(&scene, true, false);
    sh::PendingPropertyEdit pending = undo.begin_property_edit(scene, e, /*armed=*/false);
    EXPECT_FALSE(pending.active);
}

TEST(EditorUndo, ADragOnOneWidgetIsOneStep) {
    s::Scene scene;
    sh::EditorUndo undo;
    const entt::entity e = scene.create_entity("lamp");
    scene.registry().emplace<s::PointLight>(e).lumens = 100.0F;
    for (const float v : {200.0F, 300.0F, 400.0F}) {
        edit_frame(undo, scene, e, 77, [&] { scene.registry().get<s::PointLight>(e).lumens = v; });
    }
    EXPECT_EQ(undo.stack.undo_count(), 1U);
    ASSERT_TRUE(undo.undo(scene).has_value());
    EXPECT_FLOAT_EQ(scene.registry().get<s::PointLight>(e).lumens, 100.0F);
}

TEST(EditorUndo, ASealStartsANewStep) {
    s::Scene scene;
    sh::EditorUndo undo;
    const entt::entity e = scene.create_entity("lamp");
    scene.registry().emplace<s::PointLight>(e).lumens = 100.0F;
    edit_frame(undo, scene, e, 77, [&] { scene.registry().get<s::PointLight>(e).lumens = 200.0F; });
    undo.seal(); // the mouse was released
    edit_frame(undo, scene, e, 77, [&] { scene.registry().get<s::PointLight>(e).lumens = 300.0F; });
    EXPECT_EQ(undo.stack.undo_count(), 2U);
}

TEST(EditorUndo, NothingIsRecordedWhilePlaying) {
    s::Scene scene;
    sh::EditorUndo undo;
    const entt::entity e = scene.create_entity("lamp");
    scene.registry().emplace<s::PointLight>(e).lumens = 100.0F;
    undo.begin_frame(&scene, /*recording=*/false, false);
    sh::PendingPropertyEdit pending = undo.begin_property_edit(scene, e, true);
    scene.registry().get<s::PointLight>(e).lumens = 5.0F;
    undo.end_property_edit(pending, 0);
    sh::PendingSceneEdit structural = undo.begin_scene_edit(scene);
    EXPECT_FALSE(structural.active);
    EXPECT_FALSE(undo.can_undo());
    EXPECT_EQ(undo.stack.undo_count(), 0U);
}

TEST(EditorUndo, AStructuralEditMakesTheFrameSkipItsPropertyEdit) {
    s::Scene scene;
    sh::EditorUndo undo;
    const entt::entity e = scene.create_entity("doomed");
    undo.begin_frame(&scene, true, false);
    sh::PendingPropertyEdit property = undo.begin_property_edit(scene, e, true);
    sh::PendingSceneEdit pending = undo.begin_scene_edit(scene);
    scene.registry().destroy(e);
    undo.end_scene_edit(pending, "Delete doomed");
    undo.end_property_edit(property, 0); // the entity is gone: no second step
    EXPECT_EQ(undo.stack.undo_count(), 1U);
    EXPECT_EQ(undo.undo_label(), "Delete doomed");

    ASSERT_TRUE(undo.undo(scene).has_value());
    ASSERT_TRUE(scene.registry().valid(e)) << "the same entity id is back";
    EXPECT_EQ(scene.registry().get<s::Name>(e).value, "doomed");
    ASSERT_TRUE(undo.redo(scene).has_value());
    EXPECT_FALSE(scene.registry().valid(e));
}

TEST(EditorUndo, ACommittedFalseStructuralEditRecordsNothing) {
    s::Scene scene;
    sh::EditorUndo undo;
    undo.begin_frame(&scene, true, false);
    sh::PendingSceneEdit pending = undo.begin_scene_edit(scene);
    ASSERT_TRUE(pending.active);
    undo.end_scene_edit(pending, "Refused", /*commit=*/false);
    EXPECT_FALSE(undo.can_undo());
}

TEST(EditorUndo, OurOwnUndoIsNotAForeignLoad) {
    s::Scene scene;
    sh::EditorUndo undo;
    undo.begin_frame(&scene, true, false);
    sh::PendingSceneEdit pending = undo.begin_scene_edit(scene);
    const entt::entity made = scene.create_entity("made");
    undo.end_scene_edit(pending, "Create made");
    ASSERT_TRUE(undo.undo(scene).has_value()); // restore_scene counts as a load
    undo.begin_frame(&scene, true, false);
    EXPECT_TRUE(undo.can_redo()) << "the history survives the editor's own restore";
    EXPECT_FALSE(scene.registry().valid(made));
}

TEST(EditorUndo, AForeignSceneLoadClearsTheHistory) {
    s::Scene scene;
    sh::EditorUndo undo;
    const entt::entity e = scene.create_entity("lamp");
    scene.registry().emplace<s::PointLight>(e).lumens = 100.0F;
    edit_frame(undo, scene, e, 0, [&] { scene.registry().get<s::PointLight>(e).lumens = 200.0F; });
    ASSERT_TRUE(undo.can_undo());
    // A scene.load over the remote endpoint replaces the scene.
    s::change_log(scene.registry())->scene_loaded();
    undo.begin_frame(&scene, true, /*scene_swap_expected=*/false);
    EXPECT_FALSE(undo.can_undo());
}

TEST(EditorUndo, APlayStopSwapKeepsTheHistory) {
    s::Scene scene;
    sh::EditorUndo undo;
    const entt::entity e = scene.create_entity("lamp");
    scene.registry().emplace<s::PointLight>(e).lumens = 100.0F;
    edit_frame(undo, scene, e, 0, [&] { scene.registry().get<s::PointLight>(e).lumens = 200.0F; });
    s::change_log(scene.registry())->scene_loaded(); // Stop restored the scene
    undo.begin_frame(&scene, true, /*scene_swap_expected=*/true);
    EXPECT_TRUE(undo.can_undo());
}

TEST(EditorUndo, ARenameUndoesWithoutTouchingTheComponents) {
    s::Scene scene;
    sh::EditorUndo undo;
    entt::registry& r = scene.registry();
    const entt::entity e = scene.create_entity("lamp");
    r.emplace<s::PointLight>(e).lumens = 640.0F;
    undo.begin_frame(&scene, true, false);
    r.get<s::Name>(e).value = "sun";
    undo.record_rename(scene, e, "lamp", "sun");
    EXPECT_EQ(undo.undo_label(), "Rename");
    ASSERT_TRUE(undo.undo(scene).has_value());
    EXPECT_EQ(r.get<s::Name>(e).value, "lamp");
    ASSERT_TRUE(r.all_of<s::PointLight>(e));
    EXPECT_FLOAT_EQ(r.get<s::PointLight>(e).lumens, 640.0F);
    ASSERT_TRUE(undo.redo(scene).has_value());
    EXPECT_EQ(r.get<s::Name>(e).value, "sun");
    EXPECT_TRUE(r.all_of<s::PointLight>(e));
}

TEST(EditorUndo, ASceneLoadWhilePlayingKeepsTheHistory) {
    s::Scene scene;
    sh::EditorUndo undo;
    const entt::entity e = scene.create_entity("lamp");
    scene.registry().emplace<s::PointLight>(e).lumens = 100.0F;
    edit_frame(undo, scene, e, 0, [&] { scene.registry().get<s::PointLight>(e).lumens = 200.0F; });
    ASSERT_TRUE(undo.can_undo());
    // Play: a gameplay scene load while playing, nothing recorded.
    undo.begin_frame(&scene, /*recording=*/false, /*scene_swap_expected=*/true);
    s::change_log(scene.registry())->scene_loaded();
    undo.begin_frame(&scene, false, false);
    // Stop puts the edit scene back (the same ids).
    s::change_log(scene.registry())->scene_loaded();
    undo.begin_frame(&scene, true, /*scene_swap_expected=*/true);
    EXPECT_TRUE(undo.stack.undo_count() == 1U);
}

TEST(EditorUndo, DescribesWhatChanged) {
    s::Scene scene;
    const entt::entity e = scene.create_entity("lamp");
    scene.registry().emplace<s::PointLight>(e);
    const s::EntityValues base = s::capture_entity_values(scene, e);

    s::EntityValues renamed = base;
    renamed.name = "other";
    EXPECT_EQ(sh::EditorUndo::describe_edit(base, renamed), "Rename");

    scene.registry().get<s::Transform>(e).local[3][0] = 4.0F;
    EXPECT_EQ(sh::EditorUndo::describe_edit(base, s::capture_entity_values(scene, e)), "Transform");

    scene.registry().get<s::PointLight>(e).lumens = 1.0F;
    EXPECT_EQ(sh::EditorUndo::describe_edit(base, s::capture_entity_values(scene, e)),
              "Edit lamp") << "several components changed: the entity's name";
    EXPECT_EQ(sh::EditorUndo::describe_edit(base, base), "Edit");
}

} // namespace

#endif // ENGINE_EDITOR
