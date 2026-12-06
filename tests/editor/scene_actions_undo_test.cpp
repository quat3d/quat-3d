// E1.2: the editor's structural actions (create, delete, duplicate,
// re-parent) become undo steps and undo / redo restore the hierarchy.

#ifdef ENGINE_EDITOR

#include <entt/entity/registry.hpp>
#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "editor/shell/scene_actions.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/edit_history.hpp"
#include "engine/scene/scene.hpp"

namespace {

namespace s = engine::scene;
namespace sh = engine::editor::shell;

struct Fixture {
    s::Scene       scene;
    s::EditHistory undo;
    Fixture() { undo.begin_frame(&scene, true, false); }
    [[nodiscard]] entt::registry& reg() { return scene.registry(); }
};

TEST(SceneActionsUndo, CreateUndoesAndRedoes) {
    Fixture f;
    const sh::CreateKind& kind = sh::create_kinds().front();
    const entt::entity made =
        sh::create_entity_of(f.scene, kind, entt::null, glm::vec3(1.0F, 2.0F, 3.0F), &f.undo);
    ASSERT_TRUE(made != entt::null);
    EXPECT_EQ(f.undo.stack.undo_count(), 1U);
    ASSERT_TRUE(f.undo.undo(f.scene).has_value());
    EXPECT_FALSE(f.reg().valid(made));
    ASSERT_TRUE(f.undo.redo(f.scene).has_value());
    EXPECT_TRUE(f.reg().valid(made));
}

TEST(SceneActionsUndo, DeleteUndoesWithTheSubtree) {
    Fixture f;
    const entt::entity root = f.scene.create_entity("root");
    const entt::entity kid = f.scene.create_entity("kid");
    f.scene.set_parent(kid, root);
    entt::entity selected = root;
    sh::delete_entity_tree(f.scene, root, selected, &f.undo);
    EXPECT_FALSE(f.reg().valid(root));
    EXPECT_FALSE(f.reg().valid(kid));
    ASSERT_TRUE(f.undo.undo(f.scene).has_value());
    ASSERT_TRUE(f.reg().valid(root));
    ASSERT_TRUE(f.reg().valid(kid));
    EXPECT_EQ(f.reg().get<s::Parent>(kid).entity, root);
    ASSERT_TRUE(f.undo.redo(f.scene).has_value());
    EXPECT_FALSE(f.reg().valid(root));
}

TEST(SceneActionsUndo, DuplicateUndoesAndRedoes) {
    Fixture f;
    const entt::entity src = f.scene.create_entity("src");
    const std::size_t before = f.reg().view<s::Transform>().size();
    const entt::entity copy = sh::duplicate_entity_of(f.scene, src, &f.undo);
    ASSERT_TRUE(copy != entt::null);
    EXPECT_EQ(f.reg().view<s::Transform>().size(), before + 1);
    ASSERT_TRUE(f.undo.undo(f.scene).has_value());
    EXPECT_EQ(f.reg().view<s::Transform>().size(), before);
    ASSERT_TRUE(f.undo.redo(f.scene).has_value());
    EXPECT_EQ(f.reg().view<s::Transform>().size(), before + 1);
}

// E8.4b4: the hierarchy's hide / disable toggles are undo steps and keep the
// Visibility component minimal.
TEST(SceneActionsUndo, HidingAnEntityIsAnUndoStep) {
    Fixture f;
    const entt::entity e = f.scene.create_entity("lamp");
    EXPECT_FALSE(f.reg().all_of<s::Visibility>(e));
    ASSERT_TRUE(sh::set_entity_visible(f.scene, e, false, &f.undo));
    ASSERT_TRUE(f.reg().all_of<s::Visibility>(e));
    EXPECT_FALSE(f.reg().get<s::Visibility>(e).visible);
    EXPECT_TRUE(f.reg().get<s::Visibility>(e).enabled);
    EXPECT_EQ(f.undo.undo_label(), "Hide lamp");
    ASSERT_TRUE(f.undo.undo(f.scene).has_value());
    EXPECT_FALSE(f.reg().all_of<s::Visibility>(f.reg().view<s::Name>().front())) << "back to the default";
    ASSERT_TRUE(f.undo.redo(f.scene).has_value());
    const entt::entity again = f.reg().view<s::Visibility>().front();
    EXPECT_FALSE(f.reg().get<s::Visibility>(again).visible);
}

TEST(SceneActionsUndo, ShowingTheLastFlagDropsTheComponent) {
    Fixture f;
    const entt::entity e = f.scene.create_entity("lamp");
    ASSERT_TRUE(sh::set_entity_enabled(f.scene, e, false, &f.undo));
    ASSERT_TRUE(sh::set_entity_visible(f.scene, e, false, &f.undo));
    ASSERT_TRUE(sh::set_entity_enabled(f.scene, e, true, &f.undo));
    ASSERT_TRUE(f.reg().all_of<s::Visibility>(e)) << "still hidden";
    ASSERT_TRUE(sh::set_entity_visible(f.scene, e, true, &f.undo));
    EXPECT_FALSE(f.reg().all_of<s::Visibility>(e)) << "both default again: no component";
}

TEST(SceneActionsUndo, AnUnchangedOrInvalidToggleChangesNothing) {
    Fixture f;
    const entt::entity e = f.scene.create_entity("lamp");
    EXPECT_FALSE(sh::set_entity_visible(f.scene, e, true, &f.undo)) << "already visible";
    EXPECT_FALSE(sh::set_entity_enabled(f.scene, entt::null, false, &f.undo));
    EXPECT_EQ(f.undo.stack.undo_count(), 0U);
    EXPECT_FALSE(f.reg().all_of<s::Visibility>(e));
}

TEST(SceneActionsUndo, ReparentKeepsParentAndChildrenConsistentThroughUndoAndRedo) {
    Fixture f;
    const entt::entity a = f.scene.create_entity("a");
    const entt::entity b = f.scene.create_entity("b");
    const entt::entity kid = f.scene.create_entity("kid");
    f.scene.set_parent(kid, a);
    ASSERT_EQ(sh::reparent_keep_world(f.scene, kid, b, &f.undo), sh::ReparentResult::done);
    EXPECT_EQ(f.reg().get<s::Parent>(kid).entity, b);
    EXPECT_EQ(f.undo.stack.undo_count(), 1U);

    ASSERT_TRUE(f.undo.undo(f.scene).has_value());
    ASSERT_TRUE(f.reg().all_of<s::Parent>(kid));
    EXPECT_EQ(f.reg().get<s::Parent>(kid).entity, a);
    ASSERT_EQ(f.reg().get<s::Children>(a).entities.size(), 1U);
    EXPECT_EQ(f.reg().get<s::Children>(a).entities[0], kid);
    const auto* bkids = f.reg().try_get<s::Children>(b);
    EXPECT_TRUE(bkids == nullptr || bkids->entities.empty());

    ASSERT_TRUE(f.undo.redo(f.scene).has_value());
    EXPECT_EQ(f.reg().get<s::Parent>(kid).entity, b);
    ASSERT_EQ(f.reg().get<s::Children>(b).entities.size(), 1U);
    const auto* akids = f.reg().try_get<s::Children>(a);
    EXPECT_TRUE(akids == nullptr || akids->entities.empty());
}

TEST(SceneActionsUndo, ARefusedReparentRecordsNothing) {
    Fixture f;
    const entt::entity a = f.scene.create_entity("a");
    const entt::entity kid = f.scene.create_entity("kid");
    f.scene.set_parent(kid, a);
    // Parenting a under its own child is a cycle: refused.
    EXPECT_EQ(sh::reparent_keep_world(f.scene, a, kid, &f.undo), sh::ReparentResult::refused);
    EXPECT_EQ(f.undo.stack.undo_count(), 0U);
}

TEST(SceneActionsUndo, DeleteUndoKeepsTheSiblingOrder) {
    Fixture f;
    const entt::entity root = f.scene.create_entity("root");
    const entt::entity a = f.scene.create_entity("a");
    const entt::entity b = f.scene.create_entity("b");
    const entt::entity c = f.scene.create_entity("c");
    f.scene.set_parent(a, root);
    f.scene.set_parent(b, root);
    f.scene.set_parent(c, root);
    entt::entity selected = entt::null;
    sh::delete_entity_tree(f.scene, b, selected, &f.undo);
    ASSERT_TRUE(f.undo.undo(f.scene).has_value());
    const auto& kids = f.reg().get<s::Children>(root).entities;
    ASSERT_EQ(kids.size(), 3U);
    EXPECT_TRUE(kids[0] == a && kids[1] == b && kids[2] == c);
}

TEST(SceneActionsUndo, APropertyEditStaysUndoableAfterAStructuralUndo) {
    Fixture f;
    const entt::entity lamp = f.scene.create_entity("lamp");
    f.reg().emplace<s::PointLight>(lamp).lumens = 100.0F;
    s::PendingPropertyEdit pending = f.undo.begin_property_edit(f.scene, lamp, true);
    f.reg().get<s::PointLight>(lamp).lumens = 200.0F;
    f.undo.end_property_edit(pending, 0);
    entt::entity selected = entt::null;
    sh::delete_entity_tree(f.scene, lamp, selected, &f.undo);
    ASSERT_TRUE(f.undo.undo(f.scene).has_value()); // the lamp is back under its id
    ASSERT_TRUE(f.undo.undo(f.scene).has_value()) << "the earlier property step still applies";
    EXPECT_FLOAT_EQ(f.reg().get<s::PointLight>(lamp).lumens, 100.0F);
}

TEST(SceneActionsUndo, DeletingAChildThenItsParentUndoesInOrder) {
    Fixture f;
    const entt::entity p = f.scene.create_entity("p");
    const entt::entity a = f.scene.create_entity("a");
    f.scene.set_parent(a, p);
    entt::entity selected = entt::null;
    sh::delete_entity_tree(f.scene, a, selected, &f.undo);
    sh::delete_entity_tree(f.scene, p, selected, &f.undo);
    ASSERT_FALSE(f.reg().valid(p));
    ASSERT_TRUE(f.undo.undo(f.scene).has_value()); // p is back, childless
    ASSERT_TRUE(f.reg().valid(p));
    EXPECT_FALSE(f.reg().valid(a));
    ASSERT_TRUE(f.undo.undo(f.scene).has_value()); // a is back under p
    ASSERT_TRUE(f.reg().valid(a));
    EXPECT_EQ(f.reg().get<s::Parent>(a).entity, p);
    ASSERT_EQ(f.reg().get<s::Children>(p).entities.size(), 1U);
}

TEST(SceneActionsUndo, ReparentUndoKeepsTheNewParentsOtherChildrenInOrder) {
    Fixture f;
    const entt::entity np = f.scene.create_entity("np");
    const entt::entity k1 = f.scene.create_entity("k1");
    const entt::entity k2 = f.scene.create_entity("k2");
    const entt::entity mover = f.scene.create_entity("mover");
    f.scene.set_parent(k1, np);
    f.scene.set_parent(k2, np);
    ASSERT_EQ(sh::reparent_keep_world(f.scene, mover, np, &f.undo), sh::ReparentResult::done);
    ASSERT_EQ(f.reg().get<s::Children>(np).entities.size(), 3U);
    ASSERT_TRUE(f.undo.undo(f.scene).has_value());
    const auto& kids = f.reg().get<s::Children>(np).entities;
    ASSERT_EQ(kids.size(), 2U);
    EXPECT_TRUE(kids[0] == k1 && kids[1] == k2);
    ASSERT_TRUE(f.undo.redo(f.scene).has_value());
    const auto& again = f.reg().get<s::Children>(np).entities;
    ASSERT_EQ(again.size(), 3U);
    EXPECT_TRUE(again[0] == k1 && again[1] == k2 && again[2] == mover);
}

TEST(SceneActionsUndo, AVisibilityToggleUndoesWithoutTouchingOtherEntities) {
    Fixture f;
    const entt::entity e = f.scene.create_entity("e");
    const entt::entity lamp = f.scene.create_entity("lamp");
    f.reg().emplace<s::PointLight>(lamp).lumens = 1.0F;
    ASSERT_TRUE(sh::set_entity_visible(f.scene, e, false, &f.undo));
    f.reg().get<s::PointLight>(lamp).lumens = 9.0F; // an edit the history never saw
    ASSERT_TRUE(f.undo.undo(f.scene).has_value());
    EXPECT_TRUE(!f.reg().all_of<s::Visibility>(e) || f.reg().get<s::Visibility>(e).visible);
    EXPECT_FLOAT_EQ(f.reg().get<s::PointLight>(lamp).lumens, 9.0F);
}

} // namespace

#endif // ENGINE_EDITOR
