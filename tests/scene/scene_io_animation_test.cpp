// Scene files keep a spawned model animated (#302): the model root's Animator
// (its clip and settings) and every node's binding survive a save and load,
// and files saved before #302 (one Animator per skinned primitive, no
// model_node entries) still load and play on their skins.

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <entt/entity/registry.hpp>
#include <glm/glm.hpp>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "engine/asset/asset_manager.hpp"
#include "engine/core/utf8_path.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/gltf_loader.hpp"
#include "engine/scene/scene.hpp"
#include "engine/scene/scene_io.hpp"
#include "gltf_test_model.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/scoped_cwd.hpp"
#include "support/temp_dir.hpp"

namespace {

namespace m = quat::test::gltf_model;
namespace s = engine::scene;
using nlohmann::json;

entt::entity by_name(s::Scene& scene, const std::string& name) {
    for (auto [e, n] : scene.registry().view<s::Name>().each()) {
        if (n.value == name) return e;
    }
    return entt::null;
}

glm::mat4 world_of(s::Scene& scene, const std::string& name) {
    const entt::entity e = by_name(scene, name);
    return e != entt::null ? scene.registry().get<s::Transform>(e).world : glm::mat4(0.0F);
}

void expect_mat_near(const glm::mat4& got, const glm::mat4& want, float tolerance) {
    for (int c = 0; c < 4; ++c) {
        for (int r = 0; r < 4; ++r) EXPECT_NEAR(got[c][r], want[c][r], tolerance) << c << "," << r;
    }
}

TEST(GpuSceneIoAnimation, ModelRootAnimatorAndNodesSurviveSaveAndLoad) {
    QUAT_REQUIRE_GPU(g);
    quat::test::TempDir dir("scene-io-anim");
    const auto gltf = dir.path() / "character.gltf";
    std::ofstream(gltf) << m::build(m::character()).text;

    engine::asset::AssetManager assets;
    s::Scene scene;
    auto roots = s::GltfLoader::instantiate(gltf, g->allocator, g->transfer, assets, scene);
    ASSERT_OK(roots);
    ASSERT_EQ(roots->size(), 1U);
    auto& anim = scene.registry().get<s::Animator>(roots->front());
    anim.clip = anim.clips[1]; // "turn"
    anim.blend_time = 0.0F;
    anim.speed = 0.5F;
    s::animation_system(scene.registry(), 2.0F); // t = 1
    const glm::mat4 visor = world_of(scene, "Visor");

    const auto file = dir.path() / "scene.json";
    ASSERT_OK(s::save_scene(scene, file));
    ASSERT_OK(s::load_scene(scene, file, g->allocator, g->transfer, assets,
                            {.project_root = file.parent_path()}));

    const entt::entity root = by_name(scene, "character");
    ASSERT_TRUE(root != entt::null);
    auto& r = scene.registry();
    ASSERT_TRUE(r.all_of<s::Animator>(root));
    EXPECT_EQ(r.view<s::Animator>().size(), 1U) << "skins get no Animator of their own";
    const s::Animator& loaded = r.get<s::Animator>(root);
    EXPECT_EQ(loaded.clips.size(), 2U);
    EXPECT_EQ(loaded.clip.id(), loaded.clips[1].id());
    EXPECT_FLOAT_EQ(loaded.speed, 0.5F);
    const s::ModelNode& head = r.get<s::ModelNode>(by_name(scene, "Head"));
    EXPECT_EQ(head.node, 3);
    EXPECT_EQ(head.rest_translation, glm::vec3(0.0F, 1.0F, 0.0F)) << "rest pose from the glTF";
    EXPECT_TRUE(r.get<s::ModelNode>(root).model_root);

    s::animation_system(r, 0.0F); // same time: the same pose
    expect_mat_near(world_of(scene, "Visor"), visor, 1e-4F);
    EXPECT_FALSE(r.get<s::SkinnedMesh>(by_name(scene, "Body")).joint_matrices.empty());
}

TEST(GpuSceneIoAnimation, FilesSavedBeforeModelRootsStillAnimateTheirSkins) {
    QUAT_REQUIRE_GPU(g);
    quat::test::TempDir dir("scene-io-anim-legacy");
    const auto gltf = dir.path() / "character.gltf";
    std::ofstream(gltf) << m::build(m::character()).text;

    engine::asset::AssetManager assets;
    s::Scene scene;
    ASSERT_OK(s::GltfLoader::instantiate(gltf, g->allocator, g->transfer, assets, scene));
    const auto file = dir.path() / "scene.json";
    ASSERT_OK(s::save_scene(scene, file));

    // Rewrite it the way files were saved before #302: no model_node, and
    // the animator on the skinned primitive instead of the model root.
    json doc;
    std::ifstream(file) >> doc;
    json animator;
    for (json& e : doc["entities"]) {
        e.erase("model_node");
        if (e.contains("animator")) {
            animator = e["animator"];
            e.erase("animator");
        }
    }
    ASSERT_FALSE(animator.is_null());
    animator["clip"] = "nod";
    for (json& e : doc["entities"]) {
        if (e.value("name", "") == "Body") e["animator"] = animator;
    }
    std::ofstream(file) << doc.dump(2);

    ASSERT_OK(s::load_scene(scene, file, g->allocator, g->transfer, assets,
                            {.project_root = file.parent_path()}));
    auto& r = scene.registry();
    const entt::entity body = by_name(scene, "Body");
    ASSERT_TRUE(body != entt::null);
    ASSERT_TRUE(r.all_of<s::Animator>(body)) << "the old placement keeps its Animator";
    EXPECT_EQ(r.view<s::Animator>().size(), 1U);
    EXPECT_FALSE(r.all_of<s::ModelNode>(body));

    // The skin plays from its stored hierarchy, as the spec places it.
    const m::Built b = m::build(m::character());
    s::animation_system(r, 1.0F);
    const json posed = m::posed(b.doc, m::character().clips[0], 1);
    const std::vector<glm::mat4> globals = m::node_globals(posed);
    const auto& sm = r.get<s::SkinnedMesh>(body);
    ASSERT_EQ(sm.joint_matrices.size(), 2U);
    for (std::size_t j = 0; j < 2; ++j) {
        const int node = m::character().joints[j];
        expect_mat_near(sm.joint_matrices[j],
                        globals[static_cast<std::size_t>(node)] * b.inverse_binds[j], 2e-3F);
    }
}

// #302: the morph demo scene (assets/scenes/morph_birds.json, written by
// hand) stores no morph_weights: the wings get MorphWeights and their rest
// (ModelNode::rest_weights) from the glTF's defaults on load, and each
// bird's saved Animator time sets its own flap phase. load_scene ends with a
// zero-length tick (scene_io.cpp), so the wings are already posed at those
// times on return: "Flap" has the wings up at 0 s, level at 0.2 s and down
// at 0.4 s of its 0.8 s beat.
TEST(GpuSceneIoAnimation, MorphSceneWingsFlapFromTheirSavedPhase) {
    QUAT_REQUIRE_GPU(g);
    // The scene names its glTF relative to the project root, as the game
    // runs it.
    const quat::test::ScopedCwd in_project(engine::core::path_from_utf8(QUAT_PROJECT_ROOT));
    engine::asset::AssetManager assets;
    s::Scene scene;
    ASSERT_OK(s::load_scene(scene, "assets/scenes/morph_birds.json", g->allocator, g->transfer, assets,
                            {.project_root = engine::core::path_from_utf8(QUAT_PROJECT_ROOT)}));
    auto& r = scene.registry();
    EXPECT_EQ(r.view<s::Animator>().size(), 3U);

    // The wings of `bird` (the "Wings" entity under its root).
    const auto wings_of = [&](const char* bird) {
        const entt::entity root = by_name(scene, bird);
        for (auto [e, n] : r.view<s::Name>().each()) {
            if (n.value != "Wings") continue;
            for (entt::entity p = e; p != entt::null;) {
                if (p == root) return e;
                const auto* parent = r.try_get<s::Parent>(p);
                p = parent != nullptr ? parent->entity : entt::null;
            }
        }
        return entt::entity{entt::null};
    };
    const auto expect_weights = [&](const char* bird, float up, float down) {
        const entt::entity w = wings_of(bird);
        ASSERT_TRUE(w != entt::null) << bird;
        const std::vector<float>& got = r.get<s::MorphWeights>(w).weights;
        ASSERT_EQ(got.size(), 2U) << bird;
        EXPECT_NEAR(got[0], up, 1e-4F) << bird << ": Up";
        EXPECT_NEAR(got[1], down, 1e-4F) << bird << ": Down";
    };

    for (const char* bird : {"Bird 1", "Bird 2", "Bird 3"}) {
        const entt::entity w = wings_of(bird);
        ASSERT_TRUE(w != entt::null) << bird;
        ASSERT_TRUE(r.all_of<s::MorphWeights>(w)) << bird;
        EXPECT_EQ(r.get<s::ModelNode>(w).rest_weights, (std::vector<float>{0.0F, 0.0F}))
            << bird << ": rest at the glTF's default weights";
        const auto& mr = r.get<s::MeshRenderer>(w);
        ASSERT_TRUE(mr.mesh.valid() && mr.mesh.is_loaded());
        EXPECT_TRUE(mr.mesh->morphed()) << "the targets reached the GPU mesh";
    }
    // Posed on load at the saved times 0, 0.2 and 0.4 s.
    expect_weights("Bird 1", 1.0F, 0.0F);
    expect_weights("Bird 2", 0.0F, 0.0F);
    expect_weights("Bird 3", 0.0F, 1.0F);

    // Two seconds later (2.5 beats): 0.4, 0.6 and 0.0 s into the beat.
    s::animation_system(r, 2.0F);
    expect_weights("Bird 1", 0.0F, 1.0F);
    expect_weights("Bird 2", 0.0F, 0.0F);
    expect_weights("Bird 3", 1.0F, 0.0F);
}

} // namespace
