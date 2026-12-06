#pragma once

// RemoteBridge — the `game` executable's side of remote control (ROADMAP
// A2/A3, app layer). It owns the JSON-RPC endpoint (QUAT_REMOTE=<port>;
// QUAT_REMOTE_TOKEN or a generated session token, published in a user-only
// token file for quat-mcp — engine/remote/session_token.hpp), registers
// engine.info plus the world commands, and
// implements their WorldServices against the frame loop's state: the fly
// camera, clouds, terrain heights, glTF spawning, play mode, scene files,
// navmesh baking and screenshots.
//
// It also resolves Primitive components every frame (independent of the
// endpoint — scene files carry primitives too), opening an upload context
// only when some primitive changed. Likewise for R9.2 instancing: it runs
// scatter_system against the terrain the frame loop holds (streamed tiles or
// the editing tile) and resolves InstancedMesh models.
//
// It owns the simulation clock (ROADMAP A5: debug.pause / step / time_scale)
// and the frame statistics debug.stats reports.
//
// Frame-loop hooks (main thread):
//   poll()               once per frame before the scene updates: RPC
//                        requests, primitive + instanced-mesh resolution,
//                        scatter regeneration, finished screenshots,
//                        completed debug.step requests, finished
//                        shader.create / update compiles
//   advance_sim(dt)      once per frame with the real frame time: records it
//                        and returns the simulation dt (0 while paused);
//                        advance_sim_unrendered() instead on iterations that
//                        draw nothing (minimised)
//   note_draws(n)        the frame's submitted draw count (debug.stats)
//   note_resolution()    the frame's render / output extents (debug.stats)
//   screenshot_view()    before the frame's view: a screenshot's own camera
//                        to render this frame from, if one is pending
//   record_capture()     after the frame's graph is recorded: copies the
//                        final scene image for pending screenshots
//   release_retired()    right after the frame slot's fence wait: frees the
//                        material and dynamic-mesh buffers no frame in
//                        flight reads any more
//   on_frame_complete()  right after the frame slot's fence wait: hands the
//                        slot's readback to a background PNG encoder
//
// Screenshots never stall the GPU: the copy lands in a per-slot host-visible
// buffer that is read only once that slot's fence has signalled anyway, and
// PNG encoding runs on a worker thread; the reply goes out from poll()
// (screenshot_capture.hpp).

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include <entt/entity/fwd.hpp>
#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include "app/pick_readback.hpp"      // PickQuery, PickAnswer
#include "app/screenshot_capture.hpp" // CaptureSource
#include "app/view_owner.hpp"
#include "engine/core/stderr_capture.hpp"
#include "engine/remote/world_commands.hpp" // HdriInfo, TerrainStatus
#include "engine/scene/scene.hpp"     // GroundHeightFn
#include "engine/scene/view_clip.hpp" // ClipRange
#include "engine/weather/wind_field.hpp"

namespace engine::asset {
class AssetManager;
}
namespace engine::core {
class SimClock;
}
namespace engine::nav {
class NavMesh;
}
namespace engine::project {
class BuildJob;
}
namespace engine::physics {
class PhysicsWorld;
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
class MaterialOverrideStore;
class DynamicMeshStore;
class EditHistory;
}
namespace engine::script {
class ScriptRuntime;
}
namespace engine::input {
class DeviceInjection;
}
namespace engine::terrain {
class TerrainStreamer;
struct Heightmap;
} // namespace engine::terrain
#ifdef ENGINE_EDITOR
namespace engine::editor {
class EditorLayer;
} // namespace engine::editor
#endif

namespace quat::app {

class ModuleRuntime;

class InputRuntime;
struct OpenGame;

// Frame-loop state the bridge reads and drives. Non-owning: main() owns all of
// it and keeps it alive for the bridge's lifetime.
struct RemoteBridgeTargets {
    engine::rhi::Device*        device = nullptr;
    engine::rhi::GpuAllocator*  allocator = nullptr;
    engine::asset::AssetManager* assets = nullptr;
    engine::scene::Scene*       scene = nullptr;
    engine::scene::EditHistory* history = nullptr; // undo history remote edits record into (E1.3)
    const std::uint64_t*        frame_counter = nullptr; // presented frames

    // The view (free-fly) camera; yaw/pitch/fov in radians.
    glm::vec3* cam_pos = nullptr;
    float*     cam_yaw = nullptr;
    float*     cam_pitch = nullptr;
    float*     cam_fov_y = nullptr;
    engine::renderer::PhysicalCamera* cam_lens = nullptr; // R20 view lens
    // Clip planes (issue #37): overrides camera.set writes (nullopt = derived)
    // and the planes derived from the scene this frame.
    std::optional<float>*           cam_near_override = nullptr;
    std::optional<float>*           cam_far_override = nullptr;
    const engine::scene::ClipRange* cam_derived_clip = nullptr;
    // Who owns the view (FlyCamera::owner, app/view_owner.hpp): camera.set
    // fails while the game does, and camera.get reports the game's camera.
    const ViewOwner* cam_owner = nullptr;

    // Terrain heights above the anchor and generation state (world runtime).
    std::function<std::optional<float>(float local_x, float local_z)> terrain_height;
    std::function<engine::remote::TerrainStatus()>                    terrain_status;
    std::function<engine::remote::BiomeRuntimeStatus()>               biome_status;
    // The networked session (net.status).
    std::function<engine::remote::NetStatus()>                        net_status;
    // The diffuse GI's chosen spacing and why (render.gi.status).
    std::function<engine::remote::GiStatus()>                         gi_status;

    // Navmesh bake inputs and output.
    const std::optional<engine::terrain::TerrainStreamer>* terrain_streamer = nullptr;
    const engine::terrain::Heightmap* terrain_heightmap = nullptr;
    const glm::vec3*                  terrain_anchor = nullptr;
    engine::nav::NavMesh*             navmesh = nullptr;
    // The debug overlay toggles (#277): debug.overlays reads and writes them.
    engine::scene::DebugOverlays* debug_overlays = nullptr;

    // Physics worlds the debug and physics.* methods use: the demo modes' world
    // and the editor's play-mode world (whichever is engaged).
    std::optional<engine::physics::PhysicsWorld>* demo_physics = nullptr;
    std::optional<engine::physics::PhysicsWorld>* play_physics = nullptr;

    // A loaded scene file replaced the scene: drops what belonged to the old
    // one (WorldRuntime::on_scene_replaced, #503).
    std::function<void(const char* why)> scene_replaced;

    // The renderer's settings (render.settings.*, environment.* clouds,
    // scene files).
    engine::renderer::RenderSettings* render_settings = nullptr;
    // The renderer's per-entity derived materials (A8), resolved in poll().
    engine::scene::MaterialOverrideStore* material_overrides = nullptr;
    // The renderer's runtime-generated meshes (R23.2), resolved in poll().
    engine::scene::DynamicMeshStore* dynamic_meshes = nullptr;
    // The renderer's wind clock (R13.1): weather.get wind queries match the
    // field the frame draws.
    std::function<engine::weather::WindAdvection()> wind_clock;
    // Camera cut for the renderer's temporal state (R11): called after
    // scene.load (camera.set cuts go through take_camera_cut). May be empty.
    std::function<void()> reset_temporal;
    // Input actions and the user's rebinding file (G5): input.* (may be null).
    InputRuntime* input = nullptr;
    // Device input injected by input.inject_device (#276); the frame loop
    // overlays it on the sampled state. May be null.
    engine::input::DeviceInjection* device_input = nullptr;
    // Game modules (G17.1): their methods join the endpoint (may be null).
    const ModuleRuntime* modules = nullptr;
    // Width / height of the scene view (camera.rig.frame).
    std::function<float()> view_aspect;
    // The game camera (G15.2, camera.active.*): the editor's "Game camera"
    // box (null without the editor: the view always follows the game), and
    // whether the view renders through the scene's active camera right now.
    bool*                  game_camera_view = nullptr;
    std::function<bool()> viewing_game_camera;
    // Mouse capture (input.mouse, #305): the fly look's, and its release.
    std::function<bool()> mouse_captured;
    std::function<void()> release_mouse;
    // Gameplay scripts (G7): script.* statuses and reloads (may be null).
    engine::script::ScriptRuntime* scripts = nullptr;
    // The lighting environment's HDRI (R21): environment.* and scene files
    // (its path is saved with the scene). May be empty.
    std::function<engine::remote::HdriInfo()> hdri_info;
    std::function<std::expected<void, engine::core::Error>(const std::string& relative)> set_hdri;
    // Compiles material shaders for shader.create / update (A6); null when
    // shader hot reload is off (those methods then answer `unavailable`).
    engine::rhi::ShaderHotReload* shader_reload = nullptr;

#ifdef ENGINE_EDITOR
    engine::editor::EditorLayer* editor = nullptr;
#endif
    // Requested play state (PlayMode); null where play mode is unavailable
    // (the physics / character demos own their world).
    bool* play = nullptr;

    std::filesystem::path project_root;
    std::filesystem::path engine_root; // the data root: built-in assets

    // Game packaging (P4): the open game project (null: none) and the job
    // project.build runs quat-pack in. allow_endpoint false keeps the
    // endpoint closed whatever QUAT_REMOTE says (shipping game packages).
    OpenGame*                   game = nullptr; // project.set updates its project
    engine::project::BuildJob* build_job = nullptr;
    bool                        allow_endpoint = true;
};

class RemoteBridge {
public:
    // Opens the endpoint when QUAT_REMOTE is set (failure is logged, the
    // bridge still resolves primitives). `frames_in_flight` sizes the
    // per-slot readback buffers.
    RemoteBridge(RemoteBridgeTargets targets, std::uint32_t frames_in_flight);
    RemoteBridge(RemoteBridge&&) noexcept;
    RemoteBridge& operator=(RemoteBridge&&) noexcept;
    RemoteBridge(const RemoteBridge&) = delete;
    RemoteBridge& operator=(const RemoteBridge&) = delete;
    ~RemoteBridge();

    void poll();
    void release_retired();
    void record_capture(VkCommandBuffer cmd, std::uint32_t frame_slot, const CaptureSource& source);
    void on_frame_complete(std::uint32_t frame_slot);
    // render.pick (#333): the point the coming frame should pick (once per
    // frame, not on a frame rendered from a screenshot's camera), and a
    // completed frame's answer.
    [[nodiscard]] std::optional<PickQuery> pick_query();
    void answer_pick(const PickAnswer& answer);
    // Replies to render.pick requests past their deadline (PickRequests::
    // expire). Once per main-loop iteration; `drawing` false on iterations
    // that draw nothing (minimised window).
    void expire_picks(bool drawing);

    // Simulation dt for this frame given the real frame time `real_dt`.
    [[nodiscard]] float advance_sim(float real_dt);
    // Simulation dt for a loop iteration that draws no frame (minimised
    // window): the next queued debug.step step, else 0 — real-time simulation
    // stays frozen, but stepping callers still get their reply.
    [[nodiscard]] float advance_sim_unrendered();
    void note_draws(std::size_t draws);
    // The frame's render and output extents in pixels (debug.stats).
    void note_resolution(VkExtent2D render, VkExtent2D output);
    // True once after a remote camera move that was a cut (a teleport: camera.set
    // with `cut`, or a jump / turn past the threshold; camera.frame): the frame
    // restarts temporal history (TAA) instead of blending across the jump.
    [[nodiscard]] bool take_camera_cut();
    // Once per frame, before the view is computed: the camera a pending
    // screenshot needs this frame rendered from (issue #41), or nullopt for
    // the viewport camera. The viewport camera is not modified.
    [[nodiscard]] std::optional<engine::remote::CameraPose> screenshot_view();
    // After screenshot_view(): the debug overlays the frame's screenshot
    // asked for (#277), or nullopt for the current toggles.
    [[nodiscard]] std::optional<engine::scene::DebugOverlays> screenshot_overlays() const;

    // Instantiates a glTF/GLB file into the scene (blocking upload), as
    // asset.spawn_model does; gameplay scripts reuse it.
    [[nodiscard]] std::expected<std::vector<entt::entity>, engine::core::Error>
    spawn_model(const std::filesystem::path& absolute);

    // The terrain tiles and navmesh the RTS map bake reads (G21.0b); gameplay
    // scripts reuse it for rts.map.*.
    [[nodiscard]] engine::scene::RtsMapTerrain rts_map_terrain();

    [[nodiscard]] bool listening() const;
    // Endpoint port and connected clients (editor status bar); 0 / 0 when
    // not listening.
    [[nodiscard]] std::uint16_t port() const;
    [[nodiscard]] std::size_t   client_count() const;
    // The simulation clock (pause / step / time scale), shared with the
    // editor's Play controls.
    [[nodiscard]] engine::core::SimClock& sim_clock();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Tees the process's stderr into the engine log ring (debug.log, the editor
// Console) when the remote-control endpoint is requested (QUAT_REMOTE set) or
// `editor_console` is true, unless QUAT_LOG_CAPTURE=0. Keep the returned
// object alive for the whole run.
[[nodiscard]] engine::core::StderrCapture capture_stderr_for_remote(bool editor_console = false);

} // namespace quat::app
