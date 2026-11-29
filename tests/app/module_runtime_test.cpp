// Game-module Services (ROADMAP G17.1) carry the renderer's dynamic mesh
// store (R23.2): a module system submits a mesh a dynamic_mesh component shows.

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "app/module_runtime.hpp"
#include "engine/game/module_set.hpp"
#include "engine/scene/component_registry.hpp"
#include "engine/scene/dynamic_mesh.hpp"
#include "engine/scene/dynamic_mesh_api.hpp"
#include "engine/scene/scene.hpp"
#include "support/expect_ok.hpp"

namespace {

namespace game = engine::game;
namespace s = engine::scene;

void build_quad(game::SystemContext& ctx, float /*dt*/) {
    s::DynamicMeshStore* store = ctx.services().dynamic_meshes;
    if (store == nullptr) return;
    const nlohmann::json quad = {{"id", "module.quad"},
                                 {"positions", {{0, 0, 0}, {1, 0, 0}, {1, 0, 1}, {0, 0, 1}}},
                                 {"indices", {0, 2, 1, 0, 3, 2}}};
    (void)s::dynamic_mesh_set(*store, quad);
}

std::expected<void, engine::core::Error> quad_module(game::Registrar& r) {
    r.system({.name = "quad.build", .phase = game::Phase::pre_physics, .run = &build_quad});
    return {};
}

TEST(ModuleRuntime, SystemsReachTheDynamicMeshStore) {
    s::ComponentRegistry components;
    const game::ModuleEntry modules[] = {{"quad", &quad_module}};
    auto set = game::ModuleSet::load(modules, components, {});
    ASSERT_OK(set);
    quat::app::ModuleRuntime runtime;
    runtime.bind(&*set, nullptr, nullptr, {});
    s::Scene scene;

    EXPECT_EQ(runtime.services(nullptr).dynamic_meshes, nullptr) << "none without a renderer";
    runtime.run(game::Phase::pre_physics, scene, nullptr, 1, 1.0F / 60.0F); // a no-op, not a crash

    s::DynamicMeshStore store;
    runtime.set_dynamic_meshes(&store);
    EXPECT_EQ(runtime.services(nullptr).dynamic_meshes, &store);
    runtime.run(game::Phase::pre_physics, scene, nullptr, 2, 1.0F / 60.0F);
    ASSERT_NE(store.mesh("module.quad"), nullptr);
    EXPECT_EQ(store.mesh("module.quad")->vertices.size(), 4U);
}

} // namespace
