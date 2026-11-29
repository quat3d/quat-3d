#pragma once

// Who moves the view in builds without the editor (quat-player, and `game`
// built with ENGINE_EDITOR=OFF). Editor builds keep their fly camera as
// editor state and never consult this.
//
// A packaged game owns its camera: the engine's free-fly camera must never
// move, or write to, a camera the game drives (a Lua follow script, a G15.1
// CameraRig, a parent it rides on). Arrows / WASD then reach the game only
// through its input actions (G5: input.move_vector). The free camera stays
// the view only when the scene has no camera of its own (bare demo scenes),
// or when the developer asks for it (debug_free_camera: game.json or
// QUAT_FREE_CAMERA, never in a shipping package) — and then it renders the
// view itself, leaving the game's camera running untouched.
//
// Pure ECS logic (no SDL, no GPU), so tests decide with the same function.

#include <cstdint>

#include <entt/entity/fwd.hpp>

namespace quat::app {

enum class ViewOwner : std::uint8_t {
    // The fly input drives a scene camera entity: one created for the view,
    // or an authored camera nothing else moves (a static scene-file camera
    // outside a game project).
    free_camera,
    // The game's authored camera is the view. The free camera ignores
    // movement keys and never writes to it; it only mirrors its pose.
    game,
    // debug_free_camera: the free camera renders the view from its own pose;
    // the scene's cameras are not touched.
    debug_free,
};

struct ViewPolicy {
    // A game project is running (game.json: the player, QUAT_GAME).
    bool game_project = false;
    // AppConfig::debug_free_camera (already off for shipping packages).
    bool debug_free_camera = false;
};

// Something other than the free camera moves `camera`: a Script, a
// CameraRig, or a Parent it is attached to.
[[nodiscard]] bool game_controls_camera(const entt::registry& registry, entt::entity camera);

// Who owns the view, given the scene's active camera (`authored`, entt::null
// when there is none):
//   no authored camera          -> free_camera (it creates its own entity)
//   debug_free_camera           -> debug_free
//   a game project is running   -> game (the game owns every camera it authors)
//   the camera is game-moved    -> game
//   otherwise                   -> free_camera (drives the authored camera)
[[nodiscard]] ViewOwner choose_view_owner(const entt::registry& registry, entt::entity authored,
                                          const ViewPolicy& policy);

} // namespace quat::app
