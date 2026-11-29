#pragma once

// ModuleRuntime — runs a game's native module systems (ROADMAP G17.1) in
// their phases of the frame. WorldRuntime::simulate calls it; it runs only in
// play (the player is always in play; the editor during Play), since module
// systems are gameplay.

#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>

#include <nlohmann/json.hpp>

#include "engine/game/dynamic_meshes.hpp"
#include "engine/game/module_set.hpp"
#include "engine/scene/scene.hpp"
#include "engine/script/module_bind.hpp"

namespace engine::asset {
class AssetManager;
}
namespace engine::input {
class Actions;
}
namespace engine::physics {
class PhysicsWorld;
}
namespace engine::scene {
class DynamicMeshStore;
}

namespace quat::app {

class ModuleRuntime {
public:
    // `modules` (null: none) outlives this; `actions` are the game's G5
    // actions, `assets` the application's asset manager.
    void bind(const engine::game::ModuleSet* modules, engine::input::Actions* actions,
              engine::asset::AssetManager* assets, std::filesystem::path project_root);
    // The renderer's dynamic mesh store (R23.2; null: none), handed to
    // systems in Services::dynamic_meshes through its stable view
    // (engine/game/dynamic_meshes.hpp).
    void set_dynamic_meshes(engine::scene::DynamicMeshStore* store);
    [[nodiscard]] const engine::game::ModuleSet* modules() const { return modules_; }
    [[nodiscard]] bool active() const { return modules_ != nullptr && !modules_->empty(); }

    // Runs `phase`'s systems; `physics` is the running world (may be null).
    void run(engine::game::Phase phase, engine::scene::Scene& scene,
             engine::physics::PhysicsWorld* physics, std::uint64_t frame, float dt) const;
    // Scene::tick hooks running post_transform and pre_render.
    [[nodiscard]] engine::scene::SceneTickHooks hooks(engine::scene::Scene& scene,
                                                      engine::physics::PhysicsWorld* physics,
                                                      std::uint64_t frame) const;
    // Runs a module's Lua function (engine/script/module_bind.hpp) with the
    // context systems get: `scene`, the services, `frame`.
    [[nodiscard]] std::expected<nlohmann::json, engine::core::Error> call_lua(
        const engine::script::LuaFunction& fn, engine::scene::Scene& scene,
        engine::physics::PhysicsWorld* physics, std::uint64_t frame, const nlohmann::json& args) const;
    // The services a method handler or system sees.
    [[nodiscard]] engine::game::Services services(engine::physics::PhysicsWorld* physics) const;

private:
    const engine::game::ModuleSet* modules_ = nullptr;
    engine::input::Actions*        actions_ = nullptr;
    engine::asset::AssetManager*   assets_ = nullptr;
    std::unique_ptr<engine::game::DynamicMeshes> dynamic_meshes_;
    std::filesystem::path          project_root_;
};

} // namespace quat::app
