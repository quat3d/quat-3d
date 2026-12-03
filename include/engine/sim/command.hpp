#pragma once

// Commands: the only way anything changes the simulation (ROADMAP G21.0,
// docs/design/rts.md §5.2 and §9.5). A player's input, an AI, a remote /
// MCP request, a Lua script and a replay all submit commands; the scheduler
// stamps each with its execution tick and the issuing player's sequence
// number, and the simulation applies them at the start of that tick in
// (tick, player, sequence) order. That order is the same on every machine,
// which is what lockstep (G21.6) and replays rely on.

#include <cstddef>
#include <cstdint>
#include <expected>
#include <string>
#include <vector>

#include "engine/core/error.hpp"
#include "engine/sim/angle.hpp"
#include "engine/sim/fixed.hpp"
#include "engine/sim/sim_id.hpp"

namespace engine::sim {

class ByteReader;
class ByteWriter;

// Engine command kinds. Games register theirs from k_first_game_kind up.
enum class CommandKind : std::uint16_t {
    spawn = 1,  // create units (data: SpawnData); a debug / setup command
    remove = 2, // remove `units` at once (debug; deaths are a game rule)
};
inline constexpr std::uint16_t k_first_game_kind = 1024;

enum class TargetKind : std::uint8_t { none = 0, point = 1, unit = 2 };

struct Target {
    TargetKind kind = TargetKind::none;
    FixVec2 point;
    SimId unit;

    friend bool operator==(const Target&, const Target&) = default;
};

struct Command {
    std::uint32_t tick = 0;     // execution tick (stamped by the scheduler)
    std::uint8_t player = 0;    // issuing player slot
    std::uint32_t sequence = 0; // the player's issue order (stamped by the scheduler)
    std::uint16_t kind = 0;
    std::uint16_t flags = 0;    // kind-specific (queue, formation, ...)
    std::vector<SimId> units;
    Target target;
    std::uint32_t param = 0;
    std::vector<std::byte> data; // kind-specific payload, encoded with ByteWriter

    friend bool operator==(const Command&, const Command&) = default;
};

// The application order: tick, then player, then sequence.
[[nodiscard]] inline bool command_before(const Command& a, const Command& b) {
    if (a.tick != b.tick) return a.tick < b.tick;
    if (a.player != b.player) return a.player < b.player;
    return a.sequence < b.sequence;
}

// Limits on decoded commands (replay files and requests are untrusted).
inline constexpr std::size_t k_max_command_units = 65536;
inline constexpr std::size_t k_max_command_data = 1U << 20U;

// The versioned binary form used by the state, replays and (G21.6) the
// network. encode writes exactly what decode reads.
void encode(ByteWriter& w, const Command& c);
[[nodiscard]] std::expected<Command, core::Error> decode_command(ByteReader& r);

// CommandKind::spawn's payload: units of one definition at the listed
// positions.
struct SpawnData {
    static constexpr std::size_t k_max_units = 10000;

    std::string def;
    std::uint8_t team = 0;
    std::uint8_t owner = 0;
    Angle16 facing;
    Fix32 radius = Fix32::ratio(1, 2);
    std::vector<FixVec2> positions;

    friend bool operator==(const SpawnData&, const SpawnData&) = default;
};
[[nodiscard]] std::vector<std::byte> encode_spawn(const SpawnData& s);
[[nodiscard]] std::expected<SpawnData, core::Error> decode_spawn(const std::vector<std::byte>& data);

} // namespace engine::sim
