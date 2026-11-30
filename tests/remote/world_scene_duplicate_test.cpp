// scene.duplicate (issue #275): cloning an entity tree over remote control,
// through scene::duplicate_tree and the codecs' duplicate hooks.

#include <string>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include "engine/scene/scene_snapshot.hpp"
#include "remote/world_fixture.hpp"

namespace {

using quat::test::Json;
namespace code = engine::remote::rpc_code;
namespace s = engine::scene;

class SceneDuplicate : public quat::test::WorldCommands {
protected:
    void SetUp() override { register_commands(); }

    // crate (rigid body, at (1, 2, 3)) > lid > handle, and crate > label.
    entt::entity crate = entt::null;
    entt::entity lid = entt::null;
    entt::entity handle = entt::null;
    entt::entity label = entt::null;

    void build_tree() {
        crate = scene.create_entity("crate");
        lid = scene.create_entity("lid");
        handle = scene.create_entity("handle");
        label = scene.create_entity("label");
        ASSERT_TRUE(scene.set_parent(lid, crate));
        ASSERT_TRUE(scene.set_parent(handle, lid));
        ASSERT_TRUE(scene.set_parent(label, crate));
        reg().get<s::Transform>(crate).local = glm::translate(glm::mat4(1.0F), {1.0F, 2.0F, 3.0F});
        reg().get<s::Transform>(lid).local = glm::translate(glm::mat4(1.0F), {0.0F, 1.0F, 0.0F});
        reg().emplace<s::RigidBody>(crate).body = 17U; // as if play mode had created its body
        reg().emplace<s::PointLight>(handle);
    }

    [[nodiscard]] std::string name(entt::entity e) { return reg().get<s::Name>(e).value; }
    [[nodiscard]] entt::entity parent(entt::entity e) {
        const auto* p = reg().try_get<s::Parent>(e);
        return p != nullptr ? p->entity : entt::null;
    }
    [[nodiscard]] std::size_t child_count(entt::entity e) {
        const auto* c = reg().try_get<s::Children>(e);
        return c != nullptr ? c->entities.size() : 0;
    }
};

TEST_F(SceneDuplicate, CopiesTheHierarchyWithFreshBodies) {
    build_tree();
    const Json out = ok("scene.duplicate", {{"entity", "crate"}});
    ASSERT_TRUE(out["ids"].is_array());
    ASSERT_EQ(out["ids"].size(), 4U);
    EXPECT_EQ(out["id"], out["ids"][0]);
    EXPECT_EQ(out["name"], "crate copy");

    const entt::entity copy = entity(out["id"]);
    ASSERT_TRUE(reg().valid(copy));
    EXPECT_NE(copy, crate);
    EXPECT_TRUE(parent(copy) == entt::null) << "a sibling of the source (both roots)";
    // The tree: crate copy > lid > handle, crate copy > label (children keep
    // their names and order).
    ASSERT_EQ(child_count(copy), 2U);
    const entt::entity lid_copy = reg().get<s::Children>(copy).entities[0];
    const entt::entity label_copy = reg().get<s::Children>(copy).entities[1];
    EXPECT_EQ(name(lid_copy), "lid");
    EXPECT_EQ(name(label_copy), "label");
    ASSERT_EQ(child_count(lid_copy), 1U);
    const entt::entity handle_copy = reg().get<s::Children>(lid_copy).entities[0];
    EXPECT_EQ(name(handle_copy), "handle");
    EXPECT_TRUE(reg().all_of<s::PointLight>(handle_copy));
    EXPECT_NE(lid_copy, lid);
    EXPECT_NE(handle_copy, handle);

    // The rigid body is authored data on the copy, but its handle is fresh.
    ASSERT_TRUE(reg().all_of<s::RigidBody>(copy));
    EXPECT_EQ(reg().get<s::RigidBody>(copy).body, s::RigidBody{}.body);
    EXPECT_EQ(reg().get<s::RigidBody>(crate).body, 17U) << "the source is untouched";
    EXPECT_EQ(child_count(crate), 2U);

    // World transforms are current immediately.
    EXPECT_FLOAT_EQ(reg().get<s::Transform>(lid_copy).world[3].y, 3.0F);
}

TEST_F(SceneDuplicate, ParentNamePositionAndShallowCopies) {
    build_tree();
    const entt::entity shelf = scene.create_entity("shelf");
    reg().get<s::Transform>(shelf).local = glm::translate(glm::mat4(1.0F), {10.0F, 0.0F, 0.0F});

    // Under another parent, keeping its world placement.
    Json out = ok("scene.duplicate", {{"entity", "crate"}, {"parent", "shelf"}, {"name", "crate 2"}});
    entt::entity copy = entity(out["id"]);
    EXPECT_EQ(out["name"], "crate 2");
    EXPECT_EQ(parent(copy), shelf);
    EXPECT_FLOAT_EQ(reg().get<s::Transform>(copy).world[3].x, 1.0F);
    EXPECT_FLOAT_EQ(reg().get<s::Transform>(copy).local[3].x, -9.0F);

    // Moved to a world position; to the root with a null parent.
    out = ok("scene.duplicate", {{"entity", entt::to_integral(lid)}, {"parent", nullptr}, {"position", {5, 6, 7}}});
    copy = entity(out["id"]);
    EXPECT_TRUE(parent(copy) == entt::null);
    EXPECT_EQ(glm::vec3(reg().get<s::Transform>(copy).world[3]), glm::vec3(5.0F, 6.0F, 7.0F));
    EXPECT_EQ(out["ids"].size(), 2U) << "lid and handle";

    // recursive: false copies the entity alone.
    out = ok("scene.duplicate", {{"entity", "crate"}, {"recursive", false}});
    EXPECT_EQ(out["ids"].size(), 1U);
    EXPECT_EQ(child_count(entity(out["id"])), 0U);

    // Under a descendant of the source: the tree was read first, so the copy
    // does not contain itself.
    const std::size_t before = reg().view<s::Transform>().size();
    out = ok("scene.duplicate", {{"entity", entt::to_integral(lid)}, {"parent", entt::to_integral(handle)}});
    EXPECT_EQ(out["ids"].size(), 2U);
    EXPECT_EQ(reg().view<s::Transform>().size(), before + 2);
    EXPECT_EQ(parent(entity(out["id"])), handle);
}

TEST_F(SceneDuplicate, Errors) {
    build_tree();
    EXPECT_NE(err("scene.duplicate", Json::object(), code::invalid_params).find("entity"),
              std::string::npos);
    err("scene.duplicate", {{"entity", "nobody"}}, code::not_found);
    EXPECT_NE(err("scene.duplicate", {{"entity", "crate"}, {"parent", "nowhere"}}, code::not_found)
                  .find("parent"),
              std::string::npos);
    EXPECT_NE(err("scene.duplicate", {{"entity", "crate"}, {"position", {1, 2}}}, code::invalid_params)
                  .find("position"),
              std::string::npos);
    EXPECT_NE(err("scene.duplicate", {{"entity", "crate"}, {"recursive", "yes"}}, code::invalid_params)
                  .find("recursive"),
              std::string::npos);
    EXPECT_NE(err("scene.duplicate", {{"entity", "crate"}, {"deep", true}}, code::invalid_params)
                  .find("unknown field"),
              std::string::npos);
    EXPECT_EQ(child_count(crate), 2U) << "failed calls create nothing";
}

TEST_F(SceneDuplicate, RunsInsideBatchesWithBackReferences) {
    const Json out = ok("scene.batch",
                        {{"commands",
                          {{{"method", "scene.create"}, {"params", {{"name", "tree"}}}},
                           {{"method", "scene.create"}, {"params", {{"name", "leaf"}, {"parent", "@0"}}}},
                           {{"method", "scene.duplicate"}, {"params", {{"entity", "@0"}, {"position", {4, 0, 0}}}}},
                           {{"method", "scene.duplicate"}, {"params", {{"entity", "@2"}, {"name", "tree 3"}}}}}}});
    ASSERT_EQ(out["results"].size(), 4U);
    for (const Json& r : out["results"]) EXPECT_TRUE(r["ok"].get<bool>()) << r.dump();
    const entt::entity third = entity(out["results"][3]["result"]["id"]);
    EXPECT_EQ(name(third), "tree 3");
    EXPECT_FLOAT_EQ(reg().get<s::Transform>(third).world[3].x, 4.0F);
    EXPECT_EQ(child_count(third), 1U) << "the leaf came along twice";
}

TEST(DuplicateTree, BudgetAndInvalidSource) {
    s::Scene scene;
    const entt::entity root = scene.create_entity("root");
    for (int i = 0; i < 5; ++i) (void)scene.set_parent(scene.create_entity("kid"), root);
    EXPECT_TRUE(s::duplicate_tree(scene, entt::null, true, 10).empty());
    EXPECT_TRUE(s::duplicate_tree(scene, root, true, 0).empty());
    EXPECT_EQ(s::duplicate_tree(scene, root, true, 3).size(), 3U) << "stops at the budget";
    EXPECT_EQ(s::duplicate_tree(scene, root, true, 100).size(), 6U);
}

} // namespace
