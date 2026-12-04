// The RTS map bake's jobs and status cache (engine/scene/rts_map_jobs.hpp).

#include "engine/scene/rts_map_jobs.hpp"

#include <algorithm>
#include <cstring>
#include <span>
#include <utility>

#include "engine/core/async_lockstep.hpp"
#include "engine/core/xxhash64.hpp"

namespace engine::scene {

namespace {
constexpr std::size_t k_kept_finished_jobs = 16;
constexpr std::size_t k_cache_entries = 8;

template <typename T>
void mix(std::uint64_t& h, const T& value) {
    h = core::xxhash64(std::as_bytes(std::span<const T, 1>(&value, 1)), h);
}
} // namespace

const char* rts_map_job_state_name(RtsMapJobState state) {
    switch (state) {
    case RtsMapJobState::running: return "running";
    case RtsMapJobState::done: return "done";
    case RtsMapJobState::failed: return "failed";
    case RtsMapJobState::cancelled: return "cancelled";
    }
    return "failed";
}

struct RtsMapJobs::Job {
    std::uint32_t id = 0;
    RtsMapJobState state = RtsMapJobState::running;
    std::string path;
    std::uint64_t revision = 0;
    bool uses_navmesh = false;
    sim::RtsMapBakeProgress progress; // written by the worker, read by the main thread
    std::future<std::expected<RtsMapJobOutput, core::Error>> result;
    std::uint32_t polls = 0; // core::async_result_ready
    nlohmann::json report;
    std::string error;
};

RtsMapJobs::RtsMapJobs() = default;

RtsMapJobs::~RtsMapJobs() {
    for (auto& job : jobs_) job->progress.cancel.store(true, std::memory_order_relaxed);
    // The futures' destructors wait for the workers.
}

std::uint32_t RtsMapJobs::start(RtsMapJobWork work, std::string path, std::uint64_t revision, bool uses_navmesh) {
    // Make room: the oldest finished job goes first.
    while (jobs_.size() >= k_kept_finished_jobs) {
        const auto it = std::find_if(jobs_.begin(), jobs_.end(),
                                     [](const auto& j) { return j->state != RtsMapJobState::running; });
        if (it == jobs_.end()) break;
        jobs_.erase(it);
    }
    auto job = std::make_unique<Job>();
    job->id = next_id_++;
    job->path = std::move(path);
    job->revision = revision;
    job->uses_navmesh = uses_navmesh;
    Job* raw = job.get(); // stable: the Job is heap-allocated and outlives its worker
    job->result = std::async(std::launch::async, [raw, work = std::move(work)] { return work(raw->progress); });
    const std::uint32_t id = job->id;
    jobs_.push_back(std::move(job));
    return id;
}

void RtsMapJobs::poll() {
    for (auto& job : jobs_) {
        if (job->state != RtsMapJobState::running || !job->result.valid()) continue;
        if (!core::async_result_ready(job->result, job->polls)) continue;
        auto out = job->result.get();
        if (out) {
            job->state = RtsMapJobState::done;
            job->report = std::move(out->report);
            cache_source_hash(out->cache_key, out->source_hash);
        } else if (job->progress.cancelled() && out.error().message == sim::k_rts_bake_cancelled) {
            job->state = RtsMapJobState::cancelled;
        } else {
            job->state = RtsMapJobState::failed;
            job->error = out.error().message;
        }
    }
}

std::optional<RtsMapJobInfo> RtsMapJobs::info(std::uint32_t id) const {
    for (const auto& job : jobs_) {
        if (job->id != id) continue;
        RtsMapJobInfo out;
        out.id = job->id;
        out.state = job->state;
        out.path = job->path;
        out.revision = job->revision;
        out.uses_navmesh = job->uses_navmesh;
        out.cancel_requested = job->progress.cancelled();
        out.phase = job->progress.phase.load(std::memory_order_relaxed);
        // The worker's progress is wall-clock dependent; a reproducible run
        // shows it only once the job is over.
        if (job->state == RtsMapJobState::running && core::async_lockstep()) {
            out.phase = sim::RtsMapBakeProgress::Phase::gather;
        } else {
            out.rows_done = job->progress.rows_done.load(std::memory_order_relaxed);
            out.rows_total = job->progress.rows_total.load(std::memory_order_relaxed);
        }
        out.report = job->report;
        out.error = job->error;
        return out;
    }
    return std::nullopt;
}

bool RtsMapJobs::cancel(std::uint32_t id) {
    for (auto& job : jobs_) {
        if (job->id != id || job->state != RtsMapJobState::running) continue;
        job->progress.cancel.store(true, std::memory_order_relaxed);
        return true;
    }
    return false;
}

std::size_t RtsMapJobs::running() const {
    return static_cast<std::size_t>(std::count_if(jobs_.begin(), jobs_.end(), [](const auto& j) {
        return j->state == RtsMapJobState::running;
    }));
}

std::uint64_t RtsMapJobs::cache_key(std::uint64_t revision, std::uint32_t width, std::uint32_t height,
                                    sim::FixVec2 origin, const sim::RtsMapBakeParams& params) {
    std::uint64_t h = revision;
    mix(h, width);
    mix(h, height);
    mix(h, origin.x.raw());
    mix(h, origin.y.raw());
    for (const std::uint16_t r : params.class_radius_cm) mix(h, r);
    mix(h, params.max_slope_cm_per_m);
    mix(h, static_cast<std::uint8_t>(params.navmesh ? 1U : 0U));
    return h;
}

std::optional<std::uint64_t> RtsMapJobs::cached_source_hash(std::uint64_t key) const {
    for (const auto& [k, hash] : cache_) {
        if (k == key) return hash;
    }
    return std::nullopt;
}

void RtsMapJobs::cache_source_hash(std::uint64_t key, std::uint64_t source_hash) {
    std::erase_if(cache_, [key](const auto& e) { return e.first == key; });
    cache_.emplace_back(key, source_hash);
    if (cache_.size() > k_cache_entries) cache_.erase(cache_.begin());
}

} // namespace engine::scene
