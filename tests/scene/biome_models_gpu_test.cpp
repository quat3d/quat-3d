// resolve_biome_models() (R14.4 PR 3): each biome recipe's glTF resolved into
// instance parts like an InstancedMesh's, kept in BiomeModels; failures name
// the recipe and are not retried until the source changes; a recipe without
// a model has no parts and no error; a source outside the project fails.

#include <filesystem>
#include <fstream>
#include <string>

#include <entt/entity/registry.hpp>
#include <gtest/gtest.h>

#include "engine/asset/asset_manager.hpp"
#include "engine/asset/material_asset.hpp"
#include "engine/asset/mesh_asset.hpp"
#include "engine/core/utf8_path.hpp"
#include "engine/scene/biome.hpp"
#include "engine/scene/biome_models.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/temp_dir.hpp"

namespace {

namespace s = engine::scene;

// Two triangles: "Tree" (trunk at its origin, crown 2 m up) and "Rock".
constexpr const char* k_gltf = R"({"asset":{"version":"2.0"},
 "buffers":[{"byteLength":42,"uri":"data:application/octet-stream;base64,AAAAAAAAAAAAAAAAAACAPwAAAAAAAAAAAAAAAAAAgD8AAAAAAAABAAIA"}],
 "bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":6}],
 "accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]},
              {"bufferView":1,"componentType":5123,"count":3,"type":"SCALAR"}],
 "meshes":[{"primitives":[{"attributes":{"POSITION":0},"indices":1}]}],
 "nodes":[{"name":"Tree","translation":[10,0,0],"children":[1,2]},
          {"name":"Trunk","mesh":0},
          {"name":"Crown","mesh":0,"translation":[0,2,0]},
          {"name":"Rock","mesh":0,"translation":[-5,0,0]}],
 "scenes":[{"nodes":[0,3]}],"scene":0})";

s::BiomeRecipe recipe(std::string name, std::string path, std::string node) {
    s::BiomeRecipe r;
    r.name = std::move(name);
    r.gltf_path = std::move(path);
    r.gltf_node = std::move(node);
    return r;
}

TEST(GpuBiomeModels, ResolvesEachRecipesModel) {
    QUAT_REQUIRE_GPU(ctx);
    quat::test::TempDir project("biome-models");
    quat::test::TempDir outside("biome-models-out");
    std::ofstream(project.path() / "forest.gltf") << k_gltf;
    std::ofstream(outside.path() / "forest.gltf") << k_gltf;
    entt::registry r;
    engine::asset::AssetManager assets;
    const entt::entity e = r.create();
    s::Biome& b = r.emplace<s::Biome>(e);
    b.recipes = {recipe("trees", "forest.gltf", "Tree"), recipe("rocks", "forest.gltf", "Rock"),
                 recipe("bare", "", ""), recipe("lost", "missing.gltf", ""),
                 recipe("escapes", "../" + engine::core::path_to_generic_utf8(outside.path().filename()) + "/forest.gltf", "")};
    ASSERT_TRUE(s::biome_models_need_resolve(r));

    auto result = s::resolve_biome_models(r, ctx->allocator, ctx->transfer, assets, project.path());
    ASSERT_FALSE(result.has_value()); // reported after every recipe resolved
    EXPECT_NE(result.error().message.find("recipe 'lost'"), std::string::npos) << result.error().message;
    EXPECT_NE(result.error().message.find("escapes the project root"), std::string::npos) << result.error().message;
    EXPECT_FALSE(s::biome_models_need_resolve(r)); // failures are not retried unchanged

    const s::BiomeModels& m = r.get<s::BiomeModels>(e);
    ASSERT_EQ(m.recipes.size(), 5U);
    // The Tree subtree, relative to its node: trunk at 0, crown 2 m up.
    ASSERT_EQ(m.recipes[0].parts.size(), 2U);
    for (const auto& p : m.recipes[0].parts) {
        EXPECT_TRUE(p.mesh.is_loaded());
        EXPECT_NEAR(p.local[3].x, 0.0F, 1e-5F);
    }
    EXPECT_EQ(m.recipes[1].parts.size(), 1U);
    EXPECT_TRUE(m.recipes[2].parts.empty());
    EXPECT_TRUE(m.recipes[2].error.empty()); // no model is not an error
    EXPECT_TRUE(m.recipes[3].parts.empty());
    EXPECT_FALSE(m.recipes[3].error.empty());
    EXPECT_TRUE(m.recipes[4].parts.empty());
    // Every rebuilt model has its own revision.
    EXPECT_NE(m.recipes[0].revision, m.recipes[1].revision);

    // Changing one recipe rebuilds that one only, with a new revision.
    const std::uint64_t trees = m.recipes[0].revision;
    const std::uint64_t rocks = m.recipes[1].revision;
    r.get<s::Biome>(e).recipes[1].gltf_node = "Tree";
    ASSERT_TRUE(s::biome_models_need_resolve(r));
    auto again = s::resolve_biome_models(r, ctx->allocator, ctx->transfer, assets, project.path());
    ASSERT_OK(again);
    EXPECT_EQ(*again, 1U);
    const s::BiomeModels& m2 = r.get<s::BiomeModels>(e);
    EXPECT_EQ(m2.recipes[0].revision, trees);
    EXPECT_NE(m2.recipes[1].revision, rocks);
    EXPECT_EQ(m2.recipes[1].parts.size(), 2U);

    // A recipe added later resolves on its own.
    r.get<s::Biome>(e).recipes.push_back(recipe("more rocks", "forest.gltf", "Rock"));
    ASSERT_TRUE(s::biome_models_need_resolve(r));
    auto added = s::resolve_biome_models(r, ctx->allocator, ctx->transfer, assets, project.path());
    ASSERT_OK(added);
    EXPECT_EQ(*added, 1U);
    EXPECT_EQ(r.get<s::BiomeModels>(e).recipes.back().parts.size(), 1U);
}

} // namespace
