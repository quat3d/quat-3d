#include "app/game_camera.hpp"

#include <entt/entity/registry.hpp>

#include "engine/scene/scene.hpp"

namespace quat::app {

std::expected<void, engine::core::Error> choose_game_camera(entt::registry* registry, bool* view_flag,
                                                          const GameCameraRequest& request) {
    if (request.view && !*request.view && view_flag == nullptr) {
        return std::unexpected(engine::core::Error{
            "without the editor the view always looks through the game's camera; set QUAT_FREE_CAMERA=1 "
            "(or \"debug_free_camera\": true in game.json) for a debug view, or pass a camera to "
            "render.screenshot"});
    }
    if (request.camera) {
        if (registry == nullptr) return std::unexpected(engine::core::Error{"no scene is loaded"});
        if (auto ok = engine::scene::set_active_camera(*registry, *request.camera); !ok) {
            return std::unexpected(ok.error());
        }
    }
    if (request.view && view_flag != nullptr) *view_flag = *request.view;
    return {};
}

} // namespace quat::app
