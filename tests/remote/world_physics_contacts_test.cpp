// physics.contacts (issue #330) against a real physics world: the reply's
// row fields, a null entity for geometry no entity owns, oldest-first order,
// and the 256-row cap with `truncated` and `total`.

#include <cstdint>
#include <optional>
#include <string>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/physics/physics_world.hpp"
#include "remote/world_fixture.hpp"
#include "support/expect_ok.hpp"

namespace {

using quat::test::Json;
using engine::physics::Layer;
using engine::physics::Motion;
using engine::physics::PhysicsWorld;

constexpr float k_dt = 1.0F / 60.0F;

class PhysicsContacts : public quat::test::WorldCommands {
protected:
    std::optional<PhysicsWorld> physics;

    void SetUp() override {
        auto w = PhysicsWorld::create();
        ASSERT_OK(w);
        physics.emplace(std::move(*w));
        services.physics_world = [this]() -> const PhysicsWorld* { return physics ? &*physics : nullptr; };
        register_commands();
    }

    // A static slab, top face at y = 0.
    void add_slab(std::uint32_t owner) {
        PhysicsWorld::BodyParams p;
        p.shape = physics->create_box(glm::vec3(50.0F, 1.0F, 50.0F));
        p.position = glm::vec3(0.0F, -1.0F, 0.0F);
        p.motion = Motion::static_body;
        p.layer = Layer::static_body;
        p.owner = owner;
        (void)physics->add_body(p);
    }

    void add_box(const glm::vec3& pos, std::uint32_t owner) {
        PhysicsWorld::BodyParams p;
        p.shape = physics->create_box(glm::vec3(0.5F));
        p.position = pos;
        p.mass = 1.0F;
        p.owner = owner;
        (void)physics->add_body(p);
    }

    void step(int frames) {
        for (int i = 0; i < frames; ++i) physics->update(k_dt);
    }

    [[nodiscard]] std::uint32_t create(const std::string& name) {
        return entt::to_integral(scene.create_entity(name));
    }
};

TEST_F(PhysicsContacts, RowsCarryTheOtherSideOldestFirst) {
    const std::uint32_t box = create("box");
    const std::uint32_t crate = create("crate");
    add_slab(PhysicsWorld::no_owner); // world geometry: no entity
    add_box(glm::vec3(0.0F, 0.6F, 0.0F), box);
    step(30);
    add_box(glm::vec3(0.0F, 1.7F, 0.0F), crate); // lands on the box later
    step(30);

    const Json got = ok("physics.contacts", {{"entity", "box"}});
    EXPECT_EQ(got["entity"], box);
    EXPECT_EQ(got["total"], 2);
    EXPECT_FALSE(got.contains("truncated")) << got.dump();
    const Json& rows = got["contacts"];
    ASSERT_EQ(rows.size(), 2U) << got.dump();

    // Oldest first: the slab under it, then the crate on top.
    const Json& floor = rows[0];
    EXPECT_EQ(floor["kind"], "contact");
    EXPECT_TRUE(floor["entity"].is_null()) << "no entity owns the slab: " << floor.dump();
    EXPECT_FALSE(floor.contains("name"));
    EXPECT_LT(floor["normal"][1].get<double>(), -0.9) << "from the box towards the slab";
    EXPECT_NEAR(floor["point"][1].get<double>(), 0.0, 0.05) << floor.dump();
    EXPECT_FALSE(floor["sleeping"].get<bool>());

    const Json& top = rows[1];
    EXPECT_EQ(top["entity"], crate);
    EXPECT_EQ(top["name"], "crate");
    EXPECT_GT(top["normal"][1].get<double>(), 0.9) << "from the box up towards the crate";
    EXPECT_GT(floor["age_s"].get<double>(), top["age_s"].get<double>()) << got.dump();
    EXPECT_GT(top["age_s"].get<double>(), 0.0);
    EXPECT_LT(floor["age_s"].get<double>(), 1.01) << "at most the 60 frames stepped";

    // The crate sees the box; the slab's side has no entity to ask about.
    const Json of_crate = ok("physics.contacts", {{"entity", crate}});
    ASSERT_EQ(of_crate["contacts"].size(), 1U) << of_crate.dump();
    EXPECT_EQ(of_crate["contacts"][0]["entity"], box);
}

TEST_F(PhysicsContacts, AtMost256RowsWithTheTotal) {
    const std::uint32_t ground = create("ground");
    add_slab(ground);
    // 20 x 15 resting boxes, 2 m apart, no entity owns them.
    constexpr int k_side_x = 20;
    constexpr int k_side_z = 15;
    for (int x = 0; x < k_side_x; ++x) {
        for (int z = 0; z < k_side_z; ++z) {
            add_box(glm::vec3(-20.0F + 2.0F * static_cast<float>(x), 0.55F, -15.0F + 2.0F * static_cast<float>(z)),
                    PhysicsWorld::no_owner);
        }
    }
    step(20);
    const Json got = ok("physics.contacts", {{"entity", "ground"}});
    EXPECT_EQ(got["total"], k_side_x * k_side_z) << got["total"];
    EXPECT_EQ(got["truncated"], true);
    ASSERT_EQ(got["contacts"].size(), 256U);
    for (const Json& row : got["contacts"]) EXPECT_TRUE(row["entity"].is_null());
}

} // namespace
