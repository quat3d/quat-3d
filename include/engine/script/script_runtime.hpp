#pragma once

// ScriptRuntime — Lua gameplay scripts for one Scene (ROADMAP G7).
//
// Entities carry a scene::Script component naming a Lua file under
// assets/scripts/. While a play session runs (start() .. stop()), the
// runtime keeps one sandboxed Lua 5.4 state for the scene and one instance
// (`self` table) per scripted entity, and calls the script's callbacks:
//
//   on_start(self)                  once, before the instance's first update
//   on_fixed_update(self, dt)       at a fixed 60 Hz, before on_update
//   on_update(self, dt)             every frame (dt: simulation time)
//   on_trigger_enter(self, other)   a sensor this entity owns, or one it
//   on_trigger_exit(self, other)      entered, began / stopped overlapping
//   on_destroy(self)                the instance ends (entity destroyed,
//                                   Script removed, disabled or retargeted,
//                                   or the file hot-reloaded)
//
// A callback that raises an error, runs past its instruction budget or past
// its memory budget is stopped; the error (with the script line) goes to the
// engine log ring and the script's status, and that instance is disabled
// until its file changes. stop() drops the whole state, so the next session
// starts from scratch (the editor restores the scene snapshot on Stop).
//
// Hot reload: reload(path) (or poll_changes() with file watching on)
// recompiles a changed file; on success every instance of it is restarted
// (on_destroy, then a fresh self and on_start), on a compile or load error
// the previous version keeps running and the status shows the error.
//
// The Lua API is documented in docs/scripting.md. Main thread only.

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include <entt/entity/entity.hpp>

#include "engine/core/confined_file.hpp"
#include "engine/core/error.hpp"
#include "engine/script/module_bind.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/rts_map_api.hpp"

namespace engine::core {
class SimClock;
}
namespace engine::physics {
class PhysicsWorld;
}
namespace engine::scene {
class DynamicMeshStore;
class Scene;
struct FollowPose;
}
namespace engine::input {
class Actions;
struct DeviceState;
} // namespace engine::input

namespace engine::script {

using ScriptInput = input::DeviceState;

struct ScriptLimits {
    std::size_t   memory_bytes = 256U << 20;     // the scene's whole Lua heap
    std::size_t   call_memory_bytes = 64U << 20; // heap growth within one callback
    std::uint64_t call_instructions = 5'000'000; // Lua VM instructions per callback
};

// Per-script-file state, for the editor's Stats panel and script.list.
struct ScriptStatus {
    enum class State : std::uint8_t { ok, error };
    std::string   path; // relative to assets/scripts/
    State         state = State::ok;
    std::string   message;    // the last error (with its line), empty when ok
    std::uint32_t reloads = 0;   // successful hot reloads this session
    std::uint32_t instances = 0; // running instances
    std::uint32_t failed = 0;    // instances stopped by an error
};

// What scripts reach beyond the scene. Everything is optional; the
// corresponding calls fail with a clear message when it is missing.
struct ScriptServices {
    physics::PhysicsWorld* physics = nullptr; // the world being simulated
    const ScriptInput*     input = nullptr;
    // The action service (G5) behind input.axis / input.action: the
    // application updates it once per frame and the runtime takes one
    // simulation sample per update(). Without it the runtime evaluates the
    // default action map over `input` itself.
    input::Actions*        actions = nullptr;
    // Instantiates a glTF/GLB file (absolute path, already confined to the
    // project) and returns its root entities.
    std::function<std::expected<std::vector<entt::entity>, core::Error>(
        const std::filesystem::path& absolute)>
        spawn_model;
    std::filesystem::path project_root; // spawn_model paths are relative to it
    // The terrain tiles and navmesh the `rts.map` table bakes from (G21.0b).
    std::function<scene::RtsMapTerrain()> rts_map_terrain;
    // The bake's jobs and status cache (G21.0b.3); the remote methods share it.
    std::shared_ptr<scene::RtsMapJobs> rts_map_jobs;
    // The engine's data root: built-in assets (decal textures) the project
    // does not have are found there.
    std::filesystem::path engine_root;
    // Runtime-generated meshes (R23.2): the `geometry` table submits here.
    scene::DynamicMeshStore* dynamic_meshes = nullptr;
    // The simulation clock a breakpoint or watch stop pauses (#331); without
    // it stops are still recorded, but the game runs on.
    core::SimClock* sim_clock = nullptr;
};

// ---- Breakpoints and watches (ROADMAP A14.2, #331) ---------------------------

// A line breakpoint in a script file. `condition`, when set, is a Lua
// expression over the locals at the line (and `self`), evaluated at the end
// of the frame on copies of their values: true stops.
struct ScriptBreakpoint {
    std::uint32_t id = 0;
    std::string   path; // relative to assets/scripts/, as script.list shows it
    int           line = 0;
    std::string   condition;
    std::uint64_t hits = 0;    // times the line ran this session
    std::string   last_error;  // the condition's last error, if any
};

// When a watch stops the game.
enum class WatchBreak : std::uint8_t {
    change, // its value differs from the previous frame's
    truthy, // it is neither nil nor false
    never,  // only reported
};

// A Lua expression over an instance's `self` (a copy), evaluated at the end
// of every simulated frame.
struct ScriptWatch {
    std::uint32_t  id = 0;
    std::string    expr;
    entt::entity   entity = entt::null;
    WatchBreak     mode = WatchBreak::change;
    nlohmann::json value;        // the last value (null before the first frame)
    bool           evaluated = false;
    std::string    error;        // the last evaluation's error, if any
};

// Why and where the game stopped: the stack (innermost frame first, each
// with its locals) at a breakpoint's line, or the watch that changed.
struct ScriptStop {
    std::uint64_t  id = 0;       // increasing per runtime
    std::string    reason;       // "breakpoint" or "watch"
    std::uint32_t  source = 0;   // the breakpoint's or watch's id
    entt::entity   entity = entt::null;
    std::string    path;         // breakpoint: the script and line
    int            line = 0;
    nlohmann::json stack = nlohmann::json::array(); // [{function, path, line, locals}]
    nlohmann::json watches = nlohmann::json::array(); // every watch's value at the stop
    std::uint64_t  frame = 0;    // the simulated frame (SimClock sim_frames) it happened in
};

class ScriptRuntime {
public:
    struct Options {
        // The scripts folder every script is read from, confined to it:
        // script::project_scripts(<absolute project root>) in the engine
        // (assets/scripts/, reached without following links; #434).
        core::ConfinedRoot    scripts{};
        ScriptLimits          limits{};
        bool                  watch = false; // hot reload through a FileWatcher
        // Native Lua modules (G17.1): require("<name>") in every session.
        std::vector<LuaModuleDesc> modules{};
        // Builds the SystemContext a module function runs with; without it,
        // calling one fails with an error naming the missing runtime.
        LuaModuleCall module_call{};
    };

    explicit ScriptRuntime(Options options);
    ScriptRuntime();
    ~ScriptRuntime();
    ScriptRuntime(ScriptRuntime&&) noexcept;
    ScriptRuntime& operator=(ScriptRuntime&&) noexcept;
    ScriptRuntime(const ScriptRuntime&) = delete;
    ScriptRuntime& operator=(const ScriptRuntime&) = delete;

    // ---- Session ------------------------------------------------------------
    // Starts a play session on `scene` with a fresh Lua state; instances are
    // created by the next update().
    [[nodiscard]] std::expected<void, core::Error> start(scene::Scene& scene);
    // Ends the session: drops every instance and the Lua state (no
    // on_destroy: the session's world is going away).
    void stop();
    [[nodiscard]] bool running() const;

    void set_services(ScriptServices services);

    // ---- Per frame (while running) ------------------------------------------
    // Ends stale instances, starts new ones, then runs on_fixed_update and
    // on_update; destroys requested during the phase happen at its end.
    void update(float dt);
    // Trigger callbacks for the overlap events of the physics step that just
    // ran (physics_system). Call after it, before the next update().
    void dispatch_triggers(const physics::PhysicsWorld& world);

    // ---- Camera hook (G15.2) -------------------------------------------------
    // Runs `on_camera(self, dt, pose)` of the script on `camera`, if it is
    // running and defines one, on a follow rig's solved pose (between the
    // springs and collision; follow_rig.hpp). The script edits `pose` in
    // place: one CameraPose object per session is reused, so the call
    // allocates nothing. False when no hook ran (no session, no script on
    // the entity, no on_camera, or it failed).
    bool camera_hook(entt::entity camera, float dt, scene::FollowPose& pose);

    // ---- Debugging (ROADMAP A10.3 / A14.2, #327) -----------------------------
    // A running instance's state and code, for the remote script.inspect /
    // script.call / script.eval (docs/scripting.md, "Debugging scripts").
    // All need a running session and act on its own Lua state only.

    // `self` of the script on `entity` (or the value at `path`, a list of
    // keys, inside it) as JSON, read raw: no metamethod and no script code
    // runs. Tables nest at most `depth` levels and `max_entries` values in
    // all; what is cut off is reported (truncated: true), cycles as "<cycle>".
    struct InspectOptions {
        std::vector<std::string> path;
        std::size_t              depth = 3;
        std::size_t              max_entries = 200;
    };
    [[nodiscard]] std::expected<nlohmann::json, core::Error>
    inspect(entt::entity entity, const InspectOptions& options) const;

    // Calls `fn(self, args...)` of the script on `entity`: a Lua function the
    // script itself defines on `self` or its module (a plain identifier, read
    // raw; never a global, a library or an engine function), under the
    // callback limits. Returns its results as JSON (inspect's conversion). A
    // Lua error, or a limit hit, disables the instance as for a callback.
    [[nodiscard]] std::expected<nlohmann::json, core::Error>
    call(entt::entity entity, std::string_view fn, const nlohmann::json& args);

    // Runs `code` (Lua source, text only) in a fresh environment over the
    // scripts' sandbox, with `self` bound to the instance on `entity` when
    // given, under at most `instructions` VM instructions (capped at the
    // callback budget) and the callback memory budget; pcall inside the code
    // cannot catch a limit. `print` in the code is captured.
    struct EvalResult {
        nlohmann::json           values; // the code's return values (array)
        std::vector<std::string> output; // what it printed
        bool                     output_truncated = false;
    };
    [[nodiscard]] std::expected<EvalResult, core::Error>
    eval(std::string_view code, std::optional<entt::entity> entity, std::uint64_t instructions);

    // Breakpoints and watches (#331), docs/scripting.md "Breakpoints and
    // watches". They outlive sessions (set them before Play). A line hit is
    // recorded from inside the callback, with no script code run and nothing
    // allocated in Lua; conditions and watches run at the end of update(), in
    // an environment holding copies of the values and the pure libraries
    // (math, string, table, utf8) only, so they cannot change the game. The
    // first stop of a frame pauses services.sim_clock: the frame finishes and
    // the simulation holds before the next one (deterministic), and a
    // script_stopped event is noted. The stop stays current until the clock
    // runs another frame.
    [[nodiscard]] std::expected<ScriptBreakpoint, core::Error>
    add_breakpoint(std::string_view path, int line, std::string_view condition);
    bool remove_breakpoint(std::uint32_t id);
    void clear_breakpoints();
    [[nodiscard]] const std::vector<ScriptBreakpoint>& breakpoints() const;
    [[nodiscard]] std::expected<ScriptWatch, core::Error>
    add_watch(std::string_view expr, entt::entity entity, WatchBreak mode);
    bool remove_watch(std::uint32_t id);
    void clear_watches();
    [[nodiscard]] const std::vector<ScriptWatch>& watches() const;
    // The current stop, if the game is held at one.
    [[nodiscard]] const std::optional<ScriptStop>& stopped() const;
    // Forgets the current stop (script.continue / script.step resume the
    // clock themselves).
    void clear_stop();

    // ---- Files ----------------------------------------------------------------
    // Polls the file watcher (when on) and reloads changed scripts.
    void poll_changes();
    // Script `path` (relative to assets/scripts/) changed, appeared or was
    // removed: recompile it (and restart its instances) when running,
    // otherwise just re-check it.
    void reload(std::string_view path);

    [[nodiscard]] const std::vector<ScriptStatus>& statuses() const;

    // The properties script `path` declares (its `properties` table, with
    // their default values), for the inspector. Cached until the file
    // changes; loading runs the file's top level in a scratch state.
    [[nodiscard]] std::expected<std::vector<scene::ScriptProperty>, core::Error>
    declared_properties(std::string_view path);

    // The scripts folder (for listings; reads go through options.scripts).
    [[nodiscard]] std::filesystem::path scripts_root() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace engine::script
