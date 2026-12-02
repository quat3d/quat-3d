// Morph-target weights (#302, glTF 2.0 3.7.2.2 / 3.11.4): a spawned mesh with
// targets gets MorphWeights from its node's (else its mesh's) defaults, and
// clips' weights channels drive them through the model root's Animator, with
// LINEAR, STEP and CUBICSPLINE samplers and clip-switch transitions.

#include <string>
#include <utility>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "gltf_test_model.hpp"

namespace {

namespace m = quat::test::gltf_model;
namespace s = engine::scene;
using m::json;

// A weights sampler: `keys` times, `values` (targets per key, or three
// groups per key for CUBICSPLINE).
struct WeightsClip {
    std::string        name;
    std::vector<float> keys;
    std::vector<float> values;
    std::string        interpolation = "LINEAR";
};

// Node 0 ("Base") holds node 1 ("Wing"), a two-target mesh with `primitives`
// primitives; each clip animates the wing's weights.
// With `still`, a last clip ("still") animates only the base's translation.
std::string winged(const std::vector<WeightsClip>& clips, int primitives = 1,
                   const json& node_weights = nullptr, bool still = false) {
    m::Builder b;
    const int pos = b.positions({{0, 0, 0}, {1, 0, 0}, {0, 1, 0}});
    const int up = b.positions({{0, 0, 0}, {0, 1, 0}, {0, 0, 0}});
    const int out = b.positions({{1, 0, 0}, {0, 0, 0}, {0, 0, 0}});
    json prim = {{"attributes", {{"POSITION", pos}}},
                 {"targets", json::array({{{"POSITION", up}}, {{"POSITION", out}}})}};
    json prims = json::array();
    for (int p = 0; p < primitives; ++p) prims.push_back(prim);
    b.doc["meshes"] = json::array({{{"primitives", prims}, {"weights", {0.25, 0.5}}}});
    json wing = {{"name", "Wing"}, {"mesh", 0}};
    if (!node_weights.is_null()) wing["weights"] = node_weights;
    b.doc["nodes"] = json::array({{{"name", "Base"}, {"children", {1}}}, wing});
    b.doc["scene"] = 0;
    b.doc["scenes"] = json::array({{{"nodes", {0}}}});
    json animations = json::array();
    for (const WeightsClip& c : clips) {
        const int in = b.scalars(c.keys);
        const int values = b.floats(c.values, "SCALAR", 1);
        animations.push_back(
            {{"name", c.name},
             {"samplers", json::array({{{"input", in}, {"output", values}, {"interpolation", c.interpolation}}})},
             {"channels", json::array({{{"sampler", 0}, {"target", {{"node", 1}, {"path", "weights"}}}}})}});
    }
    if (still) {
        const int in = b.scalars({0.0F, 1.0F});
        const int at = b.floats({0, 0, 0, 0, 0, 0}, "VEC3", 3);
        animations.push_back(
            {{"name", "still"},
             {"samplers", json::array({{{"input", in}, {"output", at}}})},
             {"channels", json::array({{{"sampler", 0}, {"target", {{"node", 0}, {"path", "translation"}}}}})}});
    }
    if (!animations.empty()) b.doc["animations"] = animations;
    return b.text();
}

std::vector<entt::entity> holders(s::Scene& scene) {
    std::vector<entt::entity> out;
    for (const entt::entity e : scene.registry().view<s::MorphWeights>()) out.push_back(e);
    return out;
}

std::vector<float> weights_of(s::Scene& scene) {
    const auto h = holders(scene);
    return h.empty() ? std::vector<float>{} : scene.registry().get<s::MorphWeights>(h.front()).weights;
}

void expect_weights(s::Scene& scene, const std::vector<float>& want, float tolerance = 1e-5F) {
    for (const entt::entity e : holders(scene)) {
        const auto& w = scene.registry().get<s::MorphWeights>(e).weights;
        ASSERT_EQ(w.size(), want.size());
        for (std::size_t i = 0; i < want.size(); ++i) EXPECT_NEAR(w[i], want[i], tolerance) << i;
    }
}

TEST(GltfMorphAnimation, SpawnedMeshesGetTheirDefaultWeights) {
    m::Assembled a;
    ASSERT_NO_FATAL_FAILURE(m::assemble(winged({}), a));
    EXPECT_EQ(weights_of(a.scene), (std::vector<float>{0.25F, 0.5F})) << "the mesh's defaults";

    m::Assembled b;
    ASSERT_NO_FATAL_FAILURE(m::assemble(winged({}, 1, {1.0, 0.0}), b));
    EXPECT_EQ(weights_of(b.scene), (std::vector<float>{1.0F, 0.0F})) << "the node's override them";
}

TEST(GltfMorphAnimation, LinearWeightsChannelDrivesEveryPrimitive) {
    m::Assembled a;
    ASSERT_NO_FATAL_FAILURE(
        m::assemble(winged({{"flap", {0.0F, 1.0F}, {0.0F, 0.0F, 1.0F, 0.5F}}}, 2), a));
    ASSERT_EQ(holders(a.scene).size(), 2U);
    m::tick(a.scene, 0.5F);
    expect_weights(a.scene, {0.5F, 0.25F});
}

TEST(GltfMorphAnimation, StepAndCubicSplineWeights) {
    m::Assembled step;
    ASSERT_NO_FATAL_FAILURE(
        m::assemble(winged({{"snap", {0.0F, 1.0F}, {0.0F, 0.0F, 1.0F, 1.0F}, "STEP"}}), step));
    m::tick(step.scene, 0.75F);
    expect_weights(step.scene, {0.0F, 0.0F});

    // Per key: in-tangents, values, out-tangents (two targets each); flat
    // tangents give smoothstep 3f^2 - 2f^3: 0.15625 at f = 0.25.
    m::Assembled cubic;
    ASSERT_NO_FATAL_FAILURE(m::assemble(
        winged({{"ease", {0.0F, 1.0F}, {0, 0, 0, 0, 0, 0, /**/ 0, 0, 1, 2, 0, 0}, "CUBICSPLINE"}}),
        cubic));
    cubic.scene.registry().get<s::Animator>(cubic.roots[0]).looping = false;
    m::tick(cubic.scene, 0.25F);
    expect_weights(cubic.scene, {0.15625F, 0.3125F});
}

TEST(GltfMorphAnimation, ClipSwitchCrossfadesWeights) {
    m::Assembled a;
    ASSERT_NO_FATAL_FAILURE(m::assemble(
        winged({{"closed", {0.0F, 1.0F}, {0, 0, 0, 0}}, {"open", {0.0F, 1.0F}, {1, 1, 1, 1}}}), a));
    auto& anim = a.scene.registry().get<s::Animator>(a.roots[0]);
    m::tick(a.scene, 0.1F);
    expect_weights(a.scene, {0.0F, 0.0F});
    anim.clip = anim.clips[1];
    anim.blend_mode = engine::animation::BlendMode::crossfade;
    anim.blend_time = 1.0F;
    m::tick(a.scene, 0.25F); // the fade starts from the outgoing clip
    expect_weights(a.scene, {0.0F, 0.0F}, 1e-4F);
    m::tick(a.scene, 0.5F); // half way through it
    expect_weights(a.scene, {0.5F, 0.5F}, 1e-4F);
    m::tick(a.scene, 1.0F);
    expect_weights(a.scene, {1.0F, 1.0F});
}

// A rebind (the clip set changed) while the wings are mid-flap must not
// make that shape their rest: a clip without a weights channel for them
// returns them to the file's defaults, as nodes return to their rest TRS.
TEST(GltfMorphAnimation, RebindRestsWeightsAtTheFileDefaults) {
    m::Assembled a;
    ASSERT_NO_FATAL_FAILURE(
        m::assemble(winged({{"flap", {0.0F, 1.0F}, {0.0F, 0.0F, 1.0F, 1.0F}}}, 1, nullptr, true), a));
    auto& anim = a.scene.registry().get<s::Animator>(a.roots[0]);
    ASSERT_EQ(anim.clips.size(), 2U);
    m::tick(a.scene, 0.5F);
    expect_weights(a.scene, {0.5F, 0.5F});
    std::swap(anim.clips[0], anim.clips[1]); // a new clip set: rebinds next tick
    anim.clip = anim.clips[0];               // "still": no weights channel
    anim.blend_time = 0.0F;
    m::tick(a.scene, 0.1F);
    expect_weights(a.scene, {0.25F, 0.5F});
}

TEST(GltfMorphAnimation, MalformedWeightsChannelIsSkipped) {
    // Three values for two keys of two targets: the channel cannot play; the
    // weights keep their defaults.
    m::Assembled a;
    ASSERT_NO_FATAL_FAILURE(m::assemble(winged({{"bad", {0.0F, 1.0F}, {1, 1, 1}}}), a));
    m::tick(a.scene, 0.5F);
    expect_weights(a.scene, {0.25F, 0.5F});
}

} // namespace
