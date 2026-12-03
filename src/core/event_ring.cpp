// Engine event ring — see include/engine/core/event_ring.hpp.

#include "engine/core/event_ring.hpp"

#include <algorithm>
#include <random>

#include "engine/core/log.hpp"

namespace engine::core {

std::string_view to_string(EventKind kind) {
    switch (kind) {
    case EventKind::contact_added:
        return "contact_added";
    case EventKind::contact_removed:
        return "contact_removed";
    case EventKind::trigger_enter:
        return "trigger_enter";
    case EventKind::trigger_exit:
        return "trigger_exit";
    case EventKind::entity_created:
        return "entity_created";
    case EventKind::entity_destroyed:
        return "entity_destroyed";
    case EventKind::component_changed:
        return "component_changed";
    case EventKind::scene_changed:
        return "scene_changed";
    case EventKind::scene_loaded:
        return "scene_loaded";
    case EventKind::selection_changed:
        return "selection_changed";
    case EventKind::script_error:
        return "script_error";
    case EventKind::play_started:
        return "play_started";
    case EventKind::play_stopped:
        return "play_stopped";
    case EventKind::sim_paused:
        return "sim_paused";
    case EventKind::sim_resumed:
        return "sim_resumed";
    case EventKind::bt_status:
        return "bt_status";
    case EventKind::script_stopped:
        return "script_stopped";
    case EventKind::script_changed:
        return "script_changed";
    case EventKind::shader_changed:
        return "shader_changed";
    }
    return "unknown";
}

namespace {

[[nodiscard]] std::uint64_t random_run_id() {
    std::random_device rd;
    const std::uint64_t id = (std::uint64_t{rd()} << 32U) ^ rd();
    return id == 0 ? 1 : id;
}

} // namespace

EventRing::EventRing(std::size_t capacity)
    : capacity_(std::max<std::size_t>(capacity, 1)), run_id_(random_run_id()) {}

std::uint64_t EventRing::push(Event event) {
    event.seq = next_seq_++;
    event.log_time_s = log_ring().now_s();
    if (events_.size() == capacity_) events_.pop_front();
    events_.push_back(event);
    return event.seq;
}

void EventRing::drop(std::uint64_t count) {
    next_seq_ += count;
}

EventQueryResult EventRing::query(std::uint64_t since, std::size_t max) const {
    EventQueryResult out;
    out.last_seq = next_seq_ - 1;
    out.oldest_seq = events_.empty() ? 0 : events_.front().seq;
    if (since > out.last_seq) since = 0; // a cursor from a previous engine run
    const auto first = std::upper_bound(
        events_.begin(), events_.end(), since,
        [](std::uint64_t s, const Event& e) { return s < e.seq; });
    for (auto it = first; it != events_.end() && out.events.size() < max; ++it) {
        out.events.push_back(*it);
    }
    const std::size_t available = static_cast<std::size_t>(events_.end() - first);
    out.more = available > out.events.size();
    if (!out.more) {
        out.cursor = out.last_seq;
    } else {
        out.cursor = out.events.empty() ? since : out.events.back().seq; // max == 0: nothing read
    }
    out.dropped = out.cursor - since - out.events.size();
    return out;
}

std::uint64_t EventRing::last_seq() const {
    return next_seq_ - 1;
}

std::size_t EventRing::size() const {
    return events_.size();
}

EventRing& event_ring() {
    static EventRing ring;
    return ring;
}

EventRing& scene_event_ring() {
    static EventRing ring;
    return ring;
}

bool is_scene_event(EventKind kind) {
    return static_cast<std::uint8_t>(kind) >= static_cast<std::uint8_t>(EventKind::entity_created);
}

} // namespace engine::core
