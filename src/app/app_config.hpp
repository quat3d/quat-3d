#pragma once

// AppConfig — the process-level options the entry points (src/main.cpp for
// the editor build, src/player/main.cpp for quat-player) hand to the
// Application. Graphics-free, so GameBoot and its tests use it directly.

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "app/capture_sequence.hpp"
#include "engine/project/game_project.hpp"

namespace engine::game {
class ModuleSet;
}

namespace quat::app {

// A game project the process opened (QUAT_GAME, or game.json next to the
// player): project.info / project.build and the editor's Build & Export
// dialog work on it.
struct OpenGame {
    std::filesystem::path         root; // absolute; holds game.json
    engine::project::GameProject project;
};

// The engine's own application id (see AppConfig::app_id).
inline constexpr std::string_view k_app_id = "quat-3d";

struct AppConfig {
    // QUAT_MAX_FRAMES: auto-quit after this many presented frames (0 = run
    // until the window closes). Headless smoke tests verify clean teardown.
    std::uint64_t max_frames = 0;
    // Fixed frame time in seconds, instead of the measured one: every
    // time-dependent system (wind, weather, particles, water, materials, TAA
    // history) then advances identically on every machine, so a capture after
    // N frames is reproducible (#128). Set for QUAT_MAX_FRAMES runs (1/60 s);
    // QUAT_FIXED_DT=<seconds> sets it explicitly, QUAT_FIXED_DT=0 turns it off.
    std::optional<float> fixed_dt;
    // Auto exposure seeds from every frame's own metering instead of adapting
    // over adaptation_s (a camera cut each frame): a bounded capture then shows
    // the exposure the scene settles at, however few frames it runs. On for
    // QUAT_MAX_FRAMES runs; QUAT_SETTLE_EXPOSURE=0/1 overrides.
    bool settle_exposure = false;
    // Capture runs wait this many wall-clock seconds at most for asynchronous
    // work before the captured frame (QUAT_SETTLE_TIMEOUT_S; 0: no wait;
    // capture_settle.hpp).
    double settle_timeout_s = 0.0;
    // QUAT_SCREENSHOT (with QUAT_MAX_FRAMES): the final frame as binary PPM.
    std::optional<std::filesystem::path> screenshot_path;
    // QUAT_SCREENSHOT_SEQUENCE=<first>:<last> (with QUAT_SCREENSHOT as the
    // file-name pattern, e.g. out/frame_%05d.ppm): every frame of the range as
    // its own image, then the run ends (max_frames = last + 1).
    std::optional<CaptureSequence> screenshot_sequence;
    // A malformed option that must stop the run instead of being ignored (a
    // sequence request that silently wrote one frame would waste a long
    // render); Application::run reports it and exits non-zero. Empty: fine.
    std::string config_error;
    // False with QUAT_NO_UI=1: no editor shell (deterministic headless renders).
    bool editor_ui = true;
    // QUAT_HEADLESS=1: headless present mode (S11.3, present_mode.hpp) — no
    // window surface; frames render into an offscreen ring on a surface-less
    // device, for GPUs that cannot present (NVIDIA on Modal) and CI without a
    // display server. Screenshots, QUAT_MAX_FRAMES and remote control work
    // unchanged.
    bool headless = false;
    // QUAT_GPU_TIMEOUT_MS: how long a frame may run on the GPU before the
    // frame loop reports a GPU hang (issue #110); none = the default
    // (FrameFences::k_default_timeout_ns, 10 s).
    std::optional<std::uint64_t> gpu_timeout_ns;
    // QUAT_TONEMAP=aces|agx|neutral: forces the tonemap operator for the whole
    // run, whatever the scene's render_settings say (comparison captures,
    // #367). Holds a TonemapOperator value; none = the scene's own setting.
    std::optional<int> tonemap_override;

    // The window (a game's game.json sets these for the player;
    // QUAT_WINDOW_SIZE=<w>x<h> sets the initial size, e.g. for headless
    // captures of the editor).
    std::string                          window_title = "quat-3d";
    // The application identifier the desktop sees (#236): the Wayland app_id
    // and X11 WM_CLASS (SDL_SetAppMetadata), which must equal the .desktop
    // entry's name (packaging/linux/quat-3d.desktop.in, StartupWMClass) for
    // the dock to show its icon. A game uses its game.json id.
    std::string                          app_id = std::string(k_app_id);
    int                                  window_width = 1280;
    int                                  window_height = 720;
    bool                                 fullscreen = false;
    std::optional<std::filesystem::path> window_icon; // PNG
    // The game project holding window_icon: a game.json icon is read through
    // core::read_confined from here (#385). Empty: read by path.
    std::filesystem::path                window_icon_root;

    // Load this scene file at startup instead of a demo scene (the player:
    // game.json's start scene).
    std::optional<std::filesystem::path> start_scene;
    // Shader hot reload (R2) as the environment asks; the player never
    // watches shader sources.
    bool shader_hot_reload = true;
    // The VkPipelineCache is kept on disk between runs (issue #76;
    // engine/rhi/pipeline_cache_store.hpp); QUAT_PIPELINE_CACHE=0 turns it
    // off. QUAT_PIPELINE_CACHE_DIR replaces the per-user directory (CI shares
    // one across its screenshot scenes).
    bool                                 pipeline_cache_persist = true;
    std::optional<std::filesystem::path> pipeline_cache_dir;
    // False: QUAT_REMOTE is ignored (shipping game packages).
    bool remote_allowed = true;
    // Builds without the editor: the free-fly camera renders the view even
    // when the scene authors a camera (QUAT_FREE_CAMERA=1, or game.json's
    // debug_free_camera; a shipping package never). Off: an authored camera
    // the game moves is the view and the free camera leaves it alone
    // (app/view_owner.hpp).
    bool debug_free_camera = false;

    std::optional<OpenGame> game;
    // The game's native modules (G17.1), registered before the start scene
    // loads; null: none (the stock players).
    std::shared_ptr<const engine::game::ModuleSet> modules;
};

// QUAT_MAX_FRAMES, QUAT_FIXED_DT, QUAT_SETTLE_EXPOSURE, QUAT_SCREENSHOT,
// QUAT_SCREENSHOT_SEQUENCE, QUAT_NO_UI, QUAT_HEADLESS, QUAT_WINDOW_SIZE, QUAT_FREE_CAMERA and
// QUAT_GPU_TIMEOUT_MS.
[[nodiscard]] AppConfig app_config_from_environment();

// QUAT_GPU_TIMEOUT_MS's value in nanoseconds: a whole number of milliseconds
// from 100 to 3600000 (one hour). None for anything else (the default
// applies).
[[nodiscard]] std::optional<std::uint64_t> parse_gpu_timeout_ms(const char* text);

// QUAT_TONEMAP's value as a TonemapOperator integer: "aces", "agx" or
// "neutral" (also "pbr_neutral"), case-insensitive. None for anything else.
[[nodiscard]] std::optional<int> parse_tonemap_override(const char* text);

// The operator a frame tonemaps with: the override when one is set, else the
// scene's own (render_settings.tonemap.op) unchanged.
[[nodiscard]] constexpr int effective_tonemap_op(int scene_op, std::optional<int> override_op) {
    return override_op.value_or(scene_op);
}

} // namespace quat::app
