#pragma once

// The only bridge between the fixed-point simulation and floating point
// (ROADMAP G21.0, docs/design/rts.md §4.3 and §10.2). Two uses, both outside
// the simulation's deterministic path:
//   - load time: unit definitions and parameters from JSON / requests arrive
//     as doubles (nlohmann parses decimal text correctly rounded) and are
//     rounded half to even, once, into Fix32 / Angle16;
//   - presentation: interpolated transforms, debug views and query results
//     convert to float / double for the renderer and for JSON replies.
// tests/sim/sim_rules_test.cpp allows float and double in this header and
// src/sim/convert.cpp only.

#include <optional>

#include "engine/sim/angle.hpp"
#include "engine/sim/fixed.hpp"

namespace engine::sim {

// v rounded half to even to the nearest Fix32; nullopt when v is not finite
// or outside the Fix32 range (callers report the field by name).
[[nodiscard]] std::optional<Fix32> fix_from_double(double v);
// An angle in degrees, any finite value, wrapped to a turn and rounded half
// to even to the nearest unit; nullopt when not finite.
[[nodiscard]] std::optional<Angle16> angle_from_degrees(double degrees);

[[nodiscard]] double to_double(Fix32 v);
[[nodiscard]] float to_float(Fix32 v);
// Degrees in [0, 360).
[[nodiscard]] double to_degrees(Angle16 a);
// Radians in [0, 2π).
[[nodiscard]] float to_radians(Angle16 a);

} // namespace engine::sim
