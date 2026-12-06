#pragma once

// The deterministic simulation in a running scene (ROADMAP G21.0,
// docs/design/rts.md §3, §4.1, §11): a SimWorld driven by a TickScheduler
// from frame time, mirrored into the ECS for presentation.
//
// The session lives in the scene registry's context while the scene plays
// (start_sim_session / find_sim_session), so the remote `sim.*` / `units.*`
// methods, the Lua `sim` / `units` tables and the frame loop reach the same
// one. Play starts it when the scene has a `sim_world` component; Stop
// discards it with the play scene.
//
// Presentation: each sim unit has a mirror entity (SimUnitView, SimPose,
// Transform, Name). After the ticks of a frame, SimPose holds the unit's
// pose before and after the last tick, and Transform is interpolated
// between them by the scheduler's alpha. The sim's ground plane is world
// X / Z: a sim position (x, y) is world (x, 0, y), and a facing angle a
// (from +X toward +Z) is a yaw of -a about +Y. Nothing flows back: the sim
// never reads the mirror (docs/design/rts.md §4.2).

#include <cstdint>
#include <string>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include <entt/entity/registry.hpp>
#include <glm/glm.hpp>

#include "engine/sim/replay.hpp"
#include "engine/sim/tick_scheduler.hpp"
#include "engine/sim/world.hpp"

namespace engine::scene {

// Scene component `sim_world`: the scene runs a deterministic simulation in
// Play. `seed` is the match seed, `tick_hz` the fixed tick rate.
struct SimWorldSettings {
    std::uint64_t seed = 1;
    std::uint32_t tick_hz = 20;
    // The baked map (*.rtsmap, project-relative; docs/design/rts.md §11) the
    // editor's Simulation section bakes and checks; empty: none chosen.
    std::string map{};
};

// Presentation mirror of a sim unit (play only; never saved).
struct SimUnitView {
    std::uint32_t sim_id = 0;
};

// The unit's ground-plane pose before and after the last tick (world X / Z,
// yaw in radians about +Y).
struct SimPose {
    glm::vec2 prev{0.0F};
    glm::vec2 curr{0.0F};
    float     prev_yaw = 0.0F;
    float     curr_yaw = 0.0F;
};

class SimSession {
public:
    explicit SimSession(const SimWorldSettings& settings);

    [[nodiscard]] sim::SimWorld& world() { return world_; }
    [[nodiscard]] const sim::SimWorld& world() const { return world_; }
    [[nodiscard]] sim::TickScheduler& scheduler() { return scheduler_; }
    [[nodiscard]] const sim::TickScheduler& scheduler() const { return scheduler_; }
    [[nodiscard]] const SimWorldSettings& settings() const { return settings_; }

    // Per frame: runs the ticks the scheduler says are due for `real_us`
    // microseconds (a replay in progress feeds its commands), then mirrors
    // the units into `registry` and interpolates their transforms.
    void frame(entt::registry& registry, std::int64_t real_us);
    // Runs `ticks` ticks now (sim.step), then mirrors.
    void run_ticks(entt::registry& registry, std::uint32_t ticks);
    // The mirror entity of `id` (entt::null when it has none yet).
    [[nodiscard]] entt::entity entity_of(sim::SimId id) const;
    // Destroys every mirror entity (the session is ending).
    void clear_mirror(entt::registry& registry);

    // ---- record and replay --------------------------------------------------
    [[nodiscard]] sim::ReplayRecorder& recorder() { return recorder_; }
    // Starts playing `replay` from its snapshot; the frame loop then advances
    // it at the scheduler's pace (or run_replay runs it at once). At its end
    // the scheduler pauses on the last tick. A replay that cannot start (a
    // malformed or foreign snapshot, a header that disagrees with it) leaves
    // the session exactly as it was: state, pending commands and mirror.
    [[nodiscard]] std::expected<void, core::Error> begin_replay(entt::registry& registry, sim::Replay replay);
    // Runs the replay in progress until `until_tick` or its end (or its first
    // mismatch when stop_at_mismatch) and returns what it found.
    [[nodiscard]] std::expected<sim::ReplayCheck, core::Error>
    run_replay(entt::registry& registry, std::optional<std::uint32_t> until_tick, bool stop_at_mismatch);
    [[nodiscard]] const sim::ReplayPlayer* replay() const { return replaying_ ? &player_ : nullptr; }
    void end_replay() { replaying_ = false; }
    // The last replay that started, once it is no longer playing (its check
    // and, when it stopped on one, the error), for sim.status; null before
    // any replay.
    struct ReplayOutcome {
        sim::ReplayCheck           check;
        std::uint32_t              end_tick = 0;
        std::optional<core::Error> error;
    };
    [[nodiscard]] std::optional<ReplayOutcome> last_replay() const;

private:
    // One tick, with the replay's commands when one is playing; false when
    // the batch must stop: a replay reached its end (after its last tick)
    // or failed.
    bool tick_once();
    void remember_poses();
    void sync_mirror(entt::registry& registry);
    void present(entt::registry& registry) const;

    SimWorldSettings   settings_;
    sim::SimWorld      world_;
    sim::TickScheduler scheduler_;
    sim::ReplayRecorder recorder_;
    sim::ReplayPlayer  player_;
    bool               replaying_ = false;
    bool               replayed_ = false; // a replay started since the session began
    std::optional<core::Error> replay_error_;

    struct Pose {
        sim::SimId id;
        glm::vec2  pos;
        float      yaw;
    };
    std::vector<Pose> before_last_tick_; // by SimId
    std::vector<std::pair<sim::SimId, entt::entity>> mirror_; // by SimId
};

// The session playing in `registry`, or null.
[[nodiscard]] SimSession* find_sim_session(entt::registry& registry);
[[nodiscard]] const SimSession* find_sim_session(const entt::registry& registry);
// Starts (or restarts) the session with `settings`.
SimSession& start_sim_session(entt::registry& registry, const SimWorldSettings& settings);
// Ends the session, destroying its mirror entities.
void stop_sim_session(entt::registry& registry);
// Play: starts the session when the scene has a `sim_world` component.
// Returns whether one is running.
bool start_sim_if_configured(entt::registry& registry);

} // namespace engine::scene
