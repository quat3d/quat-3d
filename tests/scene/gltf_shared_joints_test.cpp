// Skins of one model that share joints (#315 review): exporters such as
// FBX2glTF emit one skin per mesh over the subset of the rig it uses, so a
// sleeve's root joint hangs under a body joint and a collar's joints have
// another skin's joint between them; and one skin may be bound by several
// mesh nodes. Every skin must see every joint at this tick's pose, whatever
// order the skins are visited in. Also: a model scaled to zero gets finite
// matrices, and skins outside a spawned model (files saved before #302)
// still pose from their stored hierarchy.

#include <cmath>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include "gltf_test_model.hpp"

namespace {

namespace m = quat::test::gltf_model;
namespace s = engine::scene;
using m::json;
using m::quat_json;

// Spec positions of the mesh skinned by `joints` / `inverse_binds`.
std::vector<glm::vec3> spec_skin(const m::Built& b, const std::vector<int>& joints,
                                 const std::vector<glm::mat4>& inverse_binds, const json& doc) {
    const std::vector<glm::mat4> globals = m::node_globals(doc);
    std::vector<glm::vec3> out;
    for (std::size_t v = 0; v < b.positions.size(); ++v) {
        out.push_back(m::spec_skin(b.positions[v], b.vjoints[v], b.weights[v], joints,
                                   inverse_binds, globals));
    }
    return out;
}

// A rig split across three skins (two joints each, so mesh 0's JOINTS_0 fit
// all of them): the body skins hips and spine; the sleeve's root joint is
// the spine (its parent, the hips, is the body's joint); the collar skins
// hips and head with the body's spine between them. The clip moves the
// armature, bends the hips and the spine.
m::ModelSpec split_rig() {
    m::ModelSpec c;
    c.nodes = json::array(
        {{{"name", "Body"}},
         {{"name", "Armature"}, {"scale", {0.5, 0.5, 0.5}}, {"children", {2}}},
         {{"name", "Hips"}, {"translation", {0, 1, 0}}, {"children", {3}}},
         {{"name", "Spine"}, {"translation", {0, 1, 0}}, {"children", {4, 5}}},
         {{"name", "Head"}, {"translation", {0, 1, 0}}},
         {{"name", "LArm"}, {"translation", {1, 0, 0}}},
         {{"name", "Sleeve"}, {"translation", {7, 0, 0}}},
         {{"name", "Collar"}, {"rotation", quat_json(90, {0, 1, 0})}}});
    c.roots = {0, 1, 6, 7};
    c.joints = {2, 3};
    c.more_skins = {{6, {3, 5}}, {7, {2, 4}}};
    c.clips = {{"bend",
                {{1, "translation", {json{0, 0, 0}, json{1, 0, 0}, json{2, 0, 0}}},
                 {2, "rotation", {quat_json(0, {0, 0, 1}), quat_json(40, {0, 0, 1}), quat_json(80, {0, 0, 1})}},
                 {3, "rotation", {quat_json(0, {1, 0, 0}), quat_json(-30, {1, 0, 0}), quat_json(-60, {1, 0, 0})}}}}};
    return c;
}

void check_split_rig(m::Assembled& a, const m::Built& b, const m::ModelSpec& spec, float tolerance) {
    const json doc = m::posed(b.doc, spec.clips[0], 1);
    m::expect_near(m::engine_skin(a, m::mesh_entity(a.scene, 0), 0),
                   spec_skin(b, spec.joints, b.inverse_binds, doc), tolerance);
    for (std::size_t k = 0; k < spec.more_skins.size(); ++k) {
        SCOPED_TRACE(k == 0 ? "sleeve" : "collar");
        m::expect_near(m::engine_skin(a, m::mesh_entity(a.scene, spec.more_skins[k].node), 0),
                       spec_skin(b, spec.more_skins[k].joints, b.more_inverse_binds[k], doc),
                       tolerance);
    }
}

TEST(GltfSharedJoints, SkinsOverOverlappingJointSubsetsPoseFromThisTick) {
    const m::ModelSpec spec = split_rig();
    const m::Built b = m::build(spec);
    m::Assembled a;
    ASSERT_NO_FATAL_FAILURE(m::assemble(b.text, a));
    m::tick(a.scene, 1.0F); // the first tick: no earlier pose to lag behind
    check_split_rig(a, b, spec, 2e-3F);
}

TEST(GltfSharedJoints, SkinOrderDoesNotChangeTheResult) {
    // The same model with the skins' pool order reversed: the body, which
    // owns the joints the others hang off, is visited last.
    const m::ModelSpec spec = split_rig();
    const m::Built b = m::build(spec);
    m::Assembled a;
    ASSERT_NO_FATAL_FAILURE(m::assemble(b.text, a));
    a.scene.registry().sort<s::SkinnedMesh>(
        [](entt::entity l, entt::entity r) { return l > r; });
    m::tick(a.scene, 1.0F);
    check_split_rig(a, b, spec, 2e-3F);
}

TEST(GltfSharedJoints, OneSkinBoundByTwoMeshesPosesBoth) {
    m::ModelSpec spec = m::character();
    // A second mesh node, offset (ignored for skinned meshes), using skin 0.
    spec.nodes.push_back({{"name", "BodyCopy"}, {"translation", {3, 0, 0}}});
    spec.roots.push_back(6);
    spec.more_skins = {{6, {}, true}};
    const m::Built b = m::build(spec);
    m::Assembled a;
    ASSERT_NO_FATAL_FAILURE(m::assemble(b.text, a));
    m::tick(a.scene, 1.0F);
    const std::vector<glm::vec3> want =
        spec_skin(b, spec.joints, b.inverse_binds, m::posed(b.doc, spec.clips[0], 1));
    m::expect_near(m::engine_skin(a, m::mesh_entity(a.scene, 0), 0), want, 2e-3F);
    m::expect_near(m::engine_skin(a, m::mesh_entity(a.scene, 6), 0), want, 2e-3F);
}

TEST(GltfSharedJoints, ZeroScaleModelGetsFiniteMatricesAndRecovers) {
    const m::ModelSpec spec = m::character();
    const m::Built b = m::build(spec);
    m::Assembled a;
    ASSERT_NO_FATAL_FAILURE(m::assemble(b.text, a));
    auto& r = a.scene.registry();
    const entt::entity root = a.roots[0];
    // Foot placement on: a degenerate frame must not reach its smoothing state.
    r.emplace<s::FootIK>(root).enabled = true;
    r.get<s::Transform>(root).local = glm::scale(glm::mat4(1.0F), glm::vec3(0.0F));
    m::tick(a.scene, 1.0F); // a pop-in starting at scale 0
    const entt::entity body = m::mesh_entity(a.scene, 0);
    for (const glm::mat4& jm : r.get<s::SkinnedMesh>(body).joint_matrices) {
        for (int c = 0; c < 4; ++c) {
            for (int k = 0; k < 4; ++k) EXPECT_TRUE(std::isfinite(jm[c][k]));
        }
    }
    r.get<s::Transform>(root).local = glm::mat4(1.0F);
    m::tick(a.scene, 0.0F); // the same time at full scale
    m::expect_near(m::engine_skin(a, body, 0),
                   spec_skin(b, spec.joints, b.inverse_binds, m::posed(b.doc, spec.clips[0], 1)),
                   2e-3F);
}

TEST(GltfSharedJoints, SkinOutsideASpawnedModelUsesItsStoredHierarchy) {
    // The layout of scene files saved before #302: no ModelNode anywhere and
    // the Animator on the skinned primitive. The skin cannot bind to entities
    // and poses from the hierarchy stored in its skeleton.
    const m::ModelSpec spec = m::character();
    const m::Built b = m::build(spec);
    m::Assembled a;
    ASSERT_NO_FATAL_FAILURE(m::assemble(b.text, a));
    auto& r = a.scene.registry();
    const entt::entity body = m::mesh_entity(a.scene, 0);
    const s::Animator anim = r.get<s::Animator>(a.roots[0]);
    r.remove<s::Animator>(a.roots[0]);
    r.clear<s::ModelNode>();
    r.emplace<s::Animator>(body, anim);
    m::tick(a.scene, 1.0F);
    m::expect_near(m::engine_skin(a, body, 0),
                   spec_skin(b, spec.joints, b.inverse_binds, m::posed(b.doc, spec.clips[0], 1)),
                   2e-3F);
}

} // namespace
