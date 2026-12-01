// follow_rig / follow_rig_input through the component codec (G15.2): round
// trip, targets by name (resolved later when the name appears) or id, the
// read-only fields scene files leave out, validation.

#include <entt/entity/registry.hpp>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "engine/scene/component_json.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/follow_rig.hpp"
#include "support/expect_ok.hpp"

namespace quat::test {
namespace {

namespace s = engine::scene;
using nlohmann::json;

TEST(FollowRigCodec, RoundTripsAndResolvesTheTargetByName) {
    entt::registry r;
    const entt::entity cam = r.create();
    r.emplace<s::Transform>(cam);
    // The target does not exist yet (a scene file may list it later).
    ASSERT_OK(s::apply_component(r, cam, "follow_rig",
                                 {{"target", "Player"}, {"pivot_offset", {0, 1.6, 0}}, {"shoulder_offset", -0.5},
                                  {"distance", 4}, {"look_ahead_s", 0.3}, {"collision_radius", 0.3}},
                                 true));
    ASSERT_OK(s::apply_component(r, cam, "follow_rig_input", {{"orbit", "look_x"}, {"invert_pitch", true}}, true));
    s::FollowRig& rig = r.get<s::FollowRig>(cam);
    EXPECT_EQ(rig.target, entt::entity{entt::null});
    EXPECT_EQ(rig.target_name, "Player");

    const entt::entity player = r.create();
    r.emplace<s::Name>(player, "Player");
    r.emplace<s::Transform>(player);
    EXPECT_EQ(s::follow_rig_target(r, rig), player) << "resolved once the name exists";

    const json runtime = s::encode_components(r, cam, {});
    EXPECT_EQ(runtime["follow_rig"]["target"], "Player");
    EXPECT_EQ(runtime["follow_rig"]["target_entity"], entt::to_integral(player));
    EXPECT_EQ(runtime["follow_rig_input"]["orbit"], "look_x");

    // Scene files keep the name and leave the runtime fields out.
    const json file = s::encode_components(r, cam, {.include_read_only = false});
    EXPECT_FALSE(file["follow_rig"].contains("target_entity"));
    EXPECT_FALSE(file["follow_rig"].contains("current"));

    const entt::entity copy = r.create();
    for (const auto& [name, value] : runtime.items()) {
        ASSERT_OK(s::apply_component(r, copy, name, value, true)) << name;
    }
    EXPECT_EQ(s::encode_components(r, copy, {.include_read_only = false}), file);
}

TEST(FollowRigCodec, TargetsByIdAndRejectsBadValues) {
    entt::registry r;
    const entt::entity cam = r.create();
    const entt::entity other = r.create();
    r.emplace<s::Name>(other, "Pet");
    ASSERT_OK(s::apply_component(r, cam, "follow_rig", {{"target", entt::to_integral(other)}}, true));
    EXPECT_EQ(r.get<s::FollowRig>(cam).target, other);
    EXPECT_EQ(r.get<s::FollowRig>(cam).target_name, "Pet") << "an id keeps the name for files";
    ASSERT_OK(s::apply_component(r, cam, "follow_rig", {{"target", nullptr}}, true));
    EXPECT_EQ(r.get<s::FollowRig>(cam).target, entt::entity{entt::null});

    const entt::entity e = r.create();
    EXPECT_ERR(s::apply_component(r, e, "follow_rig", {{"target", entt::to_integral(e)}}, true)) << "itself";
    EXPECT_ERR(s::apply_component(r, e, "follow_rig", {{"target", 999999}}, true));
    EXPECT_ERR(s::apply_component(r, e, "follow_rig", {{"target", ""}}, true));
    EXPECT_ERR(s::apply_component(r, e, "follow_rig", {{"pitch_deg", 120}}, true));
    EXPECT_ERR(s::apply_component(r, e, "follow_rig", {{"min_distance", 5}, {"max_distance", 2}}, true));
    EXPECT_ERR(s::apply_component(r, e, "follow_rig", {{"pivot_offset", {1, 2}}}, true));
    EXPECT_ERR(s::apply_component(r, e, "follow_rig", {{"zoom", 3}}, true)) << "unknown field";
    EXPECT_ERR(s::apply_component(r, e, "follow_rig_input", {{"zoom_step", 0.5}}, true));
    EXPECT_FALSE(r.all_of<s::FollowRig>(e)) << "a failed decode adds nothing";

    // Review #314: a target given by id whose name is not unique keeps the
    // id, so a saved scene reloads instead of failing on the ambiguous name.
    const entt::entity enemy_a = r.create();
    r.emplace<s::Name>(enemy_a, "Enemy");
    const entt::entity enemy_b = r.create();
    r.emplace<s::Name>(enemy_b, "Enemy");
    const entt::entity rig_e = r.create();
    ASSERT_OK(s::apply_component(r, rig_e, "follow_rig", {{"target", entt::to_integral(enemy_b)}}, true));
    EXPECT_TRUE(r.get<s::FollowRig>(rig_e).target_name.empty());
    const json saved = s::encode_components(r, rig_e, {.include_read_only = false});
    EXPECT_EQ(saved["follow_rig"]["target"], entt::to_integral(enemy_b));
    const entt::entity reloaded = r.create();
    ASSERT_OK(s::apply_component(r, reloaded, "follow_rig", saved["follow_rig"], true));
    EXPECT_EQ(r.get<s::FollowRig>(reloaded).target, enemy_b);
    // A name that became ambiguous after assignment falls back to the id too.
    ASSERT_OK(s::apply_component(r, cam, "follow_rig", {{"target", entt::to_integral(other)}}, true));
    ASSERT_EQ(r.get<s::FollowRig>(cam).target_name, "Pet");
    const entt::entity pet2 = r.create();
    r.emplace<s::Name>(pet2, "Pet");
    EXPECT_EQ(s::encode_components(r, cam, {.include_read_only = false})["follow_rig"]["target"],
              entt::to_integral(other));
    r.destroy(pet2);

    // Two entities with the name: refused, use an id.
    const entt::entity twin = r.create();
    r.emplace<s::Name>(twin, "Pet");
    EXPECT_ERR(s::apply_component(r, e, "follow_rig", {{"target", "Pet"}}, true));
}

} // namespace
} // namespace quat::test
