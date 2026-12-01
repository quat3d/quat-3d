// Node (TRS) animation (#302): channels that target non-joint nodes animate
// those entities, bones carry whatever hangs off them, and one Animator on
// the model root drives every skin and node of the model in sync. Positions
// are compared with a CPU reference computed from the node JSON per glTF 2.0.

#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "gltf_test_model.hpp"

namespace {

namespace m = quat::test::gltf_model;
namespace s = engine::scene;
using m::json;

json quat_json(float deg, glm::vec3 axis) {
    const glm::quat q = glm::angleAxis(glm::radians(deg), glm::normalize(axis));
    return {q.x, q.y, q.z, q.w};
}

// One channel: values at t = 0, 1, 2 (vec3 for translation / scale, quat
// [x, y, z, w] for rotation).
struct Channel {
    int               node = 0;
    std::string       path;
    std::vector<json> keys;
};

struct Clip {
    std::string          name;
    std::vector<Channel> channels;
};

// A model: `nodes` (node 0 is skinned by `joints` when that is not empty),
// `roots`, and clips.
struct ModelSpec {
    json              nodes;
    std::vector<int>  roots;
    std::vector<int>  joints;
    std::vector<Clip> clips;
};

struct Built {
    std::string            text;
    json                   doc;
    std::vector<glm::vec3> positions{{0, 0, 0}, {0.5F, 0, 0}, {0, 0.5F, 0}};
    std::vector<glm::uvec4> vjoints;
    std::vector<glm::vec4> weights{{1, 0, 0, 0}, {0.5F, 0.5F, 0, 0}, {1, 0, 0, 0}};
    std::vector<glm::mat4> inverse_binds;
};

Built build(const ModelSpec& spec) {
    m::Builder b;
    Built out;
    b.doc["nodes"] = spec.nodes;
    b.doc["scene"] = 0;
    b.doc["scenes"] = json::array({{{"nodes", spec.roots}}});
    const int pos = b.positions(out.positions);
    if (!spec.joints.empty()) {
        const auto last = static_cast<unsigned>(spec.joints.size() - 1);
        out.vjoints = {{0U, 0U, 0U, 0U}, {0U, last, 0U, 0U}, {last, 0U, 0U, 0U}};
        const std::vector<glm::mat4> bind = m::node_globals(b.doc);
        for (const int j : spec.joints) {
            out.inverse_binds.push_back(glm::inverse(bind[static_cast<std::size_t>(j)]));
        }
        const int jnt = b.joints(out.vjoints, 5121);
        const int wgt = b.vec4s(out.weights);
        const int ibm = b.mat4s(out.inverse_binds);
        b.doc["meshes"] = json::array(
            {{{"primitives", json::array({{{"attributes",
                                            {{"POSITION", pos}, {"JOINTS_0", jnt}, {"WEIGHTS_0", wgt}}}}})}}});
        b.doc["nodes"][0]["mesh"] = 0;
        b.doc["nodes"][0]["skin"] = 0;
        b.doc["skins"] = json::array({{{"joints", spec.joints}, {"inverseBindMatrices", ibm}}});
    } else {
        b.doc["meshes"] =
            json::array({{{"primitives", json::array({{{"attributes", {{"POSITION", pos}}}}})}}});
    }
    if (!spec.clips.empty()) {
        const int input = b.scalars({0.0F, 1.0F, 2.0F});
        json animations = json::array();
        for (const Clip& clip : spec.clips) {
            json samplers = json::array();
            json channels = json::array();
            for (const Channel& ch : clip.channels) {
                std::vector<float> values;
                for (const json& k : ch.keys) {
                    for (const json& v : k) values.push_back(v.get<float>());
                }
                const bool rotation = ch.path == "rotation";
                const int output = b.floats(values, rotation ? "VEC4" : "VEC3", rotation ? 4 : 3);
                samplers.push_back({{"input", input}, {"output", output}});
                channels.push_back({{"sampler", samplers.size() - 1},
                                    {"target", {{"node", ch.node}, {"path", ch.path}}}});
            }
            animations.push_back({{"name", clip.name}, {"samplers", samplers}, {"channels", channels}});
        }
        b.doc["animations"] = animations;
    }
    out.doc = b.doc;
    out.text = b.text();
    return out;
}

// The node JSON with `clip` applied at key `key` (t = key seconds).
json posed(const json& doc, const Clip& clip, std::size_t key) {
    json out = doc;
    for (const Channel& ch : clip.channels) out["nodes"][ch.node][ch.path] = ch.keys[key];
    return out;
}

entt::entity entity_of(s::Scene& scene, int node) {
    for (auto [e, mn] : scene.registry().view<s::ModelNode>().each()) {
        if (mn.node == node) return e;
    }
    return entt::null;
}

void expect_mat_near(const glm::mat4& got, const glm::mat4& want, float tolerance) {
    for (int c = 0; c < 4; ++c) {
        for (int r = 0; r < 4; ++r) EXPECT_NEAR(got[c][r], want[c][r], tolerance) << c << "," << r;
    }
}

std::vector<glm::vec3> spec_skin(const Built& b, const ModelSpec& spec, const json& doc) {
    const std::vector<glm::mat4> globals = m::node_globals(doc);
    std::vector<glm::vec3> out;
    for (std::size_t v = 0; v < b.positions.size(); ++v) {
        out.push_back(m::spec_skin(b.positions[v], b.vjoints[v], b.weights[v], spec.joints,
                                   b.inverse_binds, globals));
    }
    return out;
}

// A character: skinned body (node 0), armature (1) with joints hip (2) and
// head (3); a rigid helmet (4, a mesh) under the head bone, and a rigid
// visor (5) under the helmet that a clip opens.
ModelSpec character() {
    ModelSpec c;
    c.nodes = json::array(
        {{{"name", "Body"}},
         {{"name", "Armature"}, {"scale", {0.5, 0.5, 0.5}}, {"children", {2}}},
         {{"name", "Hip"}, {"translation", {0, 1, 0}}, {"children", {3}}},
         {{"name", "Head"}, {"translation", {0, 1, 0}}, {"children", {4}}},
         {{"name", "Helmet"}, {"translation", {0, 0.25, 0}}, {"children", {5}}},
         {{"name", "Visor"}, {"translation", {0, 0, 0.1}}}});
    c.roots = {0, 1};
    c.joints = {2, 3};
    c.clips = {{"nod",
                {{3, "rotation", {quat_json(0, {1, 0, 0}), quat_json(30, {1, 0, 0}), quat_json(60, {1, 0, 0})}},
                 {5, "rotation", {quat_json(0, {1, 0, 0}), quat_json(-45, {1, 0, 0}), quat_json(-90, {1, 0, 0})}}}},
               {"turn",
                {{2, "rotation", {quat_json(0, {0, 1, 0}), quat_json(90, {0, 1, 0}), quat_json(180, {0, 1, 0})}},
                 {1, "translation", {json{0, 0, 0}, json{0, 0, 2}, json{0, 0, 4}}}}}};
    return c;
}

TEST(GltfNodeAnimation, OneAnimatorOnTheModelRootDrivesItsSkins) {
    const ModelSpec spec = character();
    m::Assembled a;
    ASSERT_NO_FATAL_FAILURE(m::assemble(build(spec).text, a));
    // Two scene roots and clips: grouped under one model root with the Animator.
    ASSERT_EQ(a.roots.size(), 1U);
    auto& r = a.scene.registry();
    EXPECT_TRUE(r.all_of<s::Animator>(a.roots[0]));
    EXPECT_TRUE(r.get<s::ModelNode>(a.roots[0]).model_root);
    EXPECT_EQ(r.view<s::Animator>().size(), 1U);
    const entt::entity body = m::mesh_entity(a.scene, 0);
    ASSERT_TRUE(body != entt::null);
    EXPECT_FALSE(r.all_of<s::Animator>(body));
    EXPECT_EQ(r.get<s::Animator>(a.roots[0]).clips.size(), 2U);
}

TEST(GltfNodeAnimation, RigidPartsFollowTheirBoneAndNodeChannelsPlay) {
    const ModelSpec spec = character();
    const Built b = build(spec);
    m::Assembled a;
    ASSERT_NO_FATAL_FAILURE(m::assemble(b.text, a));
    m::tick(a.scene, 1.0F); // "nod" at its t = 1 key
    const json doc = posed(b.doc, spec.clips[0], 1);
    const std::vector<glm::mat4> want = m::node_globals(doc);
    auto& r = a.scene.registry();
    for (const int node : {3, 4, 5}) { // the head bone, the helmet on it, the visor on that
        const entt::entity e = entity_of(a.scene, node);
        ASSERT_TRUE(e != entt::null) << node;
        expect_mat_near(r.get<s::Transform>(e).world, want[static_cast<std::size_t>(node)], 1e-4F);
    }
    m::expect_near(m::engine_skin(a, m::mesh_entity(a.scene, 0), 0), spec_skin(b, spec, doc), 2e-3F);
}

TEST(GltfNodeAnimation, AnimatedArmatureCarriesTheSkin) {
    const ModelSpec spec = character();
    const Built b = build(spec);
    m::Assembled a;
    ASSERT_NO_FATAL_FAILURE(m::assemble(b.text, a));
    auto& r = a.scene.registry();
    auto& anim = r.get<s::Animator>(a.roots[0]);
    anim.clip = anim.clips[1]; // "turn": the hip bone and the armature node move
    anim.blend_time = 0.0F;
    m::tick(a.scene, 1.0F);
    const json doc = posed(b.doc, spec.clips[1], 1);
    m::expect_near(m::engine_skin(a, m::mesh_entity(a.scene, 0), 0), spec_skin(b, spec, doc), 2e-3F);
    const std::vector<glm::mat4> want = m::node_globals(doc);
    expect_mat_near(r.get<s::Transform>(entity_of(a.scene, 4)).world, want[4], 1e-4F);
}

TEST(GltfNodeAnimation, RigidModelWithoutSkinsAnimates) {
    ModelSpec spec;
    spec.nodes = json::array({{{"name", "Mill"}, {"mesh", 0}, {"children", {1}}},
                              {{"name", "Blades"}, {"translation", {0, 2, 0}}, {"mesh", 0}}});
    spec.roots = {0};
    spec.clips = {{"spin",
                   {{1, "rotation", {quat_json(0, {0, 0, 1}), quat_json(120, {0, 0, 1}), quat_json(240, {0, 0, 1})}},
                    {1, "scale", {json{1, 1, 1}, json{2, 2, 2}, json{1, 1, 1}}}}}};
    const Built b = build(spec);
    m::Assembled a;
    ASSERT_NO_FATAL_FAILURE(m::assemble(b.text, a));
    ASSERT_EQ(a.roots.size(), 1U);
    EXPECT_TRUE(a.scene.registry().all_of<s::Animator>(a.roots[0]));
    m::tick(a.scene, 1.0F);
    const std::vector<glm::mat4> want = m::node_globals(posed(b.doc, spec.clips[0], 1));
    expect_mat_near(a.scene.registry().get<s::Transform>(entity_of(a.scene, 1)).world, want[1], 1e-4F);
}

TEST(GltfNodeAnimation, UnanimatedPathsKeepTheRestPose) {
    // The clip drives only the rotation; translation and scale stay the node's.
    ModelSpec spec;
    spec.nodes = json::array({{{"name", "Base"}, {"mesh", 0}, {"children", {1}}},
                              {{"name", "Arm"}, {"translation", {1, 2, 3}}, {"scale", {2, 1, 0.5}},
                               {"mesh", 0}}});
    spec.roots = {0};
    spec.clips = {{"swing",
                   {{1, "rotation", {quat_json(0, {0, 1, 0}), quat_json(45, {0, 1, 0}), quat_json(90, {0, 1, 0})}}}}};
    const Built b = build(spec);
    m::Assembled a;
    ASSERT_NO_FATAL_FAILURE(m::assemble(b.text, a));
    m::tick(a.scene, 1.0F);
    const std::vector<glm::mat4> want = m::node_globals(posed(b.doc, spec.clips[0], 1));
    expect_mat_near(a.scene.registry().get<s::Transform>(entity_of(a.scene, 1)).world, want[1], 1e-4F);
}

TEST(GltfNodeAnimation, ClipSwitchCrossfadesNodesWithTheSkins) {
    ModelSpec spec;
    spec.nodes = json::array({{{"name", "Base"}, {"mesh", 0}, {"children", {1}}},
                              {{"name", "Lid"}, {"mesh", 0}}});
    spec.roots = {0};
    spec.clips = {{"low", {{1, "translation", {json{0, 0, 0}, json{0, 0, 0}, json{0, 0, 0}}}}},
                  {"high", {{1, "translation", {json{0, 4, 0}, json{0, 4, 0}, json{0, 4, 0}}}}}};
    const Built b = build(spec);
    m::Assembled a;
    ASSERT_NO_FATAL_FAILURE(m::assemble(b.text, a));
    auto& r = a.scene.registry();
    auto& anim = r.get<s::Animator>(a.roots[0]);
    m::tick(a.scene, 0.1F);
    const entt::entity lid = entity_of(a.scene, 1);
    EXPECT_NEAR(r.get<s::Transform>(lid).world[3].y, 0.0F, 1e-5F);
    anim.clip = anim.clips[1];
    anim.blend_mode = engine::animation::BlendMode::crossfade;
    anim.blend_time = 1.0F;
    m::tick(a.scene, 0.25F); // the fade starts from the outgoing clip
    EXPECT_NEAR(r.get<s::Transform>(lid).world[3].y, 0.0F, 1e-3F);
    m::tick(a.scene, 0.5F); // half way through it
    EXPECT_NEAR(r.get<s::Transform>(lid).world[3].y, 2.0F, 1e-3F);
    m::tick(a.scene, 1.0F); // done
    EXPECT_NEAR(r.get<s::Transform>(lid).world[3].y, 4.0F, 1e-5F);
}

TEST(GltfNodeAnimation, MovingTheModelRootMovesEverything) {
    const ModelSpec spec = character();
    const Built b = build(spec);
    m::Assembled a;
    ASSERT_NO_FATAL_FAILURE(m::assemble(b.text, a));
    const glm::mat4 move = glm::rotate(glm::translate(glm::mat4(1.0F), glm::vec3(5, 0, -3)), 1.0F,
                                       glm::vec3(0, 1, 0));
    auto& r = a.scene.registry();
    r.get<s::Transform>(a.roots[0]).local = move;
    m::tick(a.scene, 1.0F);
    const json doc = posed(b.doc, spec.clips[0], 1);
    std::vector<glm::vec3> want = spec_skin(b, spec, doc);
    for (glm::vec3& p : want) p = glm::vec3(move * glm::vec4(p, 1.0F));
    m::expect_near(m::engine_skin(a, m::mesh_entity(a.scene, 0), 0), want, 2e-3F);
    expect_mat_near(r.get<s::Transform>(entity_of(a.scene, 5)).world,
                    move * m::node_globals(doc)[5], 1e-4F);
}

} // namespace
