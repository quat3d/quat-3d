// Skinning follows the glTF 2.0 spec for any joint hierarchy (#301): joint
// matrix = global(joint) * inverse_bind, where global() includes every
// ancestor of the joint (armature scale and rotation, non-joint nodes between
// joints, separate parents per root joint), and the skinned mesh node's own
// transform is ignored. A skin with no clips is posed in its bind pose.
//
// Each case assembles a synthetic glTF with the loader (no GPU), runs the
// transform and animation systems, and compares the skinned positions the
// skinning pass would compute against a CPU reference built from the node
// JSON alone.

#include <cmath>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "gltf_test_model.hpp"

namespace {

namespace m = quat::test::gltf_model;
using m::json;

// Quaternion [x, y, z, w] for `deg` degrees about `axis`.
json quat_json(float deg, glm::vec3 axis) {
    const glm::quat q = glm::angleAxis(glm::radians(deg), glm::normalize(axis));
    return {q.x, q.y, q.z, q.w};
}

struct SkinCase {
    json             nodes;         // node 0 instances mesh 0 with skin 0
    std::vector<int> scene_roots;
    std::vector<int> joints;        // the skin's joint nodes
    glm::mat4        bind_shape{1.0F}; // bind-shape -> scene, baked into the inverse binds
    int              joint_type = 5121;
    // Optional rotation clip on one node: keys at t = 0, 1, 2.
    int              animated_node = -1;
    std::vector<json> rotations;
};

struct Built {
    std::string            text;
    json                   doc;
    std::vector<glm::vec3> positions;
    std::vector<glm::uvec4> vjoints;
    std::vector<glm::vec4> weights;
    std::vector<glm::mat4> inverse_binds;
};

Built build(const SkinCase& c) {
    m::Builder b;
    b.doc["nodes"] = c.nodes;
    b.doc["nodes"][0]["mesh"] = 0;
    b.doc["nodes"][0]["skin"] = 0;
    b.doc["scene"] = 0;
    b.doc["scenes"] = json::array({{{"nodes", c.scene_roots}}});

    Built out;
    const auto last = static_cast<unsigned>(c.joints.size() - 1);
    out.positions = {{0.0F, 0.0F, 0.0F}, {1.0F, 0.0F, 0.5F}, {0.0F, 1.0F, -0.5F}};
    out.vjoints = {{0U, 0U, 0U, 0U}, {0U, last, 0U, 0U}, {last, 0U, 0U, 0U}};
    out.weights = {{1, 0, 0, 0}, {0.5F, 0.5F, 0, 0}, {1, 0, 0, 0}};
    const std::vector<glm::mat4> bind = m::node_globals(b.doc);
    for (const int j : c.joints) {
        out.inverse_binds.push_back(glm::inverse(bind[static_cast<std::size_t>(j)]) * c.bind_shape);
    }
    const int pos = b.positions(out.positions);
    const int jnt = b.joints(out.vjoints, c.joint_type);
    const int wgt = b.vec4s(out.weights);
    const int ibm = b.mat4s(out.inverse_binds);
    b.doc["meshes"] = json::array(
        {{{"primitives",
           json::array({{{"attributes", {{"POSITION", pos}, {"JOINTS_0", jnt}, {"WEIGHTS_0", wgt}}}}})}}});
    b.doc["skins"] = json::array({{{"joints", c.joints}, {"inverseBindMatrices", ibm}}});
    if (c.animated_node >= 0) {
        const int in = b.scalars({0.0F, 1.0F, 2.0F});
        std::vector<float> q;
        for (const json& r : c.rotations) {
            for (int i = 0; i < 4; ++i) q.push_back(r[i].get<float>());
        }
        const int outq = b.floats(q, "VEC4", 4);
        b.doc["animations"] = json::array(
            {{{"name", "bend"},
              {"samplers", json::array({{{"input", in}, {"output", outq}}})},
              {"channels", json::array({{{"sampler", 0},
                                         {"target", {{"node", c.animated_node}, {"path", "rotation"}}}}})}}});
    }
    out.doc = b.doc;
    out.text = b.text();
    return out;
}

// Spec positions with `doc`'s nodes (posed or bind).
std::vector<glm::vec3> spec_positions(const Built& b, const SkinCase& c, const json& doc) {
    const std::vector<glm::mat4> globals = m::node_globals(doc);
    std::vector<glm::vec3> out;
    for (std::size_t v = 0; v < b.positions.size(); ++v) {
        out.push_back(m::spec_skin(b.positions[v], b.vjoints[v], b.weights[v], c.joints,
                                   b.inverse_binds, globals));
    }
    return out;
}

// Assembles `c`, ticks once by `dt`, and compares with the spec: at the bind
// pose (no clip) or with the animated node at its t = 1 key.
void check(const SkinCase& c, float dt, float tolerance) {
    const Built b = build(c);
    m::Assembled a;
    ASSERT_NO_FATAL_FAILURE(m::assemble(b.text, a));
    const entt::entity e = m::mesh_entity(a.scene, 0);
    ASSERT_TRUE(e != entt::null);
    ASSERT_TRUE(a.scene.registry().all_of<engine::scene::SkinnedMesh>(e));
    m::tick(a.scene, dt);
    ASSERT_FALSE(a.scene.registry().get<engine::scene::SkinnedMesh>(e).joint_matrices.empty())
        << "a skin must always get joint matrices";

    json posed = b.doc;
    if (c.animated_node >= 0) posed["nodes"][c.animated_node]["rotation"] = c.rotations[1];
    m::expect_near(m::engine_skin(a, e, 0), spec_positions(b, c, posed), tolerance);
}

// RobotExpressive's layout: an FBX-converted armature with scale 100 and -90°
// about X, and a skinned mesh node carrying scale 100 of its own.
SkinCase scaled_rotated_armature() {
    SkinCase c;
    c.nodes = json::array(
        {{{"name", "Hand"}, {"scale", {100, 100, 100}}, {"translation", {0.3, 0.2, 0.1}}},
         {{"name", "RobotArmature"}, {"rotation", quat_json(-90.0F, {1, 0, 0})},
          {"scale", {100, 100, 100}}, {"children", {0, 2}}},
         {{"name", "Root"}, {"translation", {0, 0, 0.01}}, {"children", {3}}},
         {{"name", "Bone"}, {"translation", {0, 0.005, 0}}, {"rotation", quat_json(30.0F, {0, 0, 1})}}});
    c.scene_roots = {1};
    c.joints = {2, 3};
    c.bind_shape = glm::translate(glm::mat4(1.0F), glm::vec3(0.0F, 1.0F, 0.0F));
    return c;
}

// A non-joint node (a socket with its own rotation and scale) between joints.
SkinCase non_joint_between_joints() {
    SkinCase c;
    c.nodes = json::array(
        {{{"name", "Body"}, {"translation", {4, 0, 0}}},
         {{"name", "Hip"}, {"translation", {0, 1, 0}}, {"children", {2}}},
         {{"name", "Socket"}, {"translation", {0.2, 0.5, 0}}, {"rotation", quat_json(45.0F, {0, 1, 0})},
          {"scale", {2, 2, 2}}, {"children", {3}}},
         {{"name", "Arm"}, {"translation", {0, 0.25, 0}}}});
    c.scene_roots = {0, 1};
    c.joints = {1, 3};
    return c;
}

// Two root joints under different non-joint parents.
SkinCase two_roots_two_parents() {
    SkinCase c;
    c.nodes = json::array(
        {{{"name", "Mesh"}},
         {{"name", "Left"}, {"translation", {2, 0, 0}}, {"rotation", quat_json(90.0F, {0, 1, 0})},
          {"children", {3}}},
         {{"name", "Right"}, {"translation", {-1, 1, 0}}, {"scale", {0.5, 0.5, 0.5}}, {"children", {4}}},
         {{"name", "RootA"}, {"translation", {0, 0.5, 0}}},
         {{"name", "RootB"}, {"translation", {0.5, 0, 0}}}});
    c.scene_roots = {0, 1, 2};
    c.joints = {3, 4};
    return c;
}

TEST(GltfSkinHierarchy, ScaledRotatedArmatureMatchesTheSpec) {
    check(scaled_rotated_armature(), 0.0F, 1e-4F);
}

TEST(GltfSkinHierarchy, ScaledRotatedArmatureAnimatesLikeTheSpec) {
    SkinCase c = scaled_rotated_armature();
    c.animated_node = 3;
    c.rotations = {quat_json(30.0F, {0, 0, 1}), quat_json(75.0F, {0, 0, 1}),
                   quat_json(120.0F, {0, 0, 1})};
    check(c, 1.0F, 2e-3F);
}

TEST(GltfSkinHierarchy, NonJointNodeBetweenJointsMatchesTheSpec) {
    check(non_joint_between_joints(), 0.0F, 1e-4F);
    SkinCase c = non_joint_between_joints();
    c.animated_node = 1;
    c.rotations = {quat_json(0.0F, {1, 0, 0}), quat_json(40.0F, {1, 0, 0}),
                   quat_json(80.0F, {1, 0, 0})};
    check(c, 1.0F, 2e-3F);
}

TEST(GltfSkinHierarchy, RootJointsUnderDifferentParentsMatchTheSpec) {
    check(two_roots_two_parents(), 0.0F, 1e-4F);
}

TEST(GltfSkinHierarchy, SkinWithoutClipsIsPosedInItsBindPose) {
    // The mesh node's transform must be ignored: the bind-shape vertices land
    // at bind_shape * p, wherever the mesh node is.
    SkinCase c = scaled_rotated_armature();
    c.bind_shape = glm::rotate(glm::mat4(1.0F), 0.5F, glm::vec3(0, 1, 0));
    const Built b = build(c);
    m::Assembled a;
    ASSERT_NO_FATAL_FAILURE(m::assemble(b.text, a));
    const entt::entity e = m::mesh_entity(a.scene, 0);
    ASSERT_TRUE(e != entt::null);
    EXPECT_FALSE(a.scene.registry().all_of<engine::scene::Animator>(e));
    m::tick(a.scene, 0.1F);
    std::vector<glm::vec3> want;
    for (const glm::vec3& p : b.positions) want.push_back(glm::vec3(c.bind_shape * glm::vec4(p, 1.0F)));
    m::expect_near(m::engine_skin(a, e, 0), want, 1e-4F);
}

TEST(GltfSkinHierarchy, MovingTheModelMovesTheSkin) {
    const SkinCase c = two_roots_two_parents();
    const Built b = build(c);
    m::Assembled a;
    ASSERT_NO_FATAL_FAILURE(m::assemble(b.text, a));
    const entt::entity e = m::mesh_entity(a.scene, 0);
    ASSERT_TRUE(e != entt::null);
    // Move every root entity of the model by the same offset.
    const glm::mat4 move = glm::translate(glm::mat4(1.0F), glm::vec3(10.0F, -2.0F, 3.0F));
    for (const entt::entity r : a.roots) {
        auto& t = a.scene.registry().get<engine::scene::Transform>(r);
        t.local = move * t.local;
    }
    m::tick(a.scene, 0.0F);
    std::vector<glm::vec3> want = spec_positions(b, c, b.doc);
    for (glm::vec3& p : want) p = glm::vec3(move * glm::vec4(p, 1.0F));
    m::expect_near(m::engine_skin(a, e, 0), want, 1e-4F);
}

} // namespace
