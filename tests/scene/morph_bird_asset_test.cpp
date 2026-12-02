// The committed morph demo asset (assets/meshes/morph/flapping_bird.gltf,
// scripts/gen-morph-bird.py; #302) loads through the engine's glTF path: its
// wings carry two targets, and the "Flap" clip cycles their weights
// (CUBICSPLINE) and bobs the rig (LINEAR) from the model root's Animator.

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/core/utf8_path.hpp"
#include "gltf_test_model.hpp"

namespace {

namespace m = quat::test::gltf_model;
namespace g = engine::scene::gltf_detail;
namespace s = engine::scene;

std::string read_asset() {
    const std::filesystem::path path = engine::core::path_from_utf8(QUAT_PROJECT_ROOT) /
                                       "assets/meshes/morph/flapping_bird.gltf";
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

entt::entity named(s::Scene& scene, const std::string& name) {
    for (auto [e, n] : scene.registry().view<s::Name>().each()) {
        if (n.value == name) return e;
    }
    return entt::null;
}

TEST(MorphBirdAsset, WingsMorphAndTheFlapClipDrivesThem) {
    const std::string text = read_asset();
    ASSERT_FALSE(text.empty()) << "assets/meshes/morph/flapping_bird.gltf is missing";
    m::Assembled a;
    ASSERT_NO_FATAL_FAILURE(m::assemble(text, a, "assets/meshes/morph/flapping_bird.gltf"));

    auto data = g::extract_primitive(*a.asset, a.asset->meshes[1].primitives[0]);
    ASSERT_TRUE(data) << data.error().message;
    EXPECT_EQ(data->morph_target_count, 2U);
    EXPECT_FALSE(data->morph_deltas.empty());
    EXPECT_GT(data->morph_target_bounds[0].max.y, 0.35F) << "Up lifts the wing tips";
    EXPECT_LT(data->morph_target_bounds[1].min.y, -0.25F) << "Down lowers them";

    ASSERT_EQ(a.roots.size(), 1U);
    auto& r = a.scene.registry();
    const auto& anim = r.get<s::Animator>(a.roots[0]);
    ASSERT_EQ(anim.clips.size(), 1U);
    const entt::entity wings = named(a.scene, "Wings");
    ASSERT_TRUE(wings != entt::null);
    ASSERT_TRUE(r.all_of<s::MorphWeights>(wings));

    const auto weights = [&] { return r.get<s::MorphWeights>(wings).weights; };
    m::tick(a.scene, 0.0F); // t = 0: wings up
    EXPECT_NEAR(weights()[0], 1.0F, 1e-5F);
    EXPECT_NEAR(weights()[1], 0.0F, 1e-5F);
    m::tick(a.scene, 0.4F); // t = 0.4: wings down, the body at the top of its bob
    EXPECT_NEAR(weights()[0], 0.0F, 1e-5F);
    EXPECT_NEAR(weights()[1], 1.0F, 1e-5F);
    EXPECT_NEAR(r.get<s::Transform>(named(a.scene, "Rig")).local[3].y, 0.06F, 1e-5F);
    EXPECT_NEAR(r.get<s::Transform>(a.roots[0]).local[3].y, 0.0F, 1e-6F) << "the placed root stays put";
}

} // namespace
