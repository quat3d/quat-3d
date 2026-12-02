// animation.pose (issue #333): joint transforms of a posed skeleton, in world
// space and relative to the parent joint, found through the model's root.

#include <cstdint>
#include <string>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include "engine/animation/skeleton.hpp"
#include "engine/asset/asset_manager.hpp"
#include "engine/scene/animation_system.hpp"
#include "remote/world_fixture.hpp"

namespace {

using quat::test::Json;
namespace code = engine::remote::rpc_code;
namespace s = engine::scene;
namespace anim = engine::animation;

// Hips -> left leg (up, knee, foot).
[[nodiscard]] anim::SkeletonAsset leg_rig() {
    anim::SkeletonAsset skel;
    const auto add = [&](const char* name, int parent, glm::vec3 t) {
        anim::Joint j;
        j.name = name;
        j.parent = parent;
        j.node = static_cast<int>(skel.joints.size());
        j.translation = t;
        skel.joints.push_back(j);
    };
    add("Hips", -1, {0.0F, 1.0F, 0.0F});
    add("LeftUpLeg", 0, {0.1F, 0.0F, 0.0F});
    add("LeftLeg", 1, {0.0F, -0.45F, 0.08F});
    add("LeftFoot", 2, {0.0F, -0.45F, -0.08F});
    const std::vector<glm::mat4> bind = anim::compute_bind_world(skel);
    for (std::size_t i = 0; i < skel.joints.size(); ++i) {
        skel.joints[i].inverse_bind = glm::inverse(bind[i]);
    }
    return skel;
}

class AnimationPose : public quat::test::WorldCommands {
protected:
    engine::asset::AssetManager assets;
    entt::entity                model = entt::null;
    entt::entity                skin = entt::null;

    void SetUp() override {
        register_commands();
        model = scene.create_entity("hero");
        reg().get<s::Transform>(model).local = glm::translate(glm::mat4(1.0F), glm::vec3(5.0F, 0.0F, 0.0F));
        skin = scene.create_entity("hero_mesh");
        ASSERT_TRUE(scene.set_parent(skin, model));
        reg().emplace<s::SkinnedMesh>(
            skin, assets.load<anim::SkeletonAsset>("leg_rig", [](const auto&) { return leg_rig(); }),
            std::vector<glm::mat4>{});
        reg().emplace<s::Animator>(skin); // no clip: the bind pose
    }

    static void expect_vec3(const Json& v, glm::vec3 want) {
        ASSERT_TRUE(v.is_array() && v.size() == 3) << v.dump();
        EXPECT_NEAR(v[0].get<float>(), want.x, 1e-4F) << v.dump();
        EXPECT_NEAR(v[1].get<float>(), want.y, 1e-4F) << v.dump();
        EXPECT_NEAR(v[2].get<float>(), want.z, 1e-4F) << v.dump();
    }
};

TEST_F(AnimationPose, ReportsUnposedSkinsBeforeTheFirstTick) {
    const Json r = ok("animation.pose", {{"entity", "hero"}});
    ASSERT_EQ(r["skins"].size(), 1U);
    EXPECT_EQ(r["skins"][0]["posed"], false);
    EXPECT_EQ(r["skins"][0]["joint_count"], 4);
    EXPECT_TRUE(r["skins"][0]["joints"].empty());
}

TEST_F(AnimationPose, WorldAndLocalJointTransforms) {
    s::animation_system(reg(), 1.0F / 60.0F);
    const Json world = ok("animation.pose", {{"entity", "hero"}});
    EXPECT_EQ(world["space"], "world");
    ASSERT_EQ(world["skins"].size(), 1U);
    const Json& sk = world["skins"][0];
    EXPECT_EQ(sk["name"], "hero_mesh");
    EXPECT_EQ(sk["posed"], true);
    ASSERT_EQ(sk["joints"].size(), 4U);
    EXPECT_EQ(sk["joints"][0]["name"], "Hips");
    EXPECT_EQ(sk["joints"][0]["parent"], -1);
    expect_vec3(sk["joints"][0]["position"], {5.0F, 1.0F, 0.0F});
    expect_vec3(sk["joints"][3]["position"], {5.1F, 0.1F, 0.0F});
    expect_vec3(sk["joints"][3]["scale"], {1.0F, 1.0F, 1.0F});
    EXPECT_NEAR(sk["joints"][3]["quaternion"][3].get<float>(), 1.0F, 1e-5F);

    const Json local = ok("animation.pose", {{"entity", static_cast<std::uint32_t>(skin)}, {"space", "local"},
                                             {"joints", {"LeftLeg", "Hips"}}});
    const Json& joints = local["skins"][0]["joints"];
    ASSERT_EQ(joints.size(), 2U); // skeleton order, not request order
    EXPECT_EQ(joints[0]["name"], "Hips");
    expect_vec3(joints[0]["position"], {0.0F, 1.0F, 0.0F}); // in the entity's frame
    EXPECT_EQ(joints[1]["name"], "LeftLeg");
    EXPECT_EQ(joints[1]["parent"], 1);
    expect_vec3(joints[1]["position"], {0.0F, -0.45F, 0.08F});
}

TEST_F(AnimationPose, PreciseErrors) {
    s::animation_system(reg(), 1.0F / 60.0F);
    const entt::entity rock = scene.create_entity("rock");
    (void)rock;
    std::string m = err("animation.pose", {{"entity", "rock"}}, code::invalid_params);
    EXPECT_NE(m.find("no skinned mesh"), std::string::npos) << m;
    m = err("animation.pose", {{"entity", "hero"}, {"joints", {"LeftHand"}}}, code::invalid_params);
    EXPECT_NE(m.find("joints[0]: no joint named 'LeftHand' (joints: Hips, LeftUpLeg"), std::string::npos) << m;
    m = err("animation.pose", {{"entity", "hero"}, {"space", "bone"}}, code::invalid_params);
    EXPECT_NE(m.find("space"), std::string::npos) << m;
    m = err("animation.pose", {{"entity", "hero"}, {"joints", Json::array()}}, code::invalid_params);
    EXPECT_NE(m.find("joints: expected a non-empty array"), std::string::npos) << m;
    m = err("animation.pose", {{"entity", "nobody"}}, code::not_found);
    EXPECT_NE(m.find("entity"), std::string::npos) << m;
}

} // namespace
