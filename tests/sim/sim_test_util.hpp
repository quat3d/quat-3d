#pragma once

// Helpers shared by the simulation tests.

#include <cstdint>
#include <vector>

#include "engine/sim/command.hpp"
#include "engine/sim/world.hpp"

namespace sim_test {

namespace s = engine::sim;

inline s::Command spawn_command(const char* def, std::uint8_t player, std::uint8_t team,
                                std::vector<s::FixVec2> positions) {
    s::SpawnData d;
    d.def = def;
    d.team = team;
    d.owner = player;
    d.positions = std::move(positions);
    s::Command c;
    c.kind = static_cast<std::uint16_t>(s::CommandKind::spawn);
    c.player = player;
    c.data = s::encode_spawn(d);
    return c;
}

inline s::FixVec2 at(std::int32_t x, std::int32_t y) { return {s::Fix32::from_int(x), s::Fix32::from_int(y)}; }

} // namespace sim_test
