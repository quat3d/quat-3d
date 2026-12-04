#pragma once

// RTS map bakes that do not block the frame (ROADMAP G21.0b, #611).
//
// A job has up to three stages. Gathering reads the registry, the terrain and
// the navmesh, which belong to the main thread, so it runs there in small
// steps (a time budget per frame, or a fixed number of rows per frame in a
// reproducible run); the scene's stamp is compared every step and a gather
// the scene moved under starts over (engine/scene/rts_map_gather.hpp). The
// integer bake and the file write then run on a worker (std::async), which
// the job polls with core::async_result_ready, so a capture or replay sees
// the bake land on the same frame every run. A `check` job (the stale check)
// first loads and parses the file on a worker, gathers with the settings it
// holds and compares source hashes; it has no bake stage.
//
// Jobs live in the registry's context (rts_map_jobs); the application calls
// step_rts_map_jobs once per frame. rts.map.bake / rts.map.status with
// `async: true` start one and rts.map.job reports on it and cancels it
// (engine/scene/rts_map_api.hpp); the editor's Simulation inspector starts
// them too.

#include <cstdint>
#include <expected>
#include <filesystem>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <entt/entity/fwd.hpp>
#include <nlohmann/json.hpp>

#include "engine/scene/rts_map_api.hpp"
#include "engine/scene/rts_map_gather.hpp"
#include "engine/sim/rts_map.hpp"

namespace engine::scene {

enum class RtsMapJobKind : std::uint8_t { bake, check };
enum class RtsMapJobState : std::uint8_t { loading, gathering, baking, done, failed, cancelled };

[[nodiscard]] const char* rts_map_job_kind_name(RtsMapJobKind kind);
[[nodiscard]] const char* rts_map_job_state_name(RtsMapJobState state);
[[nodiscard]] constexpr bool rts_map_job_finished(RtsMapJobState s) {
    return s == RtsMapJobState::done || s == RtsMapJobState::failed || s == RtsMapJobState::cancelled;
}

// What a stale check remembers: the scene's stamp when a source was gathered
// with a given set of settings, and that source's hash. A later check under
// the same stamp compares hashes without gathering.
struct RtsMapCheckEntry {
    std::uint64_t key = 0;
    std::uint64_t stamp = 0;
    std::uint64_t source_hash = 0;
};

class RtsMapJob {
public:
    RtsMapJob(std::uint32_t id, RtsMapJobKind kind, std::string path, std::filesystem::path project_root,
              RtsMapBakeSettings settings, bool use_navmesh, RtsMapTerrainProvider provider);
    ~RtsMapJob(); // stops and waits for a worker still running
    RtsMapJob(const RtsMapJob&) = delete;
    RtsMapJob& operator=(const RtsMapJob&) = delete;

    // Advances the job on the main thread. `fixed_rows` > 0 gathers exactly
    // that many rows per call (reproducible runs, tests); 0 gathers for about
    // 2 ms of wall-clock time.
    void step(entt::registry& registry, std::uint32_t fixed_rows);
    // Stops a job: at once while gathering, at the worker's next check
    // (between stages and every few sectors) while it bakes. Finished jobs
    // are unchanged.
    void cancel();

    [[nodiscard]] std::uint32_t id() const { return id_; }
    [[nodiscard]] RtsMapJobKind kind() const { return kind_; }
    [[nodiscard]] RtsMapJobState state() const { return state_; }
    [[nodiscard]] const std::string& path() const { return path_; }
    [[nodiscard]] std::uint32_t progress_permille() const;
    [[nodiscard]] bool cancel_requested() const { return cancel_requested_; }
    // {id, kind, state, path, progress (0..1), restarts, cancel_requested,
    // result?, error?}
    [[nodiscard]] nlohmann::json report() const;
    // What the finished job found: rts.map.bake's report, or rts.map.status's.
    [[nodiscard]] const nlohmann::json& result() const { return result_; }
    [[nodiscard]] const std::string& error() const { return error_; }
    // What a stale check may reuse once this job is done: the scene's stamp
    // when its source was gathered, and that source's hash.
    [[nodiscard]] std::optional<RtsMapCheckEntry> cache_entry() const;
    // True once, when the job has finished and the table has not yet noted it
    // (a cancel while gathering finishes outside step()).
    [[nodiscard]] bool take_finished() {
        if (reported_ || !rts_map_job_finished(state_)) return false;
        reported_ = true;
        return true;
    }

private:
    struct Loaded {
        std::expected<sim::RtsMap, std::string> map;
        std::string failure_kind; // "not_found", "invalid", "io" for the report
        std::size_t bytes = 0;
    };
    struct Baked {
        std::expected<sim::RtsMap, std::string> map;
        std::size_t bytes = 0;
    };

    void step_loading(entt::registry& registry);
    void step_gathering(entt::registry& registry, std::uint32_t fixed_rows);
    void step_baking();
    void finish_check(const sim::RtsMapSource& source, std::uint64_t stamp);
    void fail(std::string message);

    std::uint32_t id_;
    RtsMapJobKind kind_;
    std::string path_;
    std::filesystem::path root_;
    RtsMapBakeSettings settings_;
    bool use_navmesh_;
    RtsMapTerrainProvider provider_;
    RtsMapJobState state_;
    bool cancel_requested_ = false;
    bool reported_ = false; // take_finished()
    std::uint32_t polls_ = 0;
    std::uint32_t last_restarts_ = 0;
    std::uint32_t gather_permille_ = 0;
    std::uint64_t source_hash_ = 0;
    std::uint64_t stamp_ = 0;
    std::uint64_t cache_key_ = 0;
    std::optional<sim::RtsMap> loaded_map_; // check: the file's map
    std::size_t loaded_bytes_ = 0;
    std::unique_ptr<RtsMapGatherer> gatherer_;
    std::unique_ptr<sim::RtsMapBakeControl> control_;
    std::future<Loaded> load_;
    std::future<Baked> bake_;
    nlohmann::json result_;
    std::string error_;
};

class RtsMapJobs {
public:
    RtsMapJobs() = default;
    RtsMapJobs(const RtsMapJobs&) = delete; // jobs own workers
    RtsMapJobs& operator=(const RtsMapJobs&) = delete;

    static constexpr std::size_t k_keep_finished = 16;
    static constexpr std::size_t k_cache_entries = 8;

    // Rows gathered per frame in a fixed-step run; 0 follows the run
    // (core::async_lockstep(): k_lockstep_rows, otherwise a time budget).
    static constexpr std::uint32_t k_lockstep_rows = 32;
    void set_fixed_rows(std::uint32_t rows) { fixed_rows_ = rows; }
    [[nodiscard]] std::uint32_t rows_per_step() const;

    // Returns the job (null when the table is full of running jobs).
    RtsMapJob* add(RtsMapJobKind kind, std::string path, std::filesystem::path root, RtsMapBakeSettings settings,
                   bool use_navmesh, RtsMapTerrainProvider provider);
    [[nodiscard]] RtsMapJob* find(std::uint32_t id);
    [[nodiscard]] const RtsMapJob* find(std::uint32_t id) const;
    [[nodiscard]] const std::vector<std::unique_ptr<RtsMapJob>>& jobs() const { return jobs_; }
    void step(entt::registry& registry);

    void remember(std::uint64_t key, std::uint64_t stamp, std::uint64_t source_hash);
    [[nodiscard]] std::optional<std::uint64_t> lookup(std::uint64_t key, std::uint64_t stamp) const;

    // The editor asks, the application starts the job (it owns the terrain and
    // the project root): see service_rts_map_requests.
    struct EditorRequest {
        RtsMapJobKind kind = RtsMapJobKind::bake;
        std::string path;
        bool use_navmesh = false;
    };
    std::optional<EditorRequest> editor_request;
    // The editor's job and what the last finished one said, for its panel.
    std::uint32_t editor_job = 0;
    struct LastResult {
        std::string path;
        RtsMapJobKind kind = RtsMapJobKind::bake;
        RtsMapJobState state = RtsMapJobState::done;
        bool stale = false;
        std::string message;
        bool known = false;
    };
    LastResult last;

private:
    std::vector<std::unique_ptr<RtsMapJob>> jobs_;
    std::vector<RtsMapCheckEntry> cache_;
    std::uint32_t next_id_ = 1;
    std::uint32_t fixed_rows_ = 0;
};

// The registry's job table (created on first use).
[[nodiscard]] RtsMapJobs& rts_map_jobs(entt::registry& registry);
// Once per frame, on the main thread, in edit mode and in play.
void step_rts_map_jobs(entt::registry& registry);

// Starts a job: for the editor and the remote methods. `request.path` must
// already be checked (rts_api::check_map_path).
[[nodiscard]] std::expected<std::uint32_t, SimApiError>
start_rts_map_job(entt::registry& registry, RtsMapJobKind kind, std::string path,
                  const std::filesystem::path& project_root, const RtsMapBakeSettings& settings, bool use_navmesh,
                  const RtsMapTerrainProvider& provider);

// What the editor's Simulation section shows for a scene's map path, so the
// panel's logic stays testable without ImGui.
enum class RtsMapBadge : std::uint8_t { unknown, up_to_date, stale, failed };
struct RtsMapPanelView {
    bool has_path = false;   // a .rtsmap path is set
    bool running = false;    // the editor's job (or its request) has not finished
    bool can_start = false;  // Bake / Check may be pressed
    bool can_cancel = false;
    float progress = 0.0F;   // 0..1 while running
    std::string status;      // "Gathering 42 %", "Baking 80 %", ...
    RtsMapBadge badge = RtsMapBadge::unknown;
    std::string message;     // why it is stale or failed
};
[[nodiscard]] RtsMapPanelView rts_map_panel_view(entt::registry& registry, const std::string& path);
// The buttons: ask the application to start the job (it owns the terrain and
// the project root, see WorldRuntime::service_rts_map_jobs) or stop it.
void rts_map_panel_request(entt::registry& registry, RtsMapJobKind kind, const std::string& path,
                           bool use_navmesh);
void rts_map_panel_cancel(entt::registry& registry);

// {id, cancel?} -> the job's report (cancel: true stops it first); {} -> {jobs: [...]}.
[[nodiscard]] SimApiResult rts_map_job(entt::registry& registry, const nlohmann::json& params);

} // namespace engine::scene
