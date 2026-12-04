#pragma once

// The RTS map bake's thread-pool jobs (ROADMAP G21.0b.3, issue #611): a bake
// runs as a std::async worker (the engine's worker pattern, see
// core/async_lockstep.hpp) on a snapshot of the scene, reports progress by
// sector row, can be cancelled, and is looked up by a job id. Also the
// per-scene-revision cache that keeps rts.map.status cheap.
//
// Threading: everything here is main-thread, except the work function a job
// runs (it reads only its own snapshot and writes only to its progress).
// poll() is called once per frame; it takes a finished worker's result. In a
// reproducible run (core::async_lockstep(), a fixed frame time) it takes it
// on the second poll after the start, blocking for the worker, so the frame
// a script sees a job finish on does not depend on how fast the worker was
// (issue #529, #613); progress then reads 0 until the job finishes.

#include <cstdint>
#include <expected>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "engine/core/error.hpp"
#include "engine/sim/rts_map.hpp"

namespace engine::scene {

// What a finished bake hands back: its report, and the hash of the integer
// sources it gathered under `cache_key` (RtsMapJobs::cache_key), which poll()
// stores for rts.map.status.
struct RtsMapJobOutput {
    nlohmann::json report;
    std::uint64_t cache_key = 0;
    std::uint64_t source_hash = 0;
};

// Runs on the worker. Reports through `progress` and stops at the next row
// once it is cancelled, by returning an error that says sim::k_rts_bake_cancelled.
using RtsMapJobWork = std::function<std::expected<RtsMapJobOutput, core::Error>(sim::RtsMapBakeProgress& progress)>;

enum class RtsMapJobState : std::uint8_t { running, done, failed, cancelled };

[[nodiscard]] const char* rts_map_job_state_name(RtsMapJobState state);

struct RtsMapJobInfo {
    std::uint32_t id = 0;
    RtsMapJobState state = RtsMapJobState::running;
    std::string path;
    std::uint64_t revision = 0; // the scene revision the job baked
    bool uses_navmesh = false;
    bool cancel_requested = false;
    sim::RtsMapBakeProgress::Phase phase = sim::RtsMapBakeProgress::Phase::gather;
    std::uint32_t rows_done = 0;
    std::uint32_t rows_total = 0;
    nlohmann::json report; // done: the bake's report
    std::string error;     // failed: why
};

class RtsMapJobs {
public:
    RtsMapJobs();
    ~RtsMapJobs(); // cancels and waits for running jobs

    RtsMapJobs(const RtsMapJobs&) = delete;
    RtsMapJobs& operator=(const RtsMapJobs&) = delete;

    // Starts `work` on a worker; returns its id (1, 2, ...). `revision` is
    // the scene revision the work's snapshot was taken at.
    [[nodiscard]] std::uint32_t start(RtsMapJobWork work, std::string path, std::uint64_t revision, bool uses_navmesh);

    // Takes the results of workers that are done (see the header comment).
    void poll();

    // The job's state, or nullopt for an id that was never issued or has been
    // dropped (the last 16 finished jobs are kept).
    [[nodiscard]] std::optional<RtsMapJobInfo> info(std::uint32_t id) const;

    // Asks a running job to stop at its next row; the job reads `cancelled`
    // once its worker has. False for an unknown or finished job.
    bool cancel(std::uint32_t id);

    // Jobs that are still running.
    [[nodiscard]] std::size_t running() const;

    // The key rts.map.status looks its cached source hash up by: the scene
    // revision and what the gather was asked for.
    [[nodiscard]] static std::uint64_t cache_key(std::uint64_t revision, std::uint32_t width, std::uint32_t height,
                                                 sim::FixVec2 origin, const sim::RtsMapBakeParams& params);
    [[nodiscard]] std::optional<std::uint64_t> cached_source_hash(std::uint64_t key) const;
    void cache_source_hash(std::uint64_t key, std::uint64_t source_hash);

private:
    struct Job;
    std::vector<std::unique_ptr<Job>> jobs_;
    std::vector<std::pair<std::uint64_t, std::uint64_t>> cache_; // (key, source hash), newest last
    std::uint32_t next_id_ = 1;
};

} // namespace engine::scene
