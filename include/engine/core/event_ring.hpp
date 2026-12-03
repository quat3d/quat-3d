#pragma once

// Engine event ring (ROADMAP A10.1).
//
// EventRing is a fixed-capacity buffer of the most recent gameplay events,
// each tagged with a monotonically increasing sequence number so a reader
// (the remote-control `events.poll` method) can tail it incrementally:
// "everything after seq N". When full, the oldest event is overwritten.
// Events lost before they were recorded (a producer's own buffer overflowed)
// still consume sequence numbers through drop(), so a reader learns about
// every gap: `dropped` counts the sequence numbers after its cursor that it
// can no longer read, whatever the reason.
//
// Two rings, so one family's traffic never evicts the other's events or
// counts as the other's `dropped` (A11.2): event_ring() holds physics
// contacts and trigger overlaps (the physics world collects them lock-free
// on its worker threads and the frame loop pushes them after each
// simulation update); scene_event_ring() holds scene changes (the scene's
// SceneChangeLog, coalesced and flushed once per frame,
// engine/scene/scene_changes.hpp). Each ring has a random run id, so a
// reader can tell an engine restart from a quiet ring. Main thread only: the producers and the
// one consumer (events.poll, served from the remote poll) all run there, so
// it takes no lock (CLAUDE.md: no engine-level mutexes on hot paths).

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <string_view>
#include <vector>

namespace engine::core {

enum class EventKind : std::uint8_t {
    // Physics (A10.1).
    contact_added,
    contact_removed,
    trigger_enter,
    trigger_exit,
    // Scene changes (A11.2), at most one per entity and frame.
    entity_created,
    entity_destroyed,
    component_changed, // `components` says which, 0 = not known (editor edits)
    scene_changed,     // too many entity changes in one frame: re-read everything
    scene_loaded,      // a scene file was loaded or Play / Stop swapped worlds
    selection_changed, // entity_a = the editor selection (no_entity: none)
    // Project files (A11.2), changed through the engine.
    script_changed,
    shader_changed,
    // Gameplay state (A14.2, #330).
    script_error,  // entity_a's script stopped; `components` = the debug.log line holding why
    play_started,  // play mode began (Play)
    play_stopped,  // play mode ended (Stop)
    sim_paused,    // the simulation clock paused (debug.pause)
    sim_resumed,   // ... and resumed
    bt_status,     // entity_a's behaviour tree root changed status; `components` = BtStatus
    script_stopped, // a script breakpoint or watch stopped the game (#331); `components` = stop id
};

// Number of EventKind values (keep in step with the enum).
inline constexpr std::size_t k_event_kind_count = 19;

[[nodiscard]] std::string_view to_string(EventKind kind);

struct Event {
    static constexpr std::uint32_t no_entity = 0xFFFFFFFFU;

    std::uint64_t        seq = 0; // assigned by push(); 1-based, increasing, never reused
    EventKind            kind = EventKind::contact_added;
    double               time_s = 0.0; // simulated time of the producing world, seconds
    // When it was recorded, on the log ring's clock (LogLine::time_s): what
    // debug.trace merges log lines and events of both rings by. Set by push().
    double               log_time_s = 0.0;
    std::uint32_t        entity_a = no_entity; // trigger events: the trigger volume
    std::uint32_t        entity_b = no_entity;
    std::array<float, 3> point{};  // world space (contact_added, trigger_enter)
    std::array<float, 3> normal{}; // from a towards b (contact_added)
    float                impulse = 0.0F; // estimated impact impulse, N*s (contact_added)
    // component_changed: bit i = scene::component_infos()[i] (bit 63 also
    // stands for every component past 62); scene_changed: entities changed;
    // script_error: the log line's seq; bt_status: the root's BtStatus;
    // script_stopped: the stop's id (script.debug).
    std::uint64_t        components = 0;
};

struct EventQueryResult {
    std::vector<Event> events; // oldest first
    // Pass as the next `since`: every sequence number up to it was examined.
    std::uint64_t cursor = 0;
    // Sequence numbers in (since, cursor] that could not be returned: they
    // were overwritten before this read or never recorded (producer overflow).
    std::uint64_t dropped = 0;
    // `max` was reached before the newest event; call again from cursor.
    bool          more = false;
    std::uint64_t oldest_seq = 0; // oldest retained event (0 when empty)
    std::uint64_t last_seq = 0;   // newest sequence number handed out
};

class EventRing {
public:
    static constexpr std::size_t default_capacity = 8192;

    explicit EventRing(std::size_t capacity = default_capacity);
    EventRing(const EventRing&) = delete;
    EventRing& operator=(const EventRing&) = delete;

    // Records `event` (its seq is assigned here) and returns the sequence number.
    std::uint64_t push(Event event);
    // `count` events were lost before they could be recorded: their sequence
    // numbers are consumed so readers see the gap.
    void drop(std::uint64_t count);

    // Events with seq > since, oldest first, at most `max`. A `since` beyond
    // the newest sequence number (a cursor from before an engine restart)
    // reads from the oldest retained event.
    [[nodiscard]] EventQueryResult query(std::uint64_t since, std::size_t max) const;

    [[nodiscard]] std::uint64_t last_seq() const;
    [[nodiscard]] std::size_t   size() const;
    [[nodiscard]] std::size_t   capacity() const { return capacity_; }
    // Random per ring instance (so per engine run): a reader whose cursor
    // came from another run must start again.
    [[nodiscard]] std::uint64_t run_id() const { return run_id_; }

private:
    const std::size_t  capacity_;
    const std::uint64_t run_id_;
    std::deque<Event>  events_;
    std::uint64_t      next_seq_ = 1;
};

// The process-wide physics ring (created on first use; main thread only).
[[nodiscard]] EventRing& event_ring();
// The process-wide scene-change ring (created on first use; main thread only).
[[nodiscard]] EventRing& scene_event_ring();

// Whether `kind` is a scene event (scene_event_ring()) rather than physics.
[[nodiscard]] bool is_scene_event(EventKind kind);

} // namespace engine::core
