#pragma once

// World commands (ROADMAP A2/A3) — the remote-control methods that let an
// out-of-process tool (the quat-mcp bridge, i.e. a language model) inspect and
// build the world: scene.*, environment.*, world.ground_height, camera.*,
// render.screenshot, asset.*, sim.*, scene.save/load, nav.bake,
// terrain.status, world.place_on_ground — the
// debugging commands (ROADMAP A5): debug.log, debug.stats, debug.pause /
// resume / step / time_scale, debug.watch, debug.raycast, debug.nav_path —
// look tuning (ROADMAP A8): render.settings.get / set / reset / schema,
// material.get / set — weather (ROADMAP R13.1): weather.get / set —
// behaviour-tree authoring (ROADMAP A7): bt.leaves, bt.get, bt.set,
// bt.add_node, bt.remove_node, bt.move_node, bt.set_params, bt.status — the
// gameplay script files (ROADMAP G7): script.list / get / create / update /
// delete / check — material shader authoring (ROADMAP A6): shader.list /
// get / template / create / update / delete — game packaging (ROADMAP P4):
// project.info, project.build, project.build_status — the world clock
// (ROADMAP R22.1): time.get / set / skip — profiling (ROADMAP R4):
// profile.frame / capture / result / counters / reset — input actions
// (ROADMAP G5): input.actions / inject / bind / context — and camera rigs
// (ROADMAP G15.1): camera.rig.get / set / frame. The method contract is
// docs/remote-control.md.
//
// Scene editing works on any Scene. Everything that only the running
// application has — the view camera, the renderer's settings, terrain heights,
// glTF uploads, screenshots, play mode, scene files, the navmesh — is reached
// through WorldServices; a callback (or pointer) left empty makes its methods
// answer `unavailable` (tests, headless tools).
//
// All handlers run on the main thread (RpcServer::poll), so they mutate the
// ECS between frames exactly like editor actions. Requests are decoded through
// core::JsonFields in strict mode: unknown fields are errors that name the
// known ones.

#include <cstdint>
#include <expected>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <entt/entity/fwd.hpp>
#include <glm/glm.hpp>

#include "engine/core/error.hpp"
#include "engine/project/build_job.hpp"
#include "engine/project/game_project.hpp"
#include "engine/remote/rpc_server.hpp"
#include "engine/renderer/hdri_sun.hpp"
#include "engine/renderer/physical_camera.hpp"
#include "engine/scene/biome_place.hpp"
#include "engine/scene/debug_lines.hpp"
#include "engine/scene/rts_map_api.hpp"
#include "engine/weather/wind_field.hpp"

namespace engine::core {
class EventRing;
class FrameProfiler;
class LogRing;
class SimClock;
} // namespace engine::core
namespace engine::input {
class Actions;
class DeviceInjection;
}
namespace engine::nav {
class NavMesh;
}
namespace engine::physics {
class PhysicsWorld;
}
namespace engine::renderer {
struct RenderSettings;
}
namespace engine::rhi {
class MaterialShaderRegistry;
}
namespace engine::scene {
class DynamicMeshStore;
class EditHistory;
class Scene;
}
namespace engine::script {
class ScriptRuntime;
}

namespace engine::remote {

// The view camera (the editor's fly camera). yaw_deg is the heading in the XZ
// plane measured from +X toward +Z (forward = (cos pitch cos yaw, sin pitch,
// cos pitch sin yaw)); pitch_deg is positive looking up.
//
// Clip planes: near_m / far_m are the planes in effect (camera_get). They are
// derived from the scene (drawables + terrain, engine/scene/view_clip.hpp)
// unless overridden: near_override / far_override (nullopt = derived) are
// what camera_set stores.
//
// `cut` (camera_set only): the move is a teleport, so temporal history (TAA)
// must restart; false for continuous motion driven by repeated calls.
struct CameraPose {
    glm::vec3 position{0.0F};
    float     yaw_deg = 0.0F;
    float     pitch_deg = 0.0F;
    float     fov_deg = 60.0F; // vertical field of view
    float     near_m = 0.1F;
    float     far_m = 1000.0F;
    std::optional<float> near_override{};
    std::optional<float> far_override{};
    bool      cut = false;
    // R20 physical lens of the view (exposure, depth of field, shutter); a
    // focal length > 0 overrides fov_deg.
    renderer::PhysicalCamera lens{};
};

// Frame timing over the last `samples` frames and renderer counters, for
// debug.stats. Optional fields are omitted when the application lacks them.
struct FrameStats {
    std::uint64_t                frame = 0; // frames presented so far
    float                        last_ms = 0.0F;
    float                        avg_ms = 0.0F;
    float                        worst_ms = 0.0F;
    std::uint32_t                samples = 0;
    std::optional<std::uint32_t> draws;            // scene draws last frame, after batching
    std::optional<std::uint64_t> resident_bytes;   // process resident memory
    // The scene's render extent (before upscaling) and output extent (the
    // editor viewport image or the window), in pixels; 0 before a frame.
    std::uint32_t render_width = 0;
    std::uint32_t render_height = 0;
    std::uint32_t output_width = 0;
    std::uint32_t output_height = 0;
};

// The game project the engine opened (QUAT_GAME, or the player's game.json).
struct GameProjectInfo {
    std::filesystem::path root; // absolute; holds game.json
    project::GameProject  project;
};

// A validated project.build request.
struct ProjectBuildParams {
    std::string            target; // empty: the host's
    // The game folder to package (absolute, holds a valid game.json); empty:
    // the open game project.
    std::filesystem::path  project;
    std::filesystem::path  output; // absolute, inside the game project
    project::PackageConfig config = project::PackageConfig::shipping;
    bool                   smoke_test = false;
};

// The lighting environment's HDRI panorama (ROADMAP R21), as environment.get
// reports it.
struct HdriInfo {
    std::string   path; // project-relative; empty = none
    bool          loaded = false;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    // The panorama's sun analysis (sun.found: it has one); with the render
    // settings it decides who owns the sun (scene::resolve_sun).
    renderer::HdriSun sun;
    std::string   error; // why the last load failed
};

// The networked session's state (net.status, #507): which role this process
// plays and what its session holds. Filled by the app from its NetSession;
// the commands never touch the transport.
struct NetStatus {
    enum class Role : std::uint8_t { offline, host, client };
    Role role = Role::offline;
    // Host: peers connected (handshaking or authenticated), peers that
    // proved the join token, and the client id controlling the player
    // character (nullopt: none; the host plays it).
    std::uint32_t                peers = 0;
    std::uint32_t                authenticated = 0;
    std::optional<std::uint32_t> player_owner;
    // Client: connected with its hello sent (inputs flow), why the last
    // connection ended (CloseReason / transport code and its name; 0 while
    // connected or before a disconnect), and host poses held.
    bool          in_session = false;
    std::int32_t  end_reason = 0;
    std::string   end_reason_name;
    std::uint32_t replicated_targets = 0;
    // The player character the session drives (host: steps the remote
    // player's inputs on it; client: predicts it), when there is one.
    std::optional<entt::entity> character;
};

// The diffuse GI's state (render.gi.status, #442): whether it runs and the
// probe spacing the cache uses this frame, with how it was chosen. Filled by
// the app from the frame renderer.
struct GiStatus {
    bool          enabled = false;
    bool          automatic = true;  // gi.probe_spacing_m is 0: the engine picks the spacing
    bool          frozen = false;    // chosen once (a reproducible run), never changed
    bool          measured = false;  // the last measurement found a floor and a ceiling
    float         free_height_m = 0.0F;
    float         spacing_m = 1.5F;  // what the cache runs with
    bool          limited = false;   // the probe budget made it coarser than the room wants
    float         wanted_spacing_m = 1.5F; // the room's pick, before the budget
    std::uint64_t probes_per_cascade = 0;
    std::uint64_t rays_per_frame = 0; // the cache's tracing cost each frame
    std::uint32_t probes_xz = 0;     // the finest volume's probes across (auto may widen it)
    std::uint32_t probes_y = 0;
    std::uint32_t cascades = 0;
};

// Terrain generation state (terrain.status). Tile counts and bounds are those
// of the runtime's terrain (the first Terrain entity's); bounds are relative
// to its anchor (the entity's world position), like terrain_height.
// The GPU biome placement around the camera (R14.4, biome.status).
struct BiomeRuntimeStatus {
    bool          active = false;      // a biome is being placed
    std::uint32_t jobs = 0;            // resident (block, recipe) jobs
    std::uint32_t placed = 0;          // jobs whose instances are written
    std::uint32_t dropped = 0;         // over the instance budget
    std::uint32_t instances = 0;
    std::uint32_t chunks = 0;          // taken of budget_chunks
    std::uint32_t budget_chunks = 0;
    std::uint32_t chunk_instances = 0;
    std::uint32_t counting = 0;        // jobs dispatched this frame
    std::uint32_t writing = 0;
    // The draw arena (R14.4 PR 3): records (part-instances) it holds and has
    // room for, placed (job, part) pairs waiting for free chunks, and enabled
    // recipes whose model has not resolved into drawable parts.
    std::uint64_t arena_capacity = 0;
    std::uint64_t arena_limit = 0;  // the most the device allows (the setting is clamped to it)
    std::string   arena_error;      // why the arena could not be allocated ("" when it was)
    std::uint64_t arena_used = 0;
    std::uint32_t arena_waiting = 0;
    std::uint32_t unresolved = 0;
    // Foliage wind over the placements (R14.4 PR 3b): bending records whose
    // wind was evaluated this frame, and bending recipe parts left still
    // because the per-frame budget was full.
    std::uint64_t wind_records = 0;
    std::uint32_t wind_dropped = 0;
};

struct TerrainStatus {
    bool          generating = false;  // a tile is being generated / uploaded
    std::uint32_t tiles_loaded = 0;
    std::uint32_t tiles_wanted = 0;    // 1, or the streaming window's (2r+1)²
    bool          has_bounds = false;  // some tile is loaded
    glm::vec3     bounds_min{0.0F};    // loaded tiles, anchor-relative
    glm::vec3     bounds_max{0.0F};
    // R27.2 far field (streamed worlds): levels loaded / configured, and the
    // distance the terrain is drawn to (0 without a far field).
    std::uint32_t far_levels_loaded = 0;
    std::uint32_t far_levels_wanted = 0;
    float         horizon_m = 0.0F;
    std::uint32_t patches = 0; // CDLOD patches drawn for the camera (512 triangles each)
};

// A render.pick request (ROADMAP A14.1, #333): the point of the view under
// the normalised viewport position (x, y) in [0, 1], origin top-left.
struct PickRequest {
    float x = 0.5F;
    float y = 0.5F;
};

// What the application found there: the surface the frame shows at that
// pixel (the GPU pick pass, engine/renderer/pick.hpp).
struct PickResult {
    bool        hit = false;
    // The scene entity drawn there (entt::to_integral), or 0xFFFFFFFF for a
    // surface with no entity of its own; `terrain` marks the terrain (its
    // entity is the scene's Terrain entity).
    std::uint32_t object = 0xFFFFFFFFU;
    std::uint32_t element = 0; // the InstancedMesh placement, for instanced entities
    bool          instanced = false;
    // A GPU-placed biome instance (R14.4; `object` is the biome entity): its
    // recipe (index and name), 128 m block, index among the block's
    // placements and the model part under the pixel.
    struct Biome {
        std::uint32_t recipe = 0;
        std::string   name;
        glm::ivec2    block{0, 0};
        std::uint32_t placement = 0;
        std::uint32_t part = 0;
    };
    std::optional<Biome> biome;
    bool          terrain = false;
    glm::vec3     point{0.0F};   // world space
    glm::vec3     normal{0.0F, 1.0F, 0.0F};
    float         distance = 0.0F; // from the camera
};
using PickReply = std::function<void(std::expected<PickResult, core::Error>)>;

// A render.screenshot request. With `camera`, the application renders one
// frame from that view (instead of the viewport camera, which it leaves
// untouched) and captures that frame. With `overlays`, that frame draws those
// debug overlays instead of the current toggles (#277).
struct ScreenshotRequest {
    std::uint32_t                       max_size = 1024; // longer side of the reply, pixels
    std::optional<CameraPose>           camera;
    std::optional<scene::DebugOverlays> overlays;
};

// A view.record request, validated by the handler (A14, #545): `count`
// consecutive frames, every `stride`th one, written as numbered images into
// `directory`.
inline constexpr std::uint32_t k_max_record_frames = 3600;  // a minute at 60 fps
inline constexpr std::uint32_t k_max_record_stride = 600;
inline constexpr std::uint64_t k_max_record_span = 216'000; // count * stride: an hour at 60 fps
enum class RecordFormat : std::uint8_t { png, ppm };
struct RecordRequest {
    std::uint32_t         count = 1;
    std::uint32_t         stride = 1;
    std::filesystem::path project_root;       // the files are written confined to it
    std::filesystem::path directory;          // absolute, below project_root (space checks)
    std::string           directory_relative; // the same, as the client wrote it (normalised)
    std::string           prefix = "frame_";  // file names are <prefix>00000.<ext>
    RecordFormat          format = RecordFormat::png;
};

// One GPU memory heap for profile.counters (bytes; see rhi::GpuHeapStats).
struct GpuMemoryHeap {
    std::uint32_t heap = 0;
    bool          device_local = false;
    std::uint64_t size = 0;
    std::uint64_t budget = 0;
    std::uint64_t usage = 0;
    std::uint64_t allocated = 0; // memory blocks the engine's allocator holds
    std::uint64_t used = 0;      // of which bound to resources
    std::uint32_t allocations = 0;
};

// The game camera's view state (camera.active.get).
struct GameCameraState {
    bool view = false;    // the editor's "Game camera" box (always true without the editor)
    bool viewing = false; // the view renders through the scene's active camera now
};

struct WorldServices {
    // Project root that scene.save/load, asset.list_models and
    // asset.spawn_model paths are confined to.
    std::function<std::filesystem::path()> project_root;
    // The engine's data root: built-in assets (decal textures) the project
    // does not have are found there. Unset: none.
    std::function<std::filesystem::path()> engine_root;

    std::function<CameraPose()> camera_get;
    // The game camera (G15.2): camera.active.set applies {camera?, view?}
    // through one path (app/game_camera.hpp); unset, it sets the active
    // camera itself and refuses `view`. camera.active.get reports the state.
    std::function<std::expected<void, core::Error>(std::optional<entt::entity> camera, std::optional<bool> view)>
        choose_game_camera;
    std::function<GameCameraState()> game_camera_state;
    // Mouse capture (#305): whether the window holds the mouse now (the
    // editor's right-drag fly look hides and captures it), and handing it
    // back to the UI (input.mouse). Unset without a window.
    std::function<bool()> mouse_captured;
    std::function<void()> release_mouse;
    // Fails (camera.set / camera.frame answer `unavailable` with the message)
    // when the view cannot be moved: a packaged game owns its camera.
    std::function<std::expected<void, core::Error>(const CameraPose& pose)> camera_set;

    // The renderer's settings (non-owning): render.settings.* and the clouds
    // of environment.* read and write them; the next frame renders with them.
    renderer::RenderSettings* render_settings = nullptr;

    // The undo history (E1.3, non-owning): scene edits made through the
    // methods record into it, and edit.undo / edit.redo / edit.history drive it.
    // Null: those methods report themselves unavailable.
    scene::EditHistory* edit_history = nullptr;

    // Runtime-generated meshes (R23.2, non-owning): geometry.* and
    // mesh.dynamic.* submit to it. Null: those methods report it unavailable.
    scene::DynamicMeshStore* dynamic_meshes = nullptr;

    // Height of the loaded terrain above its anchor at anchor-relative (x, z)
    // (tile (0,0) is centred on the anchor); nullopt where no tile is loaded.
    // The world commands place the anchor from the Terrain entity's current
    // transform, so edits earlier in a batch apply at once (issue #39).
    std::function<std::optional<float>(float local_x, float local_z)> terrain_height;
    std::function<TerrainStatus()>                                    terrain_status;
    // The resident terrain tiles (world origins, anchor included) for
    // biome.preview; the heightmaps stay valid until the next frame.
    std::function<std::vector<scene::BiomeGround>()>                  terrain_tiles;
    // The GPU biome placement's state (biome.status); unset without a renderer.
    std::function<BiomeRuntimeStatus()>                               biome_status;
    // The networked session (net.status, #507). Empty: unavailable.
    std::function<NetStatus()>                                        net_status;
    // The diffuse GI's state (render.gi.status, #442). Empty: unavailable.
    std::function<GiStatus()>                                         gi_status;

    // Instantiate a glTF/GLB (absolute path, already confined to the project
    // root) into the scene; returns the root entities created.
    std::function<std::expected<std::vector<entt::entity>, core::Error>(
        const std::filesystem::path& absolute)>
        spawn_model;
    // Forget the cached assets of a glTF/GLB (absolute, confined), so the
    // next spawn or scene load reads the file again (asset.reload, #305).
    // Returns how many cached assets were dropped.
    std::function<std::size_t(const std::filesystem::path& absolute)> reload_model;

    // Capture the next rendered frame (from request.camera when given),
    // downscaled so its longer side is at most request.max_size, and reply
    // {mime, width, height, data} later.
    std::function<void(const ScreenshotRequest& request, Responder responder)> screenshot;
    // view.record: the application writes the frames and replies when the last
    // one is on disk (or at once with an error: a recording is already
    // running, or the frames cannot be captured).
    std::function<void(const RecordRequest& request, Responder responder)> record_frames;
    // view.record_cancel: ends the running or waiting recording (its own reply
    // is an error saying it was cancelled); false when none was running.
    std::function<bool()> cancel_record;
    // render.pick (#333): picks on the next rendered frame and calls `reply`
    // (main thread) once its readback landed; unset without a renderer.
    std::function<void(const PickRequest& request, PickReply reply)> pick;

    std::function<bool()>                                    playing;
    std::function<std::expected<bool, core::Error>(bool play)> set_playing;

    std::function<std::expected<void, core::Error>(const std::filesystem::path& absolute)>
        save_scene;
    // Returns the load's warnings (scene::SceneLoadOptions::warnings: asset
    // references refused and loaded around).
    std::function<std::expected<std::vector<std::string>, core::Error>(
        const std::filesystem::path& absolute)>
        load_scene;

    // Bake the navmesh from the current static world; returns its polygon count.
    std::function<std::expected<std::size_t, core::Error>()> nav_bake;
    // The terrain tiles and navmesh rts.map.bake / rts.map.status read
    // (G21.0b); without it the methods report themselves unavailable.
    std::function<scene::RtsMapTerrain()> rts_map_terrain;

    // ---- Lighting environment (ROADMAP R21) --------------------------------------
    // The HDRI panorama's status, and loading one: `relative` is a project-
    // relative path already confined to the project root ("" clears it).
    std::function<HdriInfo()>                                                hdri_info;
    std::function<std::expected<void, core::Error>(const std::string& relative)> set_hdri;

    // ---- Debugging (ROADMAP A5) ------------------------------------------------

    // Log lines debug.log reads (non-owning; normally core::log_ring()).
    core::LogRing* log_ring = nullptr;

    // The simulation clock the frame loop advances (non-owning): debug.pause,
    // resume, step and time_scale drive it.
    core::SimClock* sim_clock = nullptr;
    // Calls `done` (on the main thread, from a later poll) once the clock's
    // steps_run reaches `steps_target` or no steps are pending any more
    // (resume drops them). Without it debug.step replies right after queueing.
    // debug.step keeps at most 64 waits outstanding (it replies busy beyond).
    std::function<void(std::uint64_t steps_target, std::function<void()> done)> when_stepped;

    // Frame timing and renderer counters for debug.stats.
    std::function<FrameStats()> frame_stats;

    // The physics world being simulated, or null (edit mode: bodies only
    // exist while playing). debug.raycast and debug.stats read it.
    std::function<const physics::PhysicsWorld*()> physics_world;
    // The same world, writable: the physics.* and character.move methods
    // (A10.1) read and drive it. Unset or null: they answer `unavailable`.
    std::function<physics::PhysicsWorld*()> physics_control;

    // Gameplay events events.poll reads (non-owning; normally
    // core::event_ring(), fed by the frame loop after each physics update).
    core::EventRing* event_ring = nullptr;
    // Scene changes events.poll reads with stream "scene" (A11.2; normally
    // core::scene_event_ring(), fed by the frame loop once per frame).
    core::EventRing* scene_event_ring = nullptr;

    // The current navmesh, or null / invalid when none is baked.
    std::function<const nav::NavMesh*()> navmesh;
    // The debug overlay toggles the renderer draws (#277; debug.overlays).
    // Empty or null: the method answers `unavailable`.
    std::function<scene::DebugOverlays*()> debug_overlays;

    // ---- Weather (ROADMAP R13.1) -------------------------------------------------

    // The renderer's wind clock, so weather.get's wind_at answers match the
    // field the frame draws. Empty: a clock at zero.
    std::function<weather::WindAdvection()> wind_clock;

    // ---- Gameplay scripts (ROADMAP G7) ------------------------------------------

    // The scene's script runtime: script.* report its per-file status and
    // hot-reload files they write. Without it the file commands still work
    // (on <project_root>/assets/scripts).
    std::function<script::ScriptRuntime*()> scripts;

    // ---- Profiling (ROADMAP R4) -------------------------------------------------

    // The frame profiler (non-owning; normally core::profiler()): profile.*
    // read its statistics and run captures on it. Null: unavailable.
    core::FrameProfiler* profiler = nullptr;
    // Per-heap GPU memory for profile.counters (empty: reported as null).
    std::function<std::vector<GpuMemoryHeap>()> gpu_memory;
    // ---- Material shaders (ROADMAP A6) -------------------------------------------

    // Authored material shaders (non-owning; its poll() must run every frame
    // so shader.create / update replies go out). Null: shader.* unavailable.
    rhi::MaterialShaderRegistry* material_shaders = nullptr;

    // ---- Game projects and packaging (ROADMAP P4) -----------------------------

    // The open game project; nullopt when the engine runs without one.
    std::function<std::optional<GameProjectInfo>()> game_project;
    // project.set (#335): the open game's game.json was rewritten with this
    // (validated) project; the application adopts it (window title, the
    // project project.info reports). Unset: project.set is unavailable.
    std::function<void(const project::GameProject&)> game_project_updated;
    // Starts packaging a game project in the background (quat-pack):
    // params.project, or the open project when that is empty; returns the
    // job number. Fails when a build runs or the tools are missing.
    std::function<std::expected<std::uint64_t, core::Error>(const ProjectBuildParams&)>
        project_build;
    // The packaging job's state (idle before the first build).
    std::function<project::BuildStatus()> project_build_status;

    // ---- Input actions (ROADMAP G5) ----------------------------------------------

    // The application's action service (non-owning): input.actions / inject /
    // bind / context. Null: input.* unavailable.
    input::Actions* actions = nullptr;
    // Device input the frame overlays on the sampled keyboard / mouse /
    // gamepad state (non-owning): input.inject_device (#276). Null:
    // unavailable.
    input::DeviceInjection* device_input = nullptr;
    // Writes the user's rebinding file (input.bind with save).
    std::function<std::expected<void, core::Error>()> save_input_bindings;

    // ---- Editor (issue #279) ---------------------------------------------------------

    // The editor's selection: editor.selection.get / editor.select. Set only
    // in editor builds (the editor layer exists); empty elsewhere, where the
    // methods answer `unavailable`.
    std::function<entt::entity()>    editor_selection;
    std::function<void(entt::entity)> editor_select;

    // ---- Camera rigs (ROADMAP G15.1) ----------------------------------------------

    // Width / height of the scene view (camera.rig.frame); 16:9 without it.
    std::function<float()> view_aspect;
};

// Registers every world command on `server`. `scene` must outlive the server's
// handlers, and `server` must not be moved afterwards (scene.batch dispatches
// back through it).
void register_world_commands(RpcServer& server, scene::Scene& scene, WorldServices services);

// Resolves a client-supplied project-relative path under `root`: rejects
// empty, absolute and rooted paths and any `..` that escapes the root
// (lexically, and again after resolving symlinks of the existing prefix).
[[nodiscard]] std::expected<std::filesystem::path, core::Error>
confine_to_root(const std::filesystem::path& root, std::string_view relative);

} // namespace engine::remote
