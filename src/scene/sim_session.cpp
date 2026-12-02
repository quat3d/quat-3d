// The simulation session of a playing scene (engine/scene/sim_session.hpp).

#include "engine/scene/sim_session.hpp"

#include <algorithm>
#include <cassert>
#include <string>

#include <glm/gtc/matrix_transform.hpp>

#include "engine/core/profile.hpp"
#include "engine/scene/components.hpp"
#include "engine/sim/convert.hpp"

namespace engine::scene {

namespace {

struct SimSessionSlot {
    std::unique_ptr<SimSession> session;
};

glm::vec2 ground(sim::FixVec2 p) { return {sim::to_float(p.x), sim::to_float(p.y)}; }

// Facing a (from +X toward +Z) is a yaw of -a about +Y.
float yaw_of(sim::Angle16 a) { return -sim::to_radians(a); }

float lerp_angle(float a, float b, float t) {
    constexpr float k_pi = 3.14159265358979F;
    float d = b - a;
    while (d > k_pi) d -= 2.0F * k_pi;
    while (d < -k_pi) d += 2.0F * k_pi;
    return a + d * t;
}

} // namespace

SimSession::SimSession(const SimWorldSettings& settings)
    : settings_(settings),
      world_({.seed = settings.seed, .tick_hz = settings.tick_hz}),
      scheduler_(world_.tick_hz()) {}

bool SimSession::tick_once() {
    if (!replaying_) {
        world_.step();
        return true;
    }
    // A replay that ends (or fails) pauses the simulation on its last tick,
    // so the state it reached can be inspected; sim.pause resumes it live.
    auto stepped = player_.step(world_);
    if (!stepped || !*stepped) {
        if (!stepped) replay_error_ = stepped.error();
        replaying_ = false;
        scheduler_.set_paused(true);
        return false;
    }
    if (player_.finished(world_)) {
        // The last recorded tick ran: stop this batch here too, so the
        // replay's end state is what the caller sees.
        replaying_ = false;
        scheduler_.set_paused(true);
        return false;
    }
    return true;
}

void SimSession::remember_poses() {
    const sim::UnitTable& u = world_.units();
    before_last_tick_.resize(u.size());
    for (std::size_t i = 0; i < u.size(); ++i) {
        before_last_tick_[i] = Pose{u.id[i], ground(u.pos[i]), yaw_of(u.facing[i])};
    }
}

void SimSession::run_ticks(entt::registry& registry, std::uint32_t ticks) {
    QUAT_ZONE_N("sim.ticks");
    for (std::uint32_t i = 0; i < ticks; ++i) {
        if (i + 1U == ticks) remember_poses();
        if (!tick_once()) break;
    }
    sync_mirror(registry);
    present(registry);
}

void SimSession::frame(entt::registry& registry, std::int64_t real_us) {
    const std::uint32_t due = scheduler_.advance(real_us);
    if (due > 0U) {
        run_ticks(registry, due);
    } else {
        sync_mirror(registry); // units created before the first tick, a load
        present(registry);
    }
}

entt::entity SimSession::entity_of(sim::SimId id) const {
    const auto it = std::lower_bound(mirror_.begin(), mirror_.end(), id,
                                     [](const auto& m, sim::SimId v) { return m.first < v; });
    return it != mirror_.end() && it->first == id ? it->second : entt::null;
}

void SimSession::sync_mirror(entt::registry& registry) {
    const sim::UnitTable& u = world_.units();
    std::vector<std::pair<sim::SimId, entt::entity>> next;
    next.reserve(u.size());
    std::size_t m = 0;
    std::size_t b = 0;
    for (std::size_t i = 0; i < u.size(); ++i) {
        // Mirrors of units removed since the last sync.
        for (; m < mirror_.size() && mirror_[m].first < u.id[i]; ++m) {
            if (registry.valid(mirror_[m].second)) registry.destroy(mirror_[m].second);
        }
        entt::entity e = entt::null;
        if (m < mirror_.size() && mirror_[m].first == u.id[i] && registry.valid(mirror_[m].second)) {
            e = mirror_[m].second;
            ++m;
        } else {
            if (m < mirror_.size() && mirror_[m].first == u.id[i]) ++m; // destroyed from outside
            e = registry.create();
            registry.emplace<SimUnitView>(e, u.id[i].value);
            registry.emplace<Name>(e, std::string(world_.defs().name(u.def[i])) + "#" + std::to_string(u.id[i].value));
            registry.emplace<Transform>(e);
        }
        const glm::vec2 pos = ground(u.pos[i]);
        const float yaw = yaw_of(u.facing[i]);
        while (b < before_last_tick_.size() && before_last_tick_[b].id < u.id[i]) ++b;
        const bool ticked = b < before_last_tick_.size() && before_last_tick_[b].id == u.id[i];
        const SimPose* had = registry.try_get<SimPose>(e);
        if (ticked) {
            registry.emplace_or_replace<SimPose>(e, SimPose{before_last_tick_[b].pos, pos, before_last_tick_[b].yaw, yaw});
        } else if (had == nullptr || had->curr != pos || had->curr_yaw != yaw) {
            // New, or moved without a tick (a load, a replay's start): no
            // motion to interpolate.
            registry.emplace_or_replace<SimPose>(e, SimPose{pos, pos, yaw, yaw});
        } // else: no tick ran since the last sync; keep interpolating.
        next.emplace_back(u.id[i], e);
    }
    for (; m < mirror_.size(); ++m) {
        if (registry.valid(mirror_[m].second)) registry.destroy(mirror_[m].second);
    }
    mirror_ = std::move(next);
    before_last_tick_.clear();
}

void SimSession::present(entt::registry& registry) const {
    const float alpha = sim::to_float(scheduler_.alpha());
    for (const auto& [id, e] : mirror_) {
        if (!registry.valid(e)) continue;
        const SimPose* pose = registry.try_get<SimPose>(e);
        Transform* t = registry.try_get<Transform>(e);
        if (pose == nullptr || t == nullptr) continue;
        const glm::vec2 p = glm::mix(pose->prev, pose->curr, alpha);
        const float yaw = lerp_angle(pose->prev_yaw, pose->curr_yaw, alpha);
        t->local = glm::rotate(glm::translate(glm::mat4(1.0F), glm::vec3(p.x, 0.0F, p.y)), yaw, glm::vec3(0.0F, 1.0F, 0.0F));
        t->world = t->local;
    }
}

void SimSession::clear_mirror(entt::registry& registry) {
    for (const auto& [id, e] : mirror_) {
        const SimUnitView* v = registry.valid(e) ? registry.try_get<SimUnitView>(e) : nullptr;
        if (v != nullptr && v->sim_id == id.value) registry.destroy(e);
    }
    mirror_.clear();
}

std::expected<void, core::Error> SimSession::begin_replay(entt::registry& registry, sim::Replay replay) {
    // Everything a refused replay must leave as it was: the world (load() is
    // all or nothing, and a header that disagrees with its snapshot is
    // refused before loading, so the world and its hash history are
    // untouched; the restore below is a backstop that would restart the
    // history at the current tick), the pending commands, and a replay
    // already playing, which keeps its player: the new one starts in a local
    // player and replaces it only on success.
    const std::vector<std::byte> live_state = world_.save();
    const std::vector<std::byte> live_pending = world_.save_pending();
    sim::ReplayPlayer next;
    if (auto ok = next.begin(world_, std::move(replay)); !ok) {
        if (world_.save() != live_state) {
            [[maybe_unused]] const auto state = world_.load(live_state);
            [[maybe_unused]] const auto pending = world_.load_pending(live_pending);
            assert(state.has_value() && pending.has_value() && "the live state always loads back");
        }
        return ok;
    }
    player_ = std::move(next);
    replay_error_.reset();
    replaying_ = true;
    replayed_ = true;
    scheduler_.reset();
    sync_mirror(registry);
    present(registry);
    return {};
}

std::optional<SimSession::ReplayOutcome> SimSession::last_replay() const {
    if (!replayed_ || replaying_) return std::nullopt;
    return ReplayOutcome{player_.check(), player_.replay().end_tick(), replay_error_};
}

std::expected<sim::ReplayCheck, core::Error>
SimSession::run_replay(entt::registry& registry, std::optional<std::uint32_t> until_tick, bool stop_at_mismatch) {
    while (replaying_ && !player_.finished(world_)) {
        if (until_tick && world_.tick() >= *until_tick) break;
        if (stop_at_mismatch && player_.check().first_mismatch) break;
        (void)tick_once();
    }
    if (player_.finished(world_)) replaying_ = false;
    sync_mirror(registry);
    present(registry);
    if (replay_error_) return std::unexpected(*replay_error_);
    return player_.check();
}

SimSession* find_sim_session(entt::registry& registry) {
    auto* slot = registry.ctx().find<SimSessionSlot>();
    return slot != nullptr ? slot->session.get() : nullptr;
}

const SimSession* find_sim_session(const entt::registry& registry) {
    const auto* slot = registry.ctx().find<SimSessionSlot>();
    return slot != nullptr ? slot->session.get() : nullptr;
}

SimSession& start_sim_session(entt::registry& registry, const SimWorldSettings& settings) {
    stop_sim_session(registry);
    auto& slot = registry.ctx().emplace<SimSessionSlot>();
    slot.session = std::make_unique<SimSession>(settings);
    return *slot.session;
}

void stop_sim_session(entt::registry& registry) {
    auto* slot = registry.ctx().find<SimSessionSlot>();
    if (slot == nullptr || !slot->session) return;
    slot->session->clear_mirror(registry);
    slot->session.reset();
}

bool start_sim_if_configured(entt::registry& registry) {
    const auto view = registry.view<const SimWorldSettings>();
    if (view.begin() == view.end()) return false;
    // The first sim_world component in entity order (a scene has one).
    entt::entity first = entt::null;
    for (const entt::entity e : view) {
        if (first == entt::null || e < first) first = e;
    }
    start_sim_session(registry, view.get<const SimWorldSettings>(first));
    return true;
}

} // namespace engine::scene
