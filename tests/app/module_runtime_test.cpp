// Game-module Services (ROADMAP G17.1) carry the renderer's dynamic mesh
// store (R23.2) through its stable view (engine/game/dynamic_meshes.hpp): a
// module system submits a mesh a dynamic_mesh component shows.

#include <gtest/gtest.h>

#include "app/module_runtime.hpp"
#include "engine/game/dynamic_meshes.hpp"
#include "engine/game/module_set.hpp"
#include "engine/geometry/stone.hpp"
#include "engine/scene/component_registry.hpp"
#include "engine/scene/dynamic_mesh.hpp"
#include "engine/scene/scene.hpp"
#include "support/expect_ok.hpp"

namespace {

namespace game = engine::game;
namespace s = engine::scene;

void build_rock(game::SystemContext& ctx, float /*dt*/) {
    game::DynamicMeshes* meshes = ctx.services().dynamic_meshes;
    if (meshes == nullptr) return;
    auto stone = engine::geometry::generate_stone();
    if (stone) (void)meshes->submit("module.rock", std::move(*stone));
}

std::expected<void, engine::core::Error> rock_module(game::Registrar& r) {
    r.system({.name = "rock.build", .phase = game::Phase::pre_physics, .run = &build_rock});
    return {};
}

TEST(ModuleRuntime, SystemsReachTheDynamicMeshStore) {
    s::ComponentRegistry components;
    const game::ModuleEntry modules[] = {{"rock", &rock_module}};
    auto set = game::ModuleSet::load(modules, components, {});
    ASSERT_OK(set);
    quat::app::ModuleRuntime runtime;
    runtime.bind(&*set, nullptr, nullptr, {});
    s::Scene scene;

    EXPECT_EQ(runtime.services(nullptr).dynamic_meshes, nullptr) << "none without a renderer";
    runtime.run(game::Phase::pre_physics, scene, nullptr, 1, 1.0F / 60.0F); // a no-op, not a crash

    s::DynamicMeshStore store;
    runtime.set_dynamic_meshes(&store);
    ASSERT_NE(runtime.services(nullptr).dynamic_meshes, nullptr);
    runtime.run(game::Phase::pre_physics, scene, nullptr, 2, 1.0F / 60.0F);
    ASSERT_TRUE(store.contains("module.rock"));
    const auto info = runtime.services(nullptr).dynamic_meshes->info("module.rock");
    ASSERT_TRUE(info.has_value());
    EXPECT_EQ(info->version, 1U);
    EXPECT_EQ(info->vertices, store.mesh("module.rock")->vertices.size());

    runtime.set_dynamic_meshes(nullptr);
    EXPECT_EQ(runtime.services(nullptr).dynamic_meshes, nullptr);
}

TEST(DynamicMeshes, HeadlessStoreKeepsAndVersionsMeshes) {
    auto meshes = game::make_headless_dynamic_meshes();
    ASSERT_NE(meshes, nullptr);
    auto stone = engine::geometry::generate_stone();
    ASSERT_OK(stone);
    const std::vector<engine::asset::Vertex> first(stone->vertices.begin(), stone->vertices.begin() + 3);
    auto v1 = meshes->submit("rock", std::move(*stone));
    ASSERT_OK(v1);
    EXPECT_EQ(*v1, 1U);
    EXPECT_TRUE(meshes->contains("rock"));
    EXPECT_EQ(meshes->info("rock")->resident_version, 0U) << "no renderer: never drawn";
    auto v2 = meshes->update_vertices("rock", 0, first);
    ASSERT_OK(v2);
    EXPECT_EQ(*v2, 2U);
    EXPECT_FALSE(meshes->submit("bad id", engine::geometry::MeshData{}).has_value());
    EXPECT_TRUE(meshes->remove("rock"));
    // A removed id: every call refuses or reports it absent, nothing dangles.
    EXPECT_FALSE(meshes->remove("rock"));
    EXPECT_FALSE(meshes->contains("rock"));
    EXPECT_FALSE(meshes->info("rock").has_value());
    EXPECT_FALSE(meshes->update_vertices("rock", 0, first).has_value());
}

} // namespace
