// E1.2: the scene's undo history — property edits of the selected entity,
// structural edits (create, delete) as scene snapshots, the per-frame rules
// (nothing recorded while playing, a foreign scene load clears the history,
// a Play / Stop swap does not) and the edit labels. No ImGui: the shell's
// frame scope only decides when to capture.

#include <array>
#include <string>

#include <entt/entity/registry.hpp>
#include <gtest/gtest.h>

#include "engine/scene/edit_history.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/scene.hpp"
#include "engine/scene/scene_changes.hpp"

namespace {

namespace s = engine::scene;

// One frame of editing: capture, `edit`, record.
template <class Edit>
void edit_frame(s::EditHistory& undo, s::Scene& scene, entt::entity e, std::uint64_t merge,
                Edit&& edit) {
    undo.begin_frame(&scene, /*recording=*/true, /*scene_swap_expected=*/false);
    s::PendingPropertyEdit pending = undo.begin_property_edit(scene, e, /*armed=*/true);
    edit();
    undo.end_property_edit(pending, merge);
}

TEST(EditHistory, APropertyEditUndoesAndRedoes) {
    s::Scene scene;
    s::EditHistory undo;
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

TEST(EditHistory, AFrameWithNoChangeRecordsNothing) {
    s::Scene scene;
    s::EditHistory undo;
    const entt::entity e = scene.create_entity("e");
    edit_frame(undo, scene, e, 5, [] {});
    EXPECT_FALSE(undo.can_undo());
    // And an unarmed frame never captures.
    undo.begin_frame(&scene, true, false);
    s::PendingPropertyEdit pending = undo.begin_property_edit(scene, e, /*armed=*/false);
    EXPECT_FALSE(pending.active);
}

TEST(EditHistory, ADragOnOneWidgetIsOneStep) {
    s::Scene scene;
    s::EditHistory undo;
    const entt::entity e = scene.create_entity("lamp");
    scene.registry().emplace<s::PointLight>(e).lumens = 100.0F;
    for (const float v : {200.0F, 300.0F, 400.0F}) {
        edit_frame(undo, scene, e, 77, [&] { scene.registry().get<s::PointLight>(e).lumens = v; });
    }
    EXPECT_EQ(undo.stack.undo_count(), 1U);
    ASSERT_TRUE(undo.undo(scene).has_value());
    EXPECT_FLOAT_EQ(scene.registry().get<s::PointLight>(e).lumens, 100.0F);
}

TEST(EditHistory, ASealStartsANewStep) {
    s::Scene scene;
    s::EditHistory undo;
    const entt::entity e = scene.create_entity("lamp");
    scene.registry().emplace<s::PointLight>(e).lumens = 100.0F;
    edit_frame(undo, scene, e, 77, [&] { scene.registry().get<s::PointLight>(e).lumens = 200.0F; });
    undo.seal(); // the mouse was released
    edit_frame(undo, scene, e, 77, [&] { scene.registry().get<s::PointLight>(e).lumens = 300.0F; });
    EXPECT_EQ(undo.stack.undo_count(), 2U);
}

TEST(EditHistory, NothingIsRecordedWhilePlaying) {
    s::Scene scene;
    s::EditHistory undo;
    const entt::entity e = scene.create_entity("lamp");
    scene.registry().emplace<s::PointLight>(e).lumens = 100.0F;
    undo.begin_frame(&scene, /*recording=*/false, false);
    s::PendingPropertyEdit pending = undo.begin_property_edit(scene, e, true);
    scene.registry().get<s::PointLight>(e).lumens = 5.0F;
    undo.end_property_edit(pending, 0);
    s::PendingSceneEdit structural = undo.begin_scene_edit(scene);
    EXPECT_FALSE(structural.active);
    EXPECT_FALSE(undo.can_undo());
    EXPECT_EQ(undo.stack.undo_count(), 0U);
}

TEST(EditHistory, AStructuralEditMakesTheFrameSkipItsPropertyEdit) {
    s::Scene scene;
    s::EditHistory undo;
    const entt::entity e = scene.create_entity("doomed");
    undo.begin_frame(&scene, true, false);
    s::PendingPropertyEdit property = undo.begin_property_edit(scene, e, true);
    s::PendingSceneEdit pending = undo.begin_scene_edit(scene);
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

TEST(EditHistory, ACommittedFalseStructuralEditRecordsNothing) {
    s::Scene scene;
    s::EditHistory undo;
    undo.begin_frame(&scene, true, false);
    s::PendingSceneEdit pending = undo.begin_scene_edit(scene);
    ASSERT_TRUE(pending.active);
    undo.end_scene_edit(pending, "Refused", /*commit=*/false);
    EXPECT_FALSE(undo.can_undo());
}

TEST(EditHistory, OurOwnUndoIsNotAForeignLoad) {
    s::Scene scene;
    s::EditHistory undo;
    undo.begin_frame(&scene, true, false);
    s::PendingSceneEdit pending = undo.begin_scene_edit(scene);
    const entt::entity made = scene.create_entity("made");
    undo.end_scene_edit(pending, "Create made");
    ASSERT_TRUE(undo.undo(scene).has_value()); // restore_scene counts as a load
    undo.begin_frame(&scene, true, false);
    EXPECT_TRUE(undo.can_redo()) << "the history survives the editor's own restore";
    EXPECT_FALSE(scene.registry().valid(made));
}

TEST(EditHistory, AForeignSceneLoadClearsTheHistory) {
    s::Scene scene;
    s::EditHistory undo;
    const entt::entity e = scene.create_entity("lamp");
    scene.registry().emplace<s::PointLight>(e).lumens = 100.0F;
    edit_frame(undo, scene, e, 0, [&] { scene.registry().get<s::PointLight>(e).lumens = 200.0F; });
    ASSERT_TRUE(undo.can_undo());
    // A scene.load over the remote endpoint replaces the scene.
    s::change_log(scene.registry())->scene_loaded();
    undo.begin_frame(&scene, true, /*scene_swap_expected=*/false);
    EXPECT_FALSE(undo.can_undo());
}

TEST(EditHistory, APlayStopSwapKeepsTheHistory) {
    s::Scene scene;
    s::EditHistory undo;
    const entt::entity e = scene.create_entity("lamp");
    scene.registry().emplace<s::PointLight>(e).lumens = 100.0F;
    edit_frame(undo, scene, e, 0, [&] { scene.registry().get<s::PointLight>(e).lumens = 200.0F; });
    s::change_log(scene.registry())->scene_loaded(); // Stop restored the scene
    undo.begin_frame(&scene, true, /*scene_swap_expected=*/true);
    EXPECT_TRUE(undo.can_undo());
}

TEST(EditHistory, ARenameUndoesWithoutTouchingTheComponents) {
    s::Scene scene;
    s::EditHistory undo;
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

TEST(EditHistory, ASceneLoadWhilePlayingKeepsTheHistory) {
    s::Scene scene;
    s::EditHistory undo;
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

TEST(EditHistory, ASubtreeEditPutsBackOnlyWhatItTouched) {
    s::Scene scene;
    s::EditHistory undo;
    entt::registry& r = scene.registry();
    const entt::entity parent = scene.create_entity("parent");
    const entt::entity lamp = scene.create_entity("lamp");
    r.emplace<s::PointLight>(lamp).lumens = 100.0F;
    undo.begin_frame(&scene, true, false);

    const std::array<entt::entity, 1> affected{parent};
    s::PendingSceneEdit pending = undo.begin_scene_edit(scene, affected);
    const entt::entity kid = scene.create_entity("kid");
    ASSERT_TRUE(scene.set_parent(kid, parent));
    undo.end_scene_edit(pending, "Create kid", true, /*editor_frame=*/false);

    r.get<s::PointLight>(lamp).lumens = 999.0F; // an edit the history never saw
    ASSERT_TRUE(undo.undo(scene).has_value());
    EXPECT_FALSE(r.valid(kid));
    EXPECT_TRUE(!r.all_of<s::Children>(parent) || r.get<s::Children>(parent).entities.empty());
    EXPECT_FLOAT_EQ(r.get<s::PointLight>(lamp).lumens, 999.0F) << "an untouched entity keeps its edit";
    ASSERT_TRUE(undo.redo(scene).has_value());
    ASSERT_TRUE(r.valid(kid));
    EXPECT_EQ(r.get<s::Parent>(kid).entity, parent);
    EXPECT_FLOAT_EQ(r.get<s::PointLight>(lamp).lumens, 999.0F);
}

TEST(EditHistory, ASubtreeDeleteComesBackWithItsIdsAndHierarchy) {
    s::Scene scene;
    s::EditHistory undo;
    entt::registry& r = scene.registry();
    const entt::entity root = scene.create_entity("root");
    const entt::entity a = scene.create_entity("a");
    const entt::entity b = scene.create_entity("b");
    scene.set_parent(a, root);
    scene.set_parent(b, root);
    r.emplace<s::PointLight>(b).lumens = 7.0F;
    undo.begin_frame(&scene, true, false);

    const std::array<entt::entity, 3> affected{root, a, b};
    s::PendingSceneEdit pending = undo.begin_scene_edit(scene, affected);
    r.destroy(a);
    r.destroy(root);
    r.destroy(b);
    undo.end_scene_edit(pending, "Delete root", true, false);
    ASSERT_TRUE(undo.undo(scene).has_value());
    ASSERT_TRUE(r.valid(root) && r.valid(a) && r.valid(b));
    ASSERT_EQ(r.get<s::Children>(root).entities.size(), 2U);
    EXPECT_EQ(r.get<s::Children>(root).entities[0], a);
    EXPECT_EQ(r.get<s::Children>(root).entities[1], b);
    EXPECT_FLOAT_EQ(r.get<s::PointLight>(b).lumens, 7.0F);
    ASSERT_TRUE(undo.redo(scene).has_value());
    EXPECT_FALSE(r.valid(root));
}

TEST(EditHistory, APropertyEditOfAnotherEntityStandsBesideAStructuralEdit) {
    s::Scene scene;
    s::EditHistory undo;
    entt::registry& r = scene.registry();
    const entt::entity lamp = scene.create_entity("lamp");
    r.emplace<s::PointLight>(lamp).lumens = 10.0F;
    const entt::entity other = scene.create_entity("other");
    undo.begin_frame(&scene, true, false);

    s::PendingPropertyEdit property = undo.begin_property_edit(scene, lamp, true);
    r.get<s::PointLight>(lamp).lumens = 20.0F;
    const std::array<entt::entity, 1> affected{other};
    s::PendingSceneEdit pending = undo.begin_scene_edit(scene, affected);
    r.destroy(other);
    undo.end_scene_edit(pending, "Delete other"); // an editor frame
    undo.end_property_edit(property, 0);
    EXPECT_EQ(undo.stack.undo_count(), 2U) << "the lamp edit is not dropped";

    // A property edit of an entity the structural edit touched is its own part.
    s::PendingPropertyEdit again = undo.begin_property_edit(scene, lamp, true);
    r.get<s::PointLight>(lamp).lumens = 30.0F;
    const std::array<entt::entity, 1> own{lamp};
    s::PendingSceneEdit pending2 = undo.begin_scene_edit(scene, own);
    r.get<s::Name>(lamp).value = "renamed";
    undo.end_scene_edit(pending2, "Touch lamp");
    undo.end_property_edit(again, 0);
    EXPECT_EQ(undo.stack.undo_count(), 3U);
}

TEST(EditHistory, TheCachedBeforeValuesFollowAnOutsideChange) {
    s::Scene scene;
    s::EditHistory undo;
    entt::registry& r = scene.registry();
    const entt::entity e = scene.create_entity("lamp");
    r.emplace<s::PointLight>(e).lumens = 1.0F;
    undo.begin_frame(&scene, true, false);
    edit_frame(undo, scene, e, 0, [&] { r.get<s::PointLight>(e).lumens = 2.0F; });
    // Something else (a script) changes it, and says so.
    r.get<s::PointLight>(e).lumens = 5.0F;
    s::mark_component_changed(r, e);
    edit_frame(undo, scene, e, 0, [&] { r.get<s::PointLight>(e).lumens = 6.0F; });
    ASSERT_TRUE(undo.undo(scene).has_value());
    EXPECT_FLOAT_EQ(r.get<s::PointLight>(e).lumens, 5.0F) << "the second step starts from the outside change";
}

TEST(EditHistory, DescribesWhatChanged) {
    s::Scene scene;
    const entt::entity e = scene.create_entity("lamp");
    scene.registry().emplace<s::PointLight>(e);
    const s::EntityValues base = s::capture_entity_values(scene, e);

    s::EntityValues renamed = base;
    renamed.name = "other";
    EXPECT_EQ(s::EditHistory::describe_edit(base, renamed), "Rename");

    scene.registry().get<s::Transform>(e).local[3][0] = 4.0F;
    EXPECT_EQ(s::EditHistory::describe_edit(base, s::capture_entity_values(scene, e)), "Transform");

    scene.registry().get<s::PointLight>(e).lumens = 1.0F;
    EXPECT_EQ(s::EditHistory::describe_edit(base, s::capture_entity_values(scene, e)),
              "Edit lamp") << "several components changed: the entity's name";
    EXPECT_EQ(s::EditHistory::describe_edit(base, base), "Edit");
}

} // namespace

