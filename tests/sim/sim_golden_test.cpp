// The cross-platform determinism test lockstep depends on (ROADMAP G21.0,
// docs/design/rts.md §9.5 item 4): a 6 000-tick headless skirmish must hash
// to the same values on Linux (clang, libc++), Windows (MSVC) and macOS
// (Apple clang, arm64). The values were computed on Linux. A change to them
// is a change to the simulation's results: update them only on purpose, and
// say why in the PR. Modelled on tests/water/ocean_golden_test.cpp.

#include <cstdint>

#include <gtest/gtest.h>

#include "sim/golden_scenario.hpp"

namespace {

struct Golden {
    std::uint32_t tick;
    std::uint64_t hash;
    std::size_t units;
};

// Unit counts first: a platform that differs is easier to read from them.
constexpr Golden k_golden[] = {
    {1000, 0x836e626e59c3063dULL, 36},
    {3000, 0xb99ae6dce54bb2dfULL, 54},
    {6000, 0x6cf8d70063f2de8eULL, 84},
};

} // namespace

TEST(SimGolden, SkirmishHashesMatchOnEveryPlatform) {
    sim_test::Skirmish game;
    for (const Golden& g : k_golden) {
        game.run_until(g.tick);
        EXPECT_EQ(game.world.units().size(), g.units) << "tick " << g.tick;
        EXPECT_EQ(game.world.hash(), g.hash) << "tick " << g.tick << std::hex << " got 0x" << game.world.hash();
    }
    // The battle actually happened: both sides lost units.
    EXPECT_GT(game.kills[0], 0);
    EXPECT_GT(game.kills[1], 0);
}
