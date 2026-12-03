#pragma once

// Simulation replays (ROADMAP G21.0, docs/design/rts.md §9.4, §9.5): a
// snapshot of the state where recording started, the commands applied
// after it (in application order) and the state hash after every tick.
// Playing one back loads the snapshot and feeds each command just before
// its tick; with verification on, the first tick whose hash differs is
// reported, which makes every replay a determinism regression test.
//
// Simulation-only (the owner's decision, §18 Q6): no camera, selection or
// UI tracks. The world that plays a replay must register the same command
// kinds, systems and state blocks as the one that recorded it.
//
// File layout (little-endian): u32 magic "QRPL", u16 version, header
// (strings engine_version and label, u64 seed, u32 tick_hz, u32 start_tick,
// u64 start_hash), u32 snapshot length + snapshot (SimWorld::save()), then
// records: tag 1 = a command (engine/sim/command.hpp's encoding), tag 2 =
// the hash after a tick (u32 tick, u64 hash), tag 0 = the end. Replay files
// are untrusted: parse_replay checks every length and order rule.

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "engine/core/error.hpp"
#include "engine/sim/command.hpp"

namespace engine::sim {

class SimWorld;

struct ReplayHeader {
    std::string engine_version; // informational
    std::string label;          // e.g. the scene path
    std::uint64_t seed = 0;
    std::uint32_t tick_hz = 20;
    std::uint32_t start_tick = 0;
    std::uint64_t start_hash = 0; // the snapshot's hash

    friend bool operator==(const ReplayHeader&, const ReplayHeader&) = default;
};

struct ReplayTick {
    std::uint32_t tick = 0;
    std::uint64_t hash = 0;

    friend bool operator==(const ReplayTick&, const ReplayTick&) = default;
};

struct Replay {
    static constexpr std::size_t k_max_snapshot = std::size_t{256} << 20U;
    static constexpr std::size_t k_max_label = 1024;

    ReplayHeader header;
    std::vector<std::byte> snapshot;
    std::vector<Command> commands; // application order
    std::vector<ReplayTick> ticks; // start_tick + 1, + 2, ... consecutively

    // The last recorded tick (start_tick when nothing was recorded).
    [[nodiscard]] std::uint32_t end_tick() const { return ticks.empty() ? header.start_tick : ticks.back().tick; }

    friend bool operator==(const Replay&, const Replay&) = default;
};

[[nodiscard]] std::vector<std::byte> write_replay(const Replay& replay);
[[nodiscard]] std::expected<Replay, core::Error> parse_replay(std::span<const std::byte> bytes);

// Records a SimWorld from its current state. While recording it owns the
// world's command and step observers.
class ReplayRecorder {
public:
    void start(SimWorld& world, std::string label, std::string engine_version);
    // Stops recording and returns the replay (empty when not recording).
    [[nodiscard]] Replay stop(SimWorld& world);
    [[nodiscard]] bool recording() const { return recording_; }
    [[nodiscard]] std::uint32_t ticks() const { return static_cast<std::uint32_t>(replay_.ticks.size()); }
    [[nodiscard]] std::size_t commands() const { return replay_.commands.size(); }

private:
    Replay replay_;
    bool recording_ = false;
};

// What a playback found.
struct ReplayCheck {
    std::uint32_t tick = 0;                    // the last tick simulated
    std::optional<std::uint32_t> first_mismatch; // the first tick whose hash differed
    std::uint64_t expected = 0;                // at first_mismatch
    std::uint64_t actual = 0;
};

// Plays a replay one tick at a time (the remote `sim.replay` drives it from
// the frame loop at any speed).
class ReplayPlayer {
public:
    // Loads the snapshot into `world`, checking its hash against the header.
    [[nodiscard]] std::expected<void, core::Error> begin(SimWorld& world, Replay replay);
    // Simulates the next tick, feeding its commands; false at the end.
    [[nodiscard]] std::expected<bool, core::Error> step(SimWorld& world);
    [[nodiscard]] bool finished(const SimWorld& world) const;
    [[nodiscard]] const ReplayCheck& check() const { return check_; }
    [[nodiscard]] const Replay& replay() const { return replay_; }

private:
    Replay replay_;
    std::size_t next_command_ = 0;
    std::size_t next_tick_ = 0;
    ReplayCheck check_;
};

// Plays `replay` on `world` up to `until_tick` (or the end). With
// stop_at_mismatch, stops at the first differing hash.
[[nodiscard]] std::expected<ReplayCheck, core::Error> play_replay(SimWorld& world, Replay replay,
                                                                  std::optional<std::uint32_t> until_tick = std::nullopt,
                                                                  bool stop_at_mismatch = true);

} // namespace engine::sim
