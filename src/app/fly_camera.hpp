#pragma once

// FlyCamera — the `game` executable's free-fly view camera (app layer).
//
// Right-drag looks, WASD moves, Q/E down/up, Shift = fast (the arrow keys and
// PageUp/PageDown mirror them). In editor builds the camera is editor state
// (per CLAUDE.md it never lives in the ECS): scene Camera entities belong to
// the user's scene and take over the view only in play mode. Builds without
// the editor ask choose_view_owner (app/view_owner.hpp) who owns the view:
// the fly camera drives a scene "camera" entity (camera_system is their view
// path) only when nothing else moves the scene's camera; a camera the game
// drives is never moved or written by it.
//
// The remote bridge's camera commands write pos / yaw / pitch / fov_y and
// the clip overrides directly; all angles are radians.
//
// Clip planes (issue #37): the frame loop derives near / far from the scene
// every frame (engine/scene/view_clip.hpp: drawables + terrain streaming
// window) and hands them to set_derived_clip(); near_override / far_override
// (remote camera.set) replace either plane.
//
// Window-free (game_world library) apart from handle_event, which lives in
// fly_camera_events.cpp with the app's SDL code; keys come from the frame's
// sampled engine::input::DeviceState, so tests hold keys without SDL.

#include <array>
#include <optional>

#include <entt/entity/entity.hpp>
#include <glm/glm.hpp>

#include "app/view_owner.hpp"
#include "engine/renderer/physical_camera.hpp"
#include "engine/scene/scene.hpp"     // CameraMatrices
#include "engine/scene/view_clip.hpp" // ClipRange

struct SDL_Window;
union SDL_Event;

namespace engine::input {
struct DeviceState;
}

namespace quat::app {

// Which key groups may drive movement this frame (the editor freezes them
// while the UI owns the keyboard).
struct FlyInputGate {
    bool wasd = true;
    bool arrows = true;
};

// Editor builds: which fly keys work this frame. WASD flies only during a
// right-drag look (W/E/R switch the gizmo otherwise) or in character mode;
// the arrows fly whenever the cursor is over the viewport. Text input freezes
// both, except during a look: the look owns the keyboard, and the focused
// field does not get its keys (#235).
[[nodiscard]] FlyInputGate editor_fly_gate(bool editor_active, bool text_input, bool looking,
                                           bool character_mode, bool viewport_hovered);
// Editor builds: camera clicks belong to the Viewport panel; during a look
// the camera keeps the mouse wherever the hidden cursor is.
[[nodiscard]] bool editor_camera_accepts_clicks(bool editor_active, bool looking,
                                                bool viewport_hovered);
// Editor builds: a UI text field owns the keyboard (scripts read keys as
// released), except during a look.
[[nodiscard]] bool editor_keyboard_captured(bool text_input, bool looking);

// This frame's movement keys as axes in [-1, 1] (+forward, +right, +up) and
// whether Shift is held. Keys outside the gate read as released.
struct FlyAxes {
    float forward = 0.0F; // W / Up
    float right = 0.0F;   // D / Right
    float up = 0.0F;      // E / PageUp
    bool  fast = false;   // left Shift
};
[[nodiscard]] FlyAxes fly_axes(const engine::input::DeviceState& device, FlyInputGate gate);

// View / projection of a camera at `pos` looking along (yaw, pitch) radians
// (Vulkan Y flip, like camera_system). FlyCamera::matrices() and screenshot
// cameras share it.
[[nodiscard]] engine::scene::CameraMatrices view_matrices(const glm::vec3& pos, float yaw,
                                                          float pitch, float fov_y,
                                                          const engine::scene::ClipRange& clip,
                                                          float aspect);

class FlyCamera {
public:
    // How the opening view is chosen.
    struct Start {
        bool  physics_mode = false; // fixed view of the physics demo's drop zone
        float aspect = 16.0F / 9.0F; // of the view the scene renders into
        // Left out of the framed bounds (the showcase's pedestal).
        entt::entity exclude = entt::null;
        // Editor build: the fly camera is editor state and never touches
        // the ECS (`policy` is ignored).
        bool editor = false;
        // Builds without the editor: who owns the view (view_owner.hpp).
        ViewPolicy policy{};
    };
    // Frames the scene's renderables (ticks the scene first so world
    // transforms are current) from a fixed heading, looking down 25 degrees,
    // as close as fits them with a 10% margin (scene::frame_box) — the same
    // view every run. The physics demo gets a fixed view of its drop zone
    // instead. A scene with an active Camera entity (a scene file) opens
    // looking through it: its pose and field of view (clip planes stay
    // derived, set_derived_clip). Builds without the editor drive that
    // entity when choose_view_owner says the free camera owns it, or create
    // the scene camera entity here when there is none.
    [[nodiscard]] static FlyCamera create(engine::scene::Scene& scene, const Start& start);

    // Per frame, before the event pump: clears the accumulated mouse look.
    void begin_input();
    // Mouse-look events (right button + motion; a lost focus ends the look).
    // `accept_clicks` is false while the pointer is over editor UI rather
    // than the viewport. A look that ends on the button's release puts the
    // cursor back where it began; one ended by focus loss does not (another
    // application is in front).
    void handle_event(const SDL_Event& event, SDL_Window* window, bool accept_clicks);
    // Applies the accumulated mouse look to yaw / pitch.
    void apply_look();

    // Heading-relative character input (third-person mode): normalised, or
    // zero when no key is held — and always zero while the game owns the
    // view (its input actions are the only movement input).
    [[nodiscard]] glm::vec3 character_wish(const FlyAxes& axes) const;
    // Free-fly movement for this frame. While the game owns the view the
    // keys are ignored and the camera only mirrors the pose of the scene's
    // active camera (read-only; whichever camera the game made active), so
    // pos / yaw / pitch report what is on screen.
    void fly(engine::scene::Scene& scene, const FlyAxes& axes, float dt);
    // Third-person follow: orbit `target` (the character) at a fixed distance.
    // Does nothing while the game owns the view.
    void follow(engine::scene::Scene& scene, entt::entity target);

    // Builds without the editor: who owns the view (free_camera in editor
    // builds, where the editor decides instead).
    [[nodiscard]] const ViewOwner& owner() const { return owner_; }
    // Builds without the editor: the view renders from matrices() and lens
    // rather than through a scene Camera entity (debug_free).
    [[nodiscard]] bool renders_own_view() const { return owner_ == ViewOwner::debug_free; }
    // The scene camera entity this camera writes (null: none — editor
    // builds, a game-owned view, the debug free view).
    [[nodiscard]] entt::entity driven_entity() const { return camera_entity_; }

    [[nodiscard]] glm::vec3 forward() const;
    // This frame's derived clip planes (before matrices()). The effective
    // planes are also written into driven_entity(), if any; a game-owned
    // camera keeps its authored planes.
    void set_derived_clip(engine::scene::Scene& scene, const engine::scene::ClipRange& derived);
    // The planes matrices() uses: derived, with the overrides applied.
    [[nodiscard]] engine::scene::ClipRange clip() const;
    [[nodiscard]] const engine::scene::ClipRange& derived_clip() const { return auto_clip_; }
    // View / projection for this camera (Vulkan Y flip, like camera_system).
    [[nodiscard]] engine::scene::CameraMatrices matrices(float aspect) const;

    [[nodiscard]] bool looking() const { return looking_; }
    // Where the cursor was (window coordinates) when the current or last
    // look began; the cursor is put back there when the look ends (#235).
    [[nodiscard]] std::array<float, 2> look_anchor() const { return look_anchor_; }

    glm::vec3 pos{0.0F};
    float     yaw = 0.0F;
    float     pitch = 0.0F;
    float     fov_y = 0.0F; // remote camera.set can change it
    // R20: the view's physical lens (exposure, depth of field, shutter); a
    // focal length > 0 replaces fov_y. Remote camera.set and the editor's
    // Renderer panel edit it.
    engine::renderer::PhysicalCamera lens{};
    // Explicit clip planes (remote camera.set); nullopt = derived.
    std::optional<float> near_override;
    std::optional<float> far_override;
    float     speed_scale = 1.0F; // editor toolbar's camera speed multiplier

    // Ends a look: leaves relative mouse mode; with `restore_cursor`, warps
    // the cursor back to look_anchor_. The right button's release does it,
    // and so does the remote input.mouse {release} (#305).
    void end_look(SDL_Window* window, bool restore_cursor);

private:

    engine::scene::ClipRange auto_clip_{};
    float move_speed_ = 3.0F;
    bool  looking_ = false; // right mouse button held -> mouse-look active
    float look_dx_ = 0.0F;  // per-frame accumulated mouse-look delta
    float look_dy_ = 0.0F;
    std::array<float, 2> look_anchor_{0.0F, 0.0F};
    ViewOwner    owner_ = ViewOwner::free_camera;
    entt::entity camera_entity_ = entt::null; // written by fly / follow / clip
};

// The UI side of a mouse look (the editor): its mouse / keyboard capture
// follows the camera's look (#235).
class LookUi {
public:
    LookUi() = default;
    LookUi(const LookUi&) = delete;
    LookUi& operator=(const LookUi&) = delete;
    virtual ~LookUi() = default;
    virtual void set_mouse_look(bool active, float x, float y) = 0;
    virtual void process_event(const SDL_Event& event) = 0;
};

// One SDL event through the camera and the UI (`ui` null: no editor), in the
// order that keeps a look's own events off the UI: the camera sees mouse and
// focus events first; when it is looking after the event, the UI's capture is
// set before the UI sees the event (so the press that starts a look is not a
// UI click); when the event ended the look, the capture is cleared only after
// the UI filtered it (so the release is not a context-menu click either).
void route_look_event(FlyCamera& camera, LookUi* ui, const SDL_Event& event, SDL_Window* window,
                      bool accept_clicks);

} // namespace quat::app
