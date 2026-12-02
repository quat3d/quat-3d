#pragma once

// The game camera (G15.2): which camera is the game's — the scene's active
// Camera (scene::set_active_camera) — and whether the editor's view looks
// through it during Play (the menu-bar "Game camera" box). Every way of
// choosing them runs through choose_game_camera(): QUAT_GAME_CAMERA at
// startup, the remote camera.active.set (quat-mcp camera_active_set), and the
// Inspector's Active box and Lua camera.set_active through the same
// scene::set_active_camera. The editor's checkbox writes the same flag.
//
// Builds without the editor always view through the game's camera (unless
// the debug free camera renders, view_owner.hpp), so they pass no flag.

#include <expected>
#include <optional>

#include <entt/entity/fwd.hpp>

#include "engine/core/error.hpp"

namespace quat::app {

struct GameCameraRequest {
    std::optional<entt::entity> camera{}; // make this the active camera
    std::optional<bool>         view{};   // look through the active camera (editor Play)
};

// Applies `request`: the camera first (it must have a Camera and a
// Transform), then the view flag. `view_flag` is the editor's "Game camera"
// box, or null in builds whose view always follows the game; asking such a
// build to stop viewing through the game camera fails with the reason.
// Nothing changes when any part fails.
// `registry` may be null when no camera is chosen (startup, before a scene).
[[nodiscard]] std::expected<void, engine::core::Error> choose_game_camera(entt::registry* registry,
                                                                        bool* view_flag,
                                                                        const GameCameraRequest& request);

} // namespace quat::app
