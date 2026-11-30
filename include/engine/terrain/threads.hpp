#pragma once

// Worker-thread count of the CPU terrain generator (ROADMAP R27.1).
//
// The generator's grid passes split rows over worker threads; every pass is
// a Jacobi update (each row writes only its own texels and reads only state
// no row of the same pass writes), so the result is the same for any thread
// count. Tests pin that by generating with 1 and with N threads; tools may
// also cap the generator's share of the machine. 0 (the default) uses the
// hardware concurrency. Applies to generations started afterwards.

#include <cstdint>

namespace engine::terrain {

void set_generator_threads(std::uint32_t threads);
[[nodiscard]] std::uint32_t generator_threads(); // the override, 0 = hardware

} // namespace engine::terrain
