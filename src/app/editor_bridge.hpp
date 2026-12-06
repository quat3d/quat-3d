#pragma once

// EditorBridge — the editor layer's side of the `game` frame loop (app layer,
// editor builds only). Owns the EditorLayer (ImGui shell) and the requests the
// UI raises, and applies them at fixed points of the frame:
//
//   begin_frame()          after remote requests: starts the UI frame, then
//                          applies Play/Stop (scene snapshot + the world's
//                          play physics), scene save/load and glTF instantiate
//   handle_ground_click()  after terrain upkeep: Ctrl/Shift+click in the
//                          viewport commands the selected nav agent
//   build_ui()             inside the render graph build: panels + draw data
//
// Not movable: the UI, the renderer and the remote bridge hold pointers into it.

#ifdef ENGINE_EDITOR

#include <array>
#include <functional>
#include <optional>
#include <string>

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include "app/app_config.hpp"
#include "app/fly_camera.hpp"
#include "app/play_mode.hpp"
#include "app/world_runtime.hpp"
#include "engine/editor/editor.hpp"
#include "engine/remote/world_commands.hpp" // HdriInfo

struct ImDrawData;
struct SDL_Window;
union SDL_Event;

namespace engine::asset {
class AssetManager;
}
namespace engine::project {
class BuildJob;
}
namespace engine::renderer {
struct RenderSettings;
}
namespace engine::rhi {
class Device;
class GpuAllocator;
class ShaderHotReload;
} // namespace engine::rhi
namespace engine::scene {
class Scene;
struct CameraMatrices;
struct DebugOverlays;
} // namespace engine::scene

namespace quat::app {

class RemoteBridge;
struct RemoteBridgeTargets;

// What the editor's requests act on. Non-owning; set once by bind().
struct EditorBridgeTargets {
    const engine::rhi::Device*   device = nullptr;
    engine::rhi::GpuAllocator*   allocator = nullptr;
    engine::asset::AssetManager* assets = nullptr;
    engine::scene::Scene*        scene = nullptr;
    // The undo history the editor and the remote endpoint record into (E1);
    // owned by the Application, which begins its frame.
    engine::scene::EditHistory*  history = nullptr;
    WorldRuntime*                world = nullptr;
    FlyCamera*                   camera = nullptr;
    // Play/Stop (shared with the non-editor game; owned by the Application).
    PlayMode*                    play_mode = nullptr;
    // The debug overlay toggles (#277): the viewport menu and the Physics /
    // Animation panels edit them; the renderer draws them.
    engine::scene::DebugOverlays* debug_overlays = nullptr;
    // Shader hot-reload state for the Stats panel (R2); null when off.
    const engine::rhi::ShaderHotReload* shader_reload = nullptr;
    // The renderer's settings: the Renderer panel edits them and scene files
    // save / load them (A8).
    engine::renderer::RenderSettings* render_settings = nullptr;
    // Camera cut for the renderer's temporal state (R11): called after a scene
    // load and on every Play / Stop transition. May be empty.
    std::function<void()> reset_temporal;
    // R21: the lighting environment's HDRI (the Renderer panel's file row,
    // scene files). May be empty.
    std::function<engine::remote::HdriInfo()> hdri_info;
    std::function<std::expected<void, engine::core::Error>(const std::string& relative)> set_hdri;
    // Simulation clock (Pause / Step) and endpoint state for the status bar.
    RemoteBridge* remote = nullptr;
    // Build & Export (P4/E7): the open game project (null: none) and the
    // packaging job.
    const OpenGame*             game = nullptr;
    engine::project::BuildJob* build_job = nullptr;
};

class EditorBridge {
public:
    EditorBridge() = default;
    EditorBridge(const EditorBridge&) = delete;
    EditorBridge& operator=(const EditorBridge&) = delete;
    EditorBridge(EditorBridge&&) = delete;
    EditorBridge& operator=(EditorBridge&&) = delete;

    // Creates the ImGui shell on `window`. Before the renderer's frame slots:
    // each slot's ImGuiPass uploads this context's font atlas. With `enabled`
    // false (QUAT_NO_UI=1) the editor stays inactive.
    void create(SDL_Window* window, bool enabled);
    void bind(const EditorBridgeTargets& targets) { t_ = targets; }
    // Points the remote bridge at the editor.
    void fill_remote_targets(RemoteBridgeTargets& targets);

    [[nodiscard]] bool active() const { return editor_.active(); }
    // True once after the editor rebuilt its font atlas (display scale
    // change); the frame renderer must re-upload it.
    [[nodiscard]] bool take_font_atlas_changed() { return editor_.take_font_atlas_changed(); }

    // ---- Input -------------------------------------------------------------
    void process_event(const SDL_Event& event);
    // The fly camera's right-drag look owns the mouse (#235): ImGui sees no
    // mouse or keys until it ends, then the cursor is back at (`x`, `y`).
    void set_mouse_look(bool active, float x, float y) { editor_.set_mouse_look(active, x, y); }
    // Camera clicks belong to the Viewport panel; clicks anywhere else are
    // the UI's. During a look the camera keeps the mouse wherever the hidden
    // cursor is (the UI reports no hover then).
    [[nodiscard]] bool camera_accepts_clicks() const {
        return editor_camera_accepts_clicks(editor_.active(), editor_.mouse_look(),
                                            editor_.viewport_hovered());
    }
    // Editor mode: WASD flies only during a right-drag (W/E/R switch the
    // gizmo otherwise); the ARROW keys fly whenever the cursor is over the
    // viewport (they conflict with nothing). Text input freezes both.
    [[nodiscard]] FlyInputGate input_gate(bool looking, bool character_mode) const;
    // The Viewport panel in window coordinates (min x/y, max x/y).
    [[nodiscard]] std::array<float, 4> viewport_rect() const { return editor_.viewport_rect(); }
    // A UI text field owns the keyboard (scripts read keys as released).
    [[nodiscard]] bool keyboard_captured() const;
    // The scene's render size: the Viewport panel (sized by last frame's UI)
    // when the editor is up, else the whole window.
    [[nodiscard]] VkExtent2D scene_extent(VkExtent2D present_extent) const;

    // ---- Play mode ---------------------------------------------------------
    [[nodiscard]] bool playing() const {
        return t_.play_mode != nullptr && t_.play_mode->requested();
    }
    // This frame's play-mode simulation input (none outside play).
    [[nodiscard]] std::optional<PlayStep> play_step(const glm::vec3& fly_camera_pos) const;
    // Play viewed through the scene's active Camera entity (menu-bar "Game
    // camera"; falls back to the fly camera when none is active).
    [[nodiscard]] bool through_scene_camera() const;

    // ---- Frame hooks -------------------------------------------------------
    void begin_frame();
    // The frame begun above will not be drawn (minimised, paused surface, no
    // swapchain image): closes the UI frame so the next one can start.
    void abandon_frame() { editor_.abandon_frame(); }
    void handle_ground_click();
    // `render` / `output`: the scene's render extent and the extent it is
    // upscaled to this frame (pixels), for the stats overlay and profiler.
    // `mouse_captured`: the window holds the mouse (a fly look); the viewport
    // says how to give it back (#514).
    [[nodiscard]] const ImDrawData* build_ui(float dt, int draw_count, VkExtent2D render,
                                             VkExtent2D output,
                                             const engine::scene::CameraMatrices& cam,
                                             bool mouse_captured);

private:
    // File > Build & Export...: resolves the project and output folder and
    // starts quat-pack.
    [[nodiscard]] std::expected<std::uint64_t, engine::core::Error>
    start_export(const engine::editor::ExportRequest& request);
    void apply_scene_file_requests();
    void apply_hdri_request();
    void apply_instantiate_request();

    EditorBridgeTargets              t_;
    engine::editor::EditorLayer      editor_;
    std::string startup_select_;      // QUAT_EDITOR_SELECT, applied on the first frame
    std::string pending_instantiate_; // set by the asset browser, consumed below
    std::optional<std::string> pending_hdri_; // R21: the Renderer panel's HDRI request
    bool        new_scene_ = false;   // File > New
    std::string pending_save_;        // scene file requests from the File menu
    bool        save_done_ = false;   // the last requested save was written
    std::string pending_load_;
    bool play_use_scene_camera_ = false; // menu-bar "Game camera" checkbox
    std::optional<engine::editor::EditorContext::GroundClick> ground_click_; // 13.4
};

} // namespace quat::app

#endif // ENGINE_EDITOR
