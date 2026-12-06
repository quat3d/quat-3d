// RTS map bake jobs (engine/scene/rts_map_job.hpp, ROADMAP G21.0b, #611).

#include "engine/scene/rts_map_job.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <utility>

#include <entt/entity/registry.hpp>

#include "engine/core/async_lockstep.hpp"
#include "engine/core/confined_file.hpp"
#include "engine/core/json_fields.hpp"
#include "scene/rts_map_api_internal.hpp"
#include "scene/sim_api_internal.hpp"

namespace engine::scene {

using nlohmann::json;
using namespace sim_api_detail;

namespace {

constexpr std::chrono::microseconds k_gather_budget{2000};
constexpr std::uint32_t k_rows_per_slice = 8; // between clock reads
constexpr std::uint32_t k_gather_share = 300; // permille of a bake job's progress spent gathering

const char* failure_kind_name(SimApiFailure kind) {
    switch (kind) {
    case SimApiFailure::invalid: return "invalid";
    case SimApiFailure::unavailable: return "unavailable";
    case SimApiFailure::not_found: return "not_found";
    case SimApiFailure::io: return "io";
    }
    return "invalid";
}

} // namespace

const char* rts_map_job_kind_name(RtsMapJobKind kind) { return kind == RtsMapJobKind::bake ? "bake" : "check"; }

const char* rts_map_job_state_name(RtsMapJobState state) {
    switch (state) {
    case RtsMapJobState::loading: return "loading";
    case RtsMapJobState::gathering: return "gathering";
    case RtsMapJobState::baking: return "baking";
    case RtsMapJobState::done: return "done";
    case RtsMapJobState::failed: return "failed";
    case RtsMapJobState::cancelled: return "cancelled";
    }
    return "failed";
}

RtsMapJob::RtsMapJob(std::uint32_t id, RtsMapJobKind kind, std::string path, std::filesystem::path project_root,
                     RtsMapBakeSettings settings, bool use_navmesh, RtsMapTerrainProvider provider)
    : id_(id), kind_(kind), path_(std::move(path)), root_(std::move(project_root)), settings_(std::move(settings)),
      use_navmesh_(use_navmesh), provider_(std::move(provider)),
      state_(kind == RtsMapJobKind::check ? RtsMapJobState::loading : RtsMapJobState::gathering) {
    if (kind_ != RtsMapJobKind::check) return;
    // A check starts by reading the file, off the main thread.
    load_ = std::async(std::launch::async, [root = root_, path = path_]() -> Loaded {
        auto bytes = core::read_confined(root, path, rts_api::k_max_file_bytes);
        if (!bytes) {
            const SimApiError e = rts_api::confined_failure(bytes.error(), "rts.map.status.path", path);
            return {std::unexpected(e.message), failure_kind_name(e.kind), 0};
        }
        auto map = sim::parse_rts_map(*bytes);
        if (!map) return {std::unexpected("rts.map.status.path: " + map.error().message), "invalid", 0};
        return {std::move(*map), {}, bytes->size()};
    });
}

RtsMapJob::~RtsMapJob() {
    if (control_) control_->cancel.store(true, std::memory_order_relaxed);
    if (load_.valid()) load_.wait();
    if (bake_.valid()) bake_.wait();
}

void RtsMapJob::fail(std::string message) {
    error_ = std::move(message);
    state_ = RtsMapJobState::failed;
}

void RtsMapJob::cancel() {
    if (rts_map_job_finished(state_) || cancel_requested_) return;
    cancel_requested_ = true;
    if (control_) control_->cancel.store(true, std::memory_order_relaxed);
    // Gathering holds no worker: stop now. Loading and baking land on their
    // next poll and are reported cancelled then.
    if (state_ == RtsMapJobState::gathering) state_ = RtsMapJobState::cancelled;
}

std::uint32_t RtsMapJob::progress_permille() const {
    switch (state_) {
    case RtsMapJobState::loading: return 0;
    case RtsMapJobState::gathering:
        return kind_ == RtsMapJobKind::check ? gather_permille_ : gather_permille_ * k_gather_share / 1000U;
    case RtsMapJobState::baking:
        return k_gather_share + (control_ ? control_->progress.load(std::memory_order_relaxed) : 0U) *
                                    (1000U - k_gather_share) / 1000U;
    case RtsMapJobState::done: return 1000;
    default: return 0;
    }
}

json RtsMapJob::report() const {
    json out{{"id", id_},
             {"kind", rts_map_job_kind_name(kind_)},
             // A cancel waits for the worker's next check: until it lands the job
             // is "cancelling", then "cancelled" (a gathering job stops at once).
             {"state", cancel_requested_ && !rts_map_job_finished(state_) ? "cancelling" : rts_map_job_state_name(state_)},
             {"path", path_},
             {"progress", static_cast<double>(progress_permille()) / 1000.0},
             {"restarts", last_restarts_},
             {"cancel_requested", cancel_requested_}};
    if (state_ == RtsMapJobState::done) out["result"] = result_;
    if (state_ == RtsMapJobState::failed) out["error"] = error_;
    return out;
}

void RtsMapJob::step(entt::registry& registry, std::uint32_t fixed_rows) {
    switch (state_) {
    case RtsMapJobState::loading: step_loading(registry); break;
    case RtsMapJobState::gathering: step_gathering(registry, fixed_rows); break;
    case RtsMapJobState::baking: step_baking(); break;
    default: break;
    }
}

void RtsMapJob::step_loading(entt::registry& /*registry*/) {
    if (!core::async_result_ready(load_, polls_)) return;
    Loaded loaded = load_.get();
    polls_ = 0;
    if (cancel_requested_) {
        state_ = RtsMapJobState::cancelled;
        return;
    }
    if (!loaded.map) return fail(loaded.map.error());
    loaded_bytes_ = loaded.bytes;
    loaded_map_ = std::move(*loaded.map);
    settings_ = rts_api::settings_of(*loaded_map_);
    use_navmesh_ = (loaded_map_->flags & sim::k_rts_map_uses_navmesh) != 0U;
    state_ = RtsMapJobState::gathering;
}

void RtsMapJob::step_gathering(entt::registry& registry, std::uint32_t fixed_rows) {
    if (!provider_) return fail("no terrain source in this build");
    const RtsMapTerrain world = provider_();
    const RtsMapGatherView view{world.tiles, world.navmesh};
    if (use_navmesh_ && (world.navmesh == nullptr || !world.navmesh->valid())) {
        if (kind_ == RtsMapJobKind::check) { // a map that agreed with a navmesh the scene no longer has is stale
            result_ = rts_api::describe(*loaded_map_, path_, loaded_bytes_);
            result_["stale"] = true;
            result_["stale_reason"] = "the map agrees with the navmesh and no navmesh is baked (run nav.bake)";
            state_ = RtsMapJobState::done;
            return;
        }
        return fail("rts.map.bake.navmesh: no navmesh is baked (run nav.bake first)");
    }
    // A check under a stamp it already gathered with needs no gather at all:
    // look before allocating the grids (up to 80 MB at 4096 x 4096).
    if (!gatherer_ && kind_ == RtsMapJobKind::check) {
        const std::uint64_t key = rts_api::settings_key(settings_, use_navmesh_);
        if (const auto cached = rts_map_jobs(registry).lookup(key, rts_map_scene_stamp(registry, view))) {
            result_ = rts_api::describe(*loaded_map_, path_, loaded_bytes_);
            const bool stale = loaded_map_->source_hash != *cached;
            result_["stale"] = stale;
            if (stale) result_["stale_reason"] = "the terrain, colliders or navmesh changed since the bake (rts.map.bake again)";
            state_ = RtsMapJobState::done;
            return;
        }
    }
    if (!gatherer_) {
        RtsMapBakeSettings s = settings_;
        s.navmesh = use_navmesh_ ? world.navmesh : nullptr;
        gatherer_ = std::make_unique<RtsMapGatherer>(s);
        if (auto ok = gatherer_->begin(registry, view); !ok) return fail("rts.map: " + ok.error().message);
    }

    // The first slice compares the scene's stamp; the rest of this frame's
    // budget gathers rows without recomputing it (one thread, one frame: the
    // scene cannot change between the slices).
    bool done = false;
    bool first = true;
    const auto started = std::chrono::steady_clock::now();
    do {
        const std::uint32_t rows = fixed_rows > 0U ? fixed_rows : k_rows_per_slice;
        auto step = first ? gatherer_->step(registry, view, rows) : gatherer_->step_rows(view, rows);
        first = false;
        if (!step) return fail("rts.map: " + step.error().message);
        done = *step;
    } while (!done && fixed_rows == 0U && std::chrono::steady_clock::now() - started < k_gather_budget);
    last_restarts_ = gatherer_->restarts();
    gather_permille_ = gatherer_->progress_permille();
    if (!done) return;

    stamp_ = gatherer_->stamp();
    sim::RtsMapSource source = gatherer_->take();
    gatherer_.reset();
    if (kind_ == RtsMapJobKind::check) return finish_check(source, stamp_);
    control_ = std::make_unique<sim::RtsMapBakeControl>();
    state_ = RtsMapJobState::baking;
    polls_ = 0;
    bake_ = std::async(std::launch::async,
                       [src = std::move(source), ctl = control_.get(), root = root_, path = path_]() mutable -> Baked {
                           auto map = sim::bake_rts_map(src, ctl);
                           if (!map) return {std::unexpected(map.error().message), 0};
                           const std::vector<std::byte> bytes = sim::write_rts_map(*map);
                           if (auto ok = core::write_confined(root, path, bytes); !ok) {
                               return {std::unexpected(rts_api::confined_failure(ok.error(), "rts.map.bake.path", path).message), 0};
                           }
                           return {std::move(*map), bytes.size()};
                       });
}

void RtsMapJob::finish_check(const sim::RtsMapSource& source, std::uint64_t stamp) {
    const std::uint64_t hash = sim::rts_map_source_hash(source);
    result_ = rts_api::describe(*loaded_map_, path_, loaded_bytes_);
    const bool stale = loaded_map_->source_hash != hash;
    result_["stale"] = stale;
    if (stale) result_["stale_reason"] = "the terrain, colliders or navmesh changed since the bake (rts.map.bake again)";
    state_ = RtsMapJobState::done;
    // (the registry's cache is filled by the table, which sees finished jobs)
    source_hash_ = hash;
    stamp_ = stamp;
    cache_key_ = rts_api::settings_key(settings_, use_navmesh_);
}

std::optional<RtsMapCheckEntry> RtsMapJob::cache_entry() const {
    if (state_ != RtsMapJobState::done || cache_key_ == 0U) return std::nullopt;
    return RtsMapCheckEntry{cache_key_, stamp_, source_hash_};
}

void RtsMapJob::step_baking() {
    if (!core::async_result_ready(bake_, polls_)) return;
    Baked baked = bake_.get();
    polls_ = 0;
    if (!baked.map) {
        if (baked.map.error() == sim::k_rts_bake_cancelled || cancel_requested_) {
            state_ = RtsMapJobState::cancelled;
            return;
        }
        return fail(baked.map.error());
    }
    result_ = rts_api::describe(*baked.map, path_, baked.bytes);
    source_hash_ = baked.map->source_hash;
    // The key is of the resolved settings (origin and size the map holds), as a later status computes it.
    cache_key_ = rts_api::settings_key(rts_api::settings_of(*baked.map), (baked.map->flags & sim::k_rts_map_uses_navmesh) != 0U);
    state_ = RtsMapJobState::done;
}

// ---- the table -------------------------------------------------------------

std::uint32_t RtsMapJobs::rows_per_step() const {
    if (fixed_rows_ > 0U) return fixed_rows_;
    return core::async_lockstep() ? k_lockstep_rows : 0U;
}

RtsMapJob* RtsMapJobs::add(RtsMapJobKind kind, std::string path, std::filesystem::path root,
                           RtsMapBakeSettings settings, bool use_navmesh, RtsMapTerrainProvider provider) {
    // Forget the oldest finished jobs; refuse when only running ones remain.
    while (jobs_.size() >= k_keep_finished) {
        const auto it = std::find_if(jobs_.begin(), jobs_.end(), [](const auto& j) { return rts_map_job_finished(j->state()); });
        if (it == jobs_.end()) return nullptr;
        jobs_.erase(it);
    }
    jobs_.push_back(std::make_unique<RtsMapJob>(next_id_++, kind, std::move(path), std::move(root),
                                                std::move(settings), use_navmesh, std::move(provider)));
    return jobs_.back().get();
}

RtsMapJob* RtsMapJobs::find(std::uint32_t id) {
    for (const auto& j : jobs_) {
        if (j->id() == id) return j.get();
    }
    return nullptr;
}

const RtsMapJob* RtsMapJobs::find(std::uint32_t id) const {
    for (const auto& j : jobs_) {
        if (j->id() == id) return j.get();
    }
    return nullptr;
}

void RtsMapJobs::step(entt::registry& registry) {
    const std::uint32_t rows = rows_per_step();
    for (const auto& job : jobs_) {
        job->step(registry, rows);
        if (!job->take_finished()) continue;
        // Just finished: remember what a later check can reuse, and tell the editor.
        if (job->state() == RtsMapJobState::done) {
            const json& r = job->result();
            last = {job->path(), job->kind(), job->state(), r.value("stale", false), r.value("stale_reason", std::string{}), true};
        } else {
            last = {job->path(), job->kind(), job->state(), false, job->error(), false};
        }
        if (const auto entry = job->cache_entry()) remember(entry->key, entry->stamp, entry->source_hash);
    }
}

void RtsMapJobs::remember(std::uint64_t key, std::uint64_t stamp, std::uint64_t source_hash) {
    for (RtsMapCheckEntry& e : cache_) {
        if (e.key == key) {
            e.stamp = stamp;
            e.source_hash = source_hash;
            return;
        }
    }
    if (cache_.size() >= k_cache_entries) cache_.erase(cache_.begin());
    cache_.push_back({key, stamp, source_hash});
}

std::optional<std::uint64_t> RtsMapJobs::lookup(std::uint64_t key, std::uint64_t stamp) const {
    for (const RtsMapCheckEntry& e : cache_) {
        if (e.key == key && e.stamp == stamp) return e.source_hash;
    }
    return std::nullopt;
}

RtsMapJobs& rts_map_jobs(entt::registry& registry) {
    if (auto* jobs = registry.ctx().find<RtsMapJobs>()) return *jobs;
    return registry.ctx().emplace<RtsMapJobs>();
}

void step_rts_map_jobs(entt::registry& registry) {
    if (auto* jobs = registry.ctx().find<RtsMapJobs>()) jobs->step(registry);
}

std::expected<std::uint32_t, SimApiError>
start_rts_map_job(entt::registry& registry, RtsMapJobKind kind, std::string path,
                  const std::filesystem::path& project_root, const RtsMapBakeSettings& settings, bool use_navmesh,
                  const RtsMapTerrainProvider& provider) {
    if (!provider) return fail(SimApiFailure::unavailable, "no terrain source in this build");
    if (kind == RtsMapJobKind::bake) {
        // Two bakes writing one file would race for the last rename; a check may run beside a bake
        // (writes replace the file whole, so a read sees the old map or the new one).
        for (const auto& other : rts_map_jobs(registry).jobs()) {
            if (other->kind() == RtsMapJobKind::bake && other->path() == path && !rts_map_job_finished(other->state())) {
                return invalid("rts.map.bake.path: job " + std::to_string(other->id()) + " is already baking '" + path +
                               "' (wait for it or cancel it with rts.map.job)");
            }
        }
    }
    RtsMapJob* job = rts_map_jobs(registry).add(kind, std::move(path), project_root, settings, use_navmesh, provider);
    if (job == nullptr) return invalid("rts.map: too many jobs are running (cancel one with rts.map.job)");
    return job->id();
}

SimApiResult rts_map_start_job(entt::registry& registry, RtsMapJobKind kind, const rts_api::BakeRequest& request,
                               const std::filesystem::path& project_root, const RtsMapTerrainProvider& provider) {
    auto id = start_rts_map_job(registry, kind, request.path, project_root, request.settings, request.use_navmesh,
                                provider);
    if (!id) return std::unexpected(id.error());
    return json{{"job", *id}, {"kind", rts_map_job_kind_name(kind)}, {"state", rts_map_job_state_name(rts_map_jobs(registry).find(*id)->state())}};
}

SimApiResult rts_map_check_report(entt::registry& registry, const sim::RtsMap& map, json out,
                                  const RtsMapTerrain& world) {
    RtsMapBakeSettings settings = rts_api::settings_of(map);
    const bool needs_navmesh = (map.flags & sim::k_rts_map_uses_navmesh) != 0U;
    if (needs_navmesh) {
        if (world.navmesh == nullptr || !world.navmesh->valid()) {
            out["stale"] = true;
            out["stale_reason"] = "the map agrees with the navmesh and no navmesh is baked (run nav.bake)";
            return out;
        }
        settings.navmesh = world.navmesh;
    }
    RtsMapJobs& jobs = rts_map_jobs(registry);
    const std::uint64_t key = rts_api::settings_key(settings, needs_navmesh);
    const std::uint64_t stamp = rts_map_scene_stamp(registry, {world.tiles, world.navmesh});
    std::uint64_t source_hash = 0;
    if (const auto cached = jobs.lookup(key, stamp)) {
        source_hash = *cached; // the scene reads the same as when this was gathered: no gather
    } else {
        auto source = gather_rts_map_source(registry, world.tiles, settings);
        if (!source) {
            out["stale"] = true;
            out["stale_reason"] = source.error().message;
            return out;
        }
        source_hash = sim::rts_map_source_hash(*source);
        jobs.remember(key, stamp, source_hash);
    }
    const bool stale = map.source_hash != source_hash;
    out["stale"] = stale;
    if (stale) out["stale_reason"] = "the terrain, colliders or navmesh changed since the bake (rts.map.bake again)";
    return out;
}

RtsMapPanelView rts_map_panel_view(entt::registry& registry, const std::string& path) {
    RtsMapPanelView v;
    v.has_path = path.size() > 7 && path.ends_with(".rtsmap");
    const RtsMapJobs* jobs = registry.ctx().find<RtsMapJobs>();
    if (jobs == nullptr) {
        v.can_start = v.has_path;
        return v;
    }
    const RtsMapJob* job = jobs->editor_job != 0U ? jobs->find(jobs->editor_job) : nullptr;
    const bool requested = jobs->editor_request.has_value();
    v.running = requested || (job != nullptr && !rts_map_job_finished(job->state()));
    v.can_start = v.has_path && !v.running;
    v.can_cancel = v.running && job != nullptr && !job->cancel_requested();
    if (v.running) {
        v.progress = job != nullptr ? static_cast<float>(job->progress_permille()) / 1000.0F : 0.0F;
        const char* what = job != nullptr ? rts_map_job_state_name(job->state()) : "starting";
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%s %d %%", what, static_cast<int>(v.progress * 100.0F + 0.5F));
        v.status = buf;
        if (job != nullptr && job->cancel_requested()) v.status += " (cancelling)";
    }
    // What the last finished job found, for this path.
    if (jobs->last.path == path) {
        if (jobs->last.state == RtsMapJobState::done) {
            v.badge = jobs->last.kind == RtsMapJobKind::bake || !jobs->last.stale ? RtsMapBadge::up_to_date : RtsMapBadge::stale;
            if (jobs->last.stale) v.message = jobs->last.message;
        } else if (jobs->last.state == RtsMapJobState::failed) {
            v.badge = RtsMapBadge::failed;
            v.message = jobs->last.message;
        } // cancelled: unknown again
    }
    return v;
}

void rts_map_panel_request(entt::registry& registry, RtsMapJobKind kind, const std::string& path, bool use_navmesh) {
    RtsMapJobs& jobs = rts_map_jobs(registry);
    if (jobs.editor_request) return; // one request at a time
    if (const RtsMapJob* job = jobs.find(jobs.editor_job); job != nullptr && !rts_map_job_finished(job->state())) return;
    jobs.editor_request = RtsMapJobs::EditorRequest{kind, path, use_navmesh};
}

void rts_map_panel_cancel(entt::registry& registry) {
    RtsMapJobs& jobs = rts_map_jobs(registry);
    jobs.editor_request.reset();
    if (RtsMapJob* job = jobs.find(jobs.editor_job)) job->cancel();
}

SimApiResult rts_map_job(entt::registry& registry, const json& params) {
    core::JsonFields f(params, "rts.map.job");
    std::uint32_t id = 0;
    bool cancel = false;
    const bool has_id = f.has("id");
    f.integer("id", id, 1, 0xFFFFFFFFLL).boolean("cancel", cancel);
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    RtsMapJobs& jobs = rts_map_jobs(registry);
    if (!has_id) {
        if (cancel) return invalid("rts.map.job.cancel: give the job's id");
        json list = json::array();
        for (const auto& j : jobs.jobs()) list.push_back(j->report());
        return json{{"jobs", std::move(list)}};
    }
    RtsMapJob* job = jobs.find(id);
    if (job == nullptr) {
        return fail(SimApiFailure::not_found, "rts.map.job.id: no job " + std::to_string(id) +
                                                 " (finished jobs are kept: the last " +
                                                 std::to_string(RtsMapJobs::k_keep_finished) + ")");
    }
    if (cancel) job->cancel();
    return job->report();
}

} // namespace engine::scene
