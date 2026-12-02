// Simulation replays: file format, recorder and player (engine/sim/replay.hpp).

#include "engine/sim/replay.hpp"

#include <string>
#include <utility>

#include "engine/sim/bytes.hpp"
#include "engine/sim/world.hpp"

namespace engine::sim {

namespace {

constexpr std::uint32_t k_magic = 0x4C505251U; // "QRPL"
constexpr std::uint16_t k_version = 1;
constexpr std::uint8_t k_tag_end = 0;
constexpr std::uint8_t k_tag_command = 1;
constexpr std::uint8_t k_tag_tick = 2;

core::Error replay_error(const std::string& what) { return core::make_error("replay: " + what); }

} // namespace

std::vector<std::byte> write_replay(const Replay& replay) {
    ByteWriter w;
    w.u32(k_magic);
    w.u16(k_version);
    w.str(replay.header.engine_version);
    w.str(replay.header.label);
    w.u64(replay.header.seed);
    w.u32(replay.header.tick_hz);
    w.u32(replay.header.start_tick);
    w.u64(replay.header.start_hash);
    w.u32(static_cast<std::uint32_t>(replay.snapshot.size()));
    w.raw(replay.snapshot);
    // Interleave: each tick's commands, then its hash.
    std::size_t c = 0;
    for (const ReplayTick& t : replay.ticks) {
        for (; c < replay.commands.size() && replay.commands[c].tick <= t.tick; ++c) {
            w.u8(k_tag_command);
            encode(w, replay.commands[c]);
        }
        w.u8(k_tag_tick);
        w.u32(t.tick);
        w.u64(t.hash);
    }
    for (; c < replay.commands.size(); ++c) { // commands past the last hash (malformed, kept verbatim)
        w.u8(k_tag_command);
        encode(w, replay.commands[c]);
    }
    w.u8(k_tag_end);
    return w.take();
}

std::expected<Replay, core::Error> parse_replay(std::span<const std::byte> bytes) {
    ByteReader r(bytes);
    const std::uint32_t magic = r.u32();
    const std::uint16_t version = r.u16();
    if (!r.ok() || magic != k_magic) return std::unexpected(replay_error("not a replay file"));
    if (version != k_version) return std::unexpected(replay_error("unsupported version " + std::to_string(version)));
    Replay out;
    out.header.engine_version = r.str(64);
    out.header.label = r.str(Replay::k_max_label);
    out.header.seed = r.u64();
    out.header.tick_hz = r.u32();
    out.header.start_tick = r.u32();
    out.header.start_hash = r.u64();
    const std::uint32_t snapshot_len = r.u32();
    if (!r.ok()) return std::unexpected(replay_error("truncated header"));
    if (out.header.tick_hz == 0U || out.header.tick_hz > SimWorld::k_max_tick_hz) {
        return std::unexpected(replay_error("tick_hz out of range"));
    }
    if (snapshot_len > Replay::k_max_snapshot) return std::unexpected(replay_error("snapshot too large"));
    const auto snapshot = r.take(snapshot_len);
    if (!r.ok()) return std::unexpected(replay_error("truncated snapshot"));
    out.snapshot.assign(snapshot.begin(), snapshot.end());

    std::uint32_t last_tick = out.header.start_tick;
    for (;;) {
        const std::uint8_t tag = r.u8();
        if (!r.ok()) return std::unexpected(replay_error("missing end record"));
        if (tag == k_tag_end) break;
        if (tag == k_tag_command) {
            auto c = decode_command(r);
            if (!c) return std::unexpected(replay_error(c.error().message));
            if (c->tick <= last_tick) {
                return std::unexpected(replay_error("command for tick " + std::to_string(c->tick) + " after tick " +
                                                    std::to_string(last_tick) + "'s hash"));
            }
            if (!out.commands.empty() && !command_before(out.commands.back(), *c)) {
                return std::unexpected(replay_error("commands out of application order"));
            }
            out.commands.push_back(std::move(*c));
        } else if (tag == k_tag_tick) {
            ReplayTick t;
            t.tick = r.u32();
            t.hash = r.u64();
            if (!r.ok()) return std::unexpected(replay_error("truncated tick record"));
            if (t.tick != last_tick + 1U) {
                return std::unexpected(replay_error("tick " + std::to_string(t.tick) + " follows tick " +
                                                    std::to_string(last_tick)));
            }
            last_tick = t.tick;
            out.ticks.push_back(t);
        } else {
            return std::unexpected(replay_error("unknown record tag " + std::to_string(tag)));
        }
    }
    if (!r.at_end()) return std::unexpected(replay_error("trailing bytes"));
    if (!out.commands.empty() && out.commands.back().tick > last_tick) {
        return std::unexpected(replay_error("a command is scheduled after the last recorded tick"));
    }
    return out;
}

void ReplayRecorder::start(SimWorld& world, std::string label, std::string engine_version) {
    world.rehash(); // state may have changed outside step() (registration, setup)
    replay_ = Replay{};
    replay_.header.engine_version = std::move(engine_version);
    replay_.header.label = std::move(label);
    replay_.header.seed = world.seed();
    replay_.header.tick_hz = world.tick_hz();
    replay_.header.start_tick = world.tick();
    replay_.header.start_hash = world.hash();
    replay_.snapshot = world.save();
    recording_ = true;
    world.set_command_observer([this](const Command& c) { replay_.commands.push_back(c); });
    world.set_step_observer([this](const SimWorld& w) { replay_.ticks.push_back(ReplayTick{w.tick(), w.hash()}); });
}

Replay ReplayRecorder::stop(SimWorld& world) {
    if (!recording_) return {};
    world.set_command_observer(nullptr);
    world.set_step_observer(nullptr);
    recording_ = false;
    return std::exchange(replay_, Replay{});
}

std::expected<void, core::Error> ReplayPlayer::begin(SimWorld& world, Replay replay) {
    replay_ = std::move(replay);
    next_command_ = 0;
    next_tick_ = 0;
    check_ = ReplayCheck{};
    // A header that disagrees with its snapshot is refused before anything
    // loads, so the world (and its hash history) stays as it was.
    if (const auto snapshot_tick = SimWorld::tick_of(replay_.snapshot);
        snapshot_tick && *snapshot_tick != replay_.header.start_tick) {
        return std::unexpected(replay_error("the snapshot is at tick " + std::to_string(*snapshot_tick) +
                                            ", the header says " + std::to_string(replay_.header.start_tick)));
    }
    if (auto loaded = world.load(replay_.snapshot); !loaded) {
        return std::unexpected(replay_error(loaded.error().message));
    }
    if (world.tick() != replay_.header.start_tick) {
        return std::unexpected(replay_error("the snapshot is at tick " + std::to_string(world.tick()) +
                                            ", the header says " + std::to_string(replay_.header.start_tick)));
    }
    check_.tick = world.tick();
    if (world.hash() != replay_.header.start_hash) {
        check_.first_mismatch = world.tick();
        check_.expected = replay_.header.start_hash;
        check_.actual = world.hash();
    }
    return {};
}

bool ReplayPlayer::finished(const SimWorld& world) const { return world.tick() >= replay_.end_tick(); }

std::expected<bool, core::Error> ReplayPlayer::step(SimWorld& world) {
    if (finished(world)) return false;
    const std::uint32_t next = world.tick() + 1U;
    for (; next_command_ < replay_.commands.size() && replay_.commands[next_command_].tick == next; ++next_command_) {
        auto queued = world.submit_stamped(replay_.commands[next_command_], SimWorld::Validation::skip);
        if (!queued) return std::unexpected(replay_error("tick " + std::to_string(next) + ": " + queued.error().message));
    }
    world.step();
    check_.tick = world.tick();
    if (next_tick_ < replay_.ticks.size() && replay_.ticks[next_tick_].tick == world.tick()) {
        const std::uint64_t expected = replay_.ticks[next_tick_].hash;
        ++next_tick_;
        if (expected != world.hash() && !check_.first_mismatch) {
            check_.first_mismatch = world.tick();
            check_.expected = expected;
            check_.actual = world.hash();
        }
    }
    return true;
}

std::expected<ReplayCheck, core::Error> play_replay(SimWorld& world, Replay replay, std::optional<std::uint32_t> until_tick,
                                                    bool stop_at_mismatch) {
    ReplayPlayer player;
    if (auto ok = player.begin(world, std::move(replay)); !ok) return std::unexpected(ok.error());
    while (!player.finished(world)) {
        if (until_tick && world.tick() >= *until_tick) break;
        if (stop_at_mismatch && player.check().first_mismatch) break;
        auto stepped = player.step(world);
        if (!stepped) return std::unexpected(stepped.error());
    }
    return player.check();
}

} // namespace engine::sim
