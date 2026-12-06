// E1: the undoable scene edits — a property edit of one entity (merging,
// adding and removing components) and a structural edit (the whole scene
// before and after, entity ids intact). CPU only.

#include <array>
#include <memory>
#include <string>

#include <entt/entity/registry.hpp>
#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/core/command_stack.hpp"
#include "engine/scene/component_json.hpp"
#include "engine/scene/component_registry.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/entity_edit.hpp"
#include "engine/scene/scene.hpp"
#include "engine/scene/scene_snapshot.hpp"

namespace {

namespace s = engine::scene;
namespace core = engine::core;

// Sets the light's lumens the way an inspector widget would: write the
// component, then record the edit with its before and after values.
void edit_lumens(s::Scene& scene, core::CommandStack& stack, entt::entity e, float lumens,
                 std::uint64_t target) {
    const s::EntityValues before = s::capture_entity_values(scene, e);
    scene.registry().get<s::PointLight>(e).lumens = lumens;
    const s::EntityValues after = s::capture_entity_values(scene, e);
    ASSERT_TRUE(stack.record(s::make_entity_edit(scene, e, "Set lumens", before, after, target))
                    .has_value());
}

TEST(EntityValues, CaptureAndRestoreRoundTrip) {
    s::Scene scene;
    const entt::entity e = scene.create_entity("lamp");
    scene.registry().emplace<s::PointLight>(e).lumens = 800.0F;
    const s::EntityValues original = s::capture_entity_values(scene, e);
    ASSERT_TRUE(original.exists);
    EXPECT_EQ(original.name, "lamp");
    EXPECT_TRUE(original.components.contains("point_light"));
    EXPECT_TRUE(original.components.contains("transform"));

    scene.registry().get<s::PointLight>(e).lumens = 5.0F;
    scene.registry().get<s::Name>(e).value = "other";
    scene.registry().remove<s::PointLight>(e);
    ASSERT_TRUE(s::restore_entity_values(scene, e, original).has_value());
    EXPECT_EQ(scene.registry().get<s::Name>(e).value, "lamp");
    ASSERT_TRUE(scene.registry().all_of<s::PointLight>(e));
    EXPECT_FLOAT_EQ(scene.registry().get<s::PointLight>(e).lumens, 800.0F);
    EXPECT_EQ(s::capture_entity_values(scene, e), original);
}

TEST(EntityValues, RestoreRemovesWhatTheValuesLack) {
    s::Scene scene;
    const entt::entity e = scene.create_entity("e");
    const s::EntityValues bare = s::capture_entity_values(scene, e);
    scene.registry().emplace<s::PointLight>(e);
    ASSERT_TRUE(s::restore_entity_values(scene, e, bare).has_value());
    EXPECT_FALSE(scene.registry().all_of<s::PointLight>(e));
}

TEST(EntityValues, AnInvalidEntityOrAMissingStateIsAnError) {
    s::Scene scene;
    const entt::entity e = scene.create_entity("e");
    const s::EntityValues values = s::capture_entity_values(scene, e);
    scene.registry().destroy(e);
    EXPECT_FALSE(s::restore_entity_values(scene, e, values).has_value());
    EXPECT_FALSE(s::capture_entity_values(scene, e).exists);
    EXPECT_FALSE(s::capture_entity_values(scene, entt::null).exists);
    const entt::entity live = scene.create_entity("live");
    EXPECT_FALSE(s::restore_entity_values(scene, live, s::EntityValues{}).has_value());
}

TEST(EntityEdit, UndoAndRedoAProperty) {
    s::Scene scene;
    core::CommandStack stack;
    const entt::entity e = scene.create_entity("lamp");
    scene.registry().emplace<s::PointLight>(e).lumens = 800.0F;

    edit_lumens(scene, stack, e, 1600.0F, 0);
    EXPECT_FLOAT_EQ(scene.registry().get<s::PointLight>(e).lumens, 1600.0F);
    ASSERT_TRUE(stack.undo().has_value());
    EXPECT_FLOAT_EQ(scene.registry().get<s::PointLight>(e).lumens, 800.0F);
    ASSERT_TRUE(stack.redo().has_value());
    EXPECT_FLOAT_EQ(scene.registry().get<s::PointLight>(e).lumens, 1600.0F);
}

TEST(EntityEdit, ADragIsOneStepAndRevertsToTheStart) {
    s::Scene scene;
    core::CommandStack stack;
    const entt::entity e = scene.create_entity("lamp");
    scene.registry().emplace<s::PointLight>(e).lumens = 100.0F;
    for (const float v : {200.0F, 300.0F, 400.0F, 500.0F}) edit_lumens(scene, stack, e, v, 42);
    EXPECT_EQ(stack.undo_count(), 1U);
    ASSERT_TRUE(stack.undo().has_value());
    EXPECT_FLOAT_EQ(scene.registry().get<s::PointLight>(e).lumens, 100.0F);
    ASSERT_TRUE(stack.redo().has_value());
    EXPECT_FLOAT_EQ(scene.registry().get<s::PointLight>(e).lumens, 500.0F);
}

TEST(EntityEdit, DifferentTargetsAndEntitiesDoNotMerge) {
    s::Scene scene;
    core::CommandStack stack;
    const entt::entity a = scene.create_entity("a");
    const entt::entity b = scene.create_entity("b");
    scene.registry().emplace<s::PointLight>(a);
    scene.registry().emplace<s::PointLight>(b);
    edit_lumens(scene, stack, a, 1.0F, 7);
    edit_lumens(scene, stack, a, 2.0F, 8);  // another widget
    edit_lumens(scene, stack, b, 3.0F, 8);  // another entity
    EXPECT_EQ(stack.undo_count(), 3U);
}

TEST(EntityEdit, AMergedDragKeepsEveryComponentItChanged) {
    s::Scene scene;
    core::CommandStack stack;
    const entt::entity e = scene.create_entity("lamp");
    scene.registry().emplace<s::PointLight>(e).lumens = 100.0F;
    // One run changes the light, then the name.
    {
        const s::EntityValues before = s::capture_entity_values(scene, e);
        scene.registry().get<s::PointLight>(e).lumens = 200.0F;
        ASSERT_TRUE(stack
                        .record(s::make_entity_edit(scene, e, "edit", before,
                                                    s::capture_entity_values(scene, e), 9))
                        .has_value());
    }
    {
        const s::EntityValues before = s::capture_entity_values(scene, e);
        scene.registry().get<s::Name>(e).value = "renamed";
        scene.registry().get<s::Transform>(e).local =
            glm::translate(glm::mat4(1.0F), glm::vec3(1.0F, 2.0F, 3.0F));
        ASSERT_TRUE(stack
                        .record(s::make_entity_edit(scene, e, "edit", before,
                                                    s::capture_entity_values(scene, e), 9))
                        .has_value());
    }
    EXPECT_EQ(stack.undo_count(), 1U);
    ASSERT_TRUE(stack.undo().has_value());
    EXPECT_EQ(scene.registry().get<s::Name>(e).value, "lamp");
    EXPECT_FLOAT_EQ(scene.registry().get<s::PointLight>(e).lumens, 100.0F);
    EXPECT_EQ(scene.registry().get<s::Transform>(e).local, glm::mat4(1.0F));
    ASSERT_TRUE(stack.redo().has_value());
    EXPECT_EQ(scene.registry().get<s::Name>(e).value, "renamed");
    EXPECT_FLOAT_EQ(scene.registry().get<s::PointLight>(e).lumens, 200.0F);
    EXPECT_EQ(glm::vec3(scene.registry().get<s::Transform>(e).local[3]), glm::vec3(1.0F, 2.0F, 3.0F));
}

TEST(EntityEdit, ANameOnlyEditKeepsEveryComponentThroughUndoAndRedo) {
    s::Scene scene;
    core::CommandStack stack;
    entt::registry& r = scene.registry();
    const entt::entity e = scene.create_entity("lamp");
    r.emplace<s::PointLight>(e).lumens = 321.0F;

    const s::EntityValues before = s::capture_entity_values(scene, e);
    r.get<s::Name>(e).value = "renamed";
    const s::EntityValues after = s::capture_entity_values(scene, e);
    ASSERT_TRUE(stack.record(s::make_entity_edit(scene, e, "Rename", before, after)).has_value());

    ASSERT_TRUE(stack.undo().has_value());
    EXPECT_EQ(r.get<s::Name>(e).value, "lamp");
    ASSERT_TRUE(r.all_of<s::PointLight>(e)) << "a rename must not strip the light";
    EXPECT_FLOAT_EQ(r.get<s::PointLight>(e).lumens, 321.0F);
    ASSERT_TRUE(stack.redo().has_value());
    EXPECT_EQ(r.get<s::Name>(e).value, "renamed");
    EXPECT_TRUE(r.all_of<s::PointLight>(e));
}

TEST(EntityEdit, AddingAndRemovingAComponentUndoes) {
    s::Scene scene;
    core::CommandStack stack;
    const entt::entity e = scene.create_entity("e");
    {
        const s::EntityValues before = s::capture_entity_values(scene, e);
        scene.registry().emplace<s::PointLight>(e).lumens = 321.0F;
        ASSERT_TRUE(stack
                        .record(s::make_entity_edit(scene, e, "Add point light", before,
                                                    s::capture_entity_values(scene, e)))
                        .has_value());
    }
    ASSERT_TRUE(stack.undo().has_value());
    EXPECT_FALSE(scene.registry().all_of<s::PointLight>(e));
    ASSERT_TRUE(stack.redo().has_value());
    ASSERT_TRUE(scene.registry().all_of<s::PointLight>(e));
    EXPECT_FLOAT_EQ(scene.registry().get<s::PointLight>(e).lumens, 321.0F);

    {
        const s::EntityValues before = s::capture_entity_values(scene, e);
        ASSERT_TRUE(s::remove_component(scene.registry(), e, "point_light"));
        ASSERT_TRUE(stack
                        .record(s::make_entity_edit(scene, e, "Remove point light", before,
                                                    s::capture_entity_values(scene, e)))
                        .has_value());
    }
    EXPECT_FALSE(scene.registry().all_of<s::PointLight>(e));
    ASSERT_TRUE(stack.undo().has_value());
    ASSERT_TRUE(scene.registry().all_of<s::PointLight>(e));
    EXPECT_FLOAT_EQ(scene.registry().get<s::PointLight>(e).lumens, 321.0F);
}

TEST(EntityEdit, UndoOfADeletedEntityFailsWithoutCrashing) {
    s::Scene scene;
    core::CommandStack stack;
    const entt::entity e = scene.create_entity("e");
    scene.registry().emplace<s::PointLight>(e);
    edit_lumens(scene, stack, e, 5.0F, 0);
    scene.registry().destroy(e);
    EXPECT_FALSE(stack.undo().has_value());
    EXPECT_EQ(stack.undo_count(), 1U) << "a failed undo leaves the stack where it was";
}

// ---- structural edits ----------------------------------------------------------------

TEST(SceneEdit, DeletingAnEntityTreeUndoesWithTheSameIds) {
    s::Scene scene;
    core::CommandStack stack;
    entt::registry& r = scene.registry();
    const entt::entity root = scene.create_entity("root");
    const entt::entity kid = scene.create_entity("kid");
    const entt::entity other = scene.create_entity("other");
    scene.set_parent(kid, root);
    r.emplace<s::PointLight>(kid).lumens = 250.0F;

    s::SceneSnapshot before = s::capture_scene(scene, s::SnapshotMode::exact);
    scene.set_parent(root, entt::null);
    r.destroy(kid);
    r.destroy(root);
    s::SceneSnapshot after = s::capture_scene(scene, s::SnapshotMode::exact);
    ASSERT_TRUE(stack.record(s::make_scene_edit(scene, "Delete root", std::move(before),
                                                std::move(after)))
                    .has_value());
    EXPECT_FALSE(r.valid(root));
    EXPECT_FALSE(r.valid(kid));

    ASSERT_TRUE(stack.undo().has_value());
    ASSERT_TRUE(r.valid(root));
    ASSERT_TRUE(r.valid(kid));
    EXPECT_EQ(r.get<s::Name>(kid).value, "kid");
    EXPECT_EQ(r.get<s::Parent>(kid).entity, root);
    ASSERT_EQ(r.get<s::Children>(root).entities.size(), 1U);
    EXPECT_EQ(r.get<s::Children>(root).entities[0], kid);
    EXPECT_FLOAT_EQ(r.get<s::PointLight>(kid).lumens, 250.0F);
    EXPECT_TRUE(r.valid(other));

    ASSERT_TRUE(stack.redo().has_value());
    EXPECT_FALSE(r.valid(root));
    EXPECT_FALSE(r.valid(kid));
    EXPECT_TRUE(r.valid(other));
}

TEST(SceneEdit, CreatingAnEntityUndoesAndRedoesWithTheSameId) {
    s::Scene scene;
    core::CommandStack stack;
    entt::registry& r = scene.registry();
    (void)scene.create_entity("existing");

    s::SceneSnapshot before = s::capture_scene(scene, s::SnapshotMode::exact);
    const entt::entity made = scene.create_entity("made");
    r.emplace<s::PointLight>(made);
    s::SceneSnapshot after = s::capture_scene(scene, s::SnapshotMode::exact);
    ASSERT_TRUE(stack.record(s::make_scene_edit(scene, "Create light", std::move(before),
                                                std::move(after)))
                    .has_value());

    ASSERT_TRUE(stack.undo().has_value());
    EXPECT_FALSE(r.valid(made));
    ASSERT_TRUE(stack.redo().has_value());
    ASSERT_TRUE(r.valid(made)) << "redo brings the entity back under its own id";
    EXPECT_EQ(r.get<s::Name>(made).value, "made");
    EXPECT_TRUE(r.all_of<s::PointLight>(made));
}

TEST(SceneEdit, CapturingEntitiesRestoresEveryComponentExactly) {
    s::Scene scene;
    entt::registry& r = scene.registry();
    const entt::entity parent = scene.create_entity("parent");
    const entt::entity e = scene.create_entity("subject");
    scene.set_parent(e, parent);
    r.emplace<s::PointLight>(e).lumens = 321.0F;
    r.emplace<s::Collider>(e, s::ColliderShape::sphere, glm::vec3(0.5F), glm::vec3(0.0F));
    r.emplace<s::RigidBody>(e, s::BodyMotion::dynamic, 3.0F);
    r.get<s::Transform>(e).local = glm::translate(glm::mat4(1.0F), glm::vec3(1.0F, 2.0F, 3.0F));
    const entt::entity other = scene.create_entity("other");
    const s::EntityValues before = s::capture_entity_values(scene, e);
    const s::EntityValues other_before = s::capture_entity_values(scene, other);

    const std::array<entt::entity, 2> touched{parent, e};
    const s::EntitySnapshot snap = s::capture_entities(scene, touched);
    EXPECT_EQ(snap.entities.size(), 2U);
    r.get<s::PointLight>(e).lumens = 1.0F; // changes after the capture
    r.destroy(e);
    r.get<s::Name>(other).value = "edited elsewhere";

    ASSERT_TRUE(s::restore_entities(scene, snap, touched).has_value());
    ASSERT_TRUE(r.valid(e)) << "the same id comes back";
    EXPECT_EQ(s::capture_entity_values(scene, e), before);
    EXPECT_EQ(r.get<s::Parent>(e).entity, parent);
    ASSERT_EQ(r.get<s::Children>(parent).entities.size(), 1U);
    EXPECT_EQ(r.get<s::Name>(other).value, "edited elsewhere") << "outside the set: untouched";
    EXPECT_NE(s::capture_entity_values(scene, other), other_before);
}

TEST(SceneEdit, EveryRegisteredCodecCanBeCapturedPerEntity) {
    const s::ComponentRegistry& components = s::component_registry();
    ASSERT_GT(components.size(), 0U);
    for (std::size_t i = 0; i < components.size(); ++i) {
        EXPECT_TRUE(static_cast<bool>(components.at(i).copy_entity))
            << components.at(i).name << " has no copy_entity: undoing a structural edit would drop it";
    }
}

TEST(SceneEdit, ARestoreFailsWhenTheIdentifierWasTakenInTheMeantime) {
    s::Scene scene;
    entt::registry& r = scene.registry();
    const entt::entity e = scene.create_entity("e");
    const std::array<entt::entity, 1> touched{e};
    const s::EntitySnapshot snap = s::capture_entities(scene, touched);
    r.destroy(e);
    const entt::entity squatter = scene.create_entity("squatter"); // reuses the freed slot
    ASSERT_TRUE(squatter != e);
    const auto result = s::restore_entities(scene, snap, touched);
    ASSERT_FALSE(result.has_value());
    EXPECT_NE(result.error().message.find("identifier"), std::string::npos);
    EXPECT_TRUE(r.valid(squatter)) << "what took the slot is left alone";
}

TEST(SceneEdit, LinkedEntitiesAreRelinkedInPlaceNotRebuilt) {
    s::Scene scene;
    entt::registry& r = scene.registry();
    const entt::entity parent = scene.create_entity("parent");
    r.emplace<s::PointLight>(parent).lumens = 10.0F;
    const std::array<entt::entity, 1> linked{parent};
    const s::EntitySnapshot before = s::capture_entities(scene, {}, linked);
    const entt::entity kid = scene.create_entity("kid");
    ASSERT_TRUE(scene.set_parent(kid, parent));
    r.get<s::PointLight>(parent).lumens = 77.0F; // not part of the edit: must survive

    // Only the child is destroyed; the parent is relinked.
    const std::array<entt::entity, 1> only_kid{kid};
    ASSERT_TRUE(s::restore_entities(scene, before, only_kid).has_value());
    EXPECT_FALSE(r.valid(kid));
    EXPECT_TRUE(!r.all_of<s::Children>(parent) || r.get<s::Children>(parent).entities.empty());
    EXPECT_FLOAT_EQ(r.get<s::PointLight>(parent).lumens, 77.0F);
}

TEST(SceneEdit, CapturingSkipsDeadAndRepeatedEntities) {
    s::Scene scene;
    const entt::entity a = scene.create_entity("a");
    const entt::entity gone = scene.create_entity("gone");
    scene.registry().destroy(gone);
    const std::array<entt::entity, 4> list{a, gone, a, entt::entity{entt::null}};
    const s::EntitySnapshot snap = s::capture_entities(scene, list);
    EXPECT_EQ(snap.entities.size(), 1U);
}

TEST(SceneEdit, TheEntryReportsABudgetSizeThatGrowsWithTheScene) {
    s::Scene small;
    s::Scene big;
    (void)small.create_entity("a");
    for (int i = 0; i < 200; ++i) (void)big.create_entity("e" + std::to_string(i));
    auto cmd = [](s::Scene& scene) {
        s::SceneSnapshot a = s::capture_scene(scene, s::SnapshotMode::exact);
        s::SceneSnapshot b = s::capture_scene(scene, s::SnapshotMode::exact);
        return s::make_scene_edit(scene, "x", std::move(a), std::move(b));
    };
    EXPECT_GT(cmd(big)->bytes(), cmd(small)->bytes() + 100U * 512U);
}

} // namespace
