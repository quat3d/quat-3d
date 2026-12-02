// Record and verified replay (ROADMAP G21.0, docs/design/rts.md §9.4).

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

#include <gtest/gtest.h>

#include "engine/sim/replay.hpp"
#include "sim/golden_scenario.hpp"

namespace s = engine::sim;

namespace {

s::Replay record(std::uint32_t warmup, std::uint32_t ticks) {
    sim_test::Skirmish game;
    game.run_until(warmup);
    s::ReplayRecorder rec;
    rec.start(game.world, "skirmish", "test");
    game.run_until(warmup + ticks);
    EXPECT_TRUE(rec.recording());
    EXPECT_EQ(rec.ticks(), ticks);
    return rec.stop(game.world);
}

} // namespace

TEST(SimReplay, FileRoundTrips) {
    const s::Replay rep = record(10, 300);
    EXPECT_EQ(rep.header.start_tick, 10U);
    EXPECT_EQ(rep.header.seed, 0x5EED5EEDULL);
    EXPECT_EQ(rep.end_tick(), 310U);
    EXPECT_FALSE(rep.commands.empty());
    const std::vector<std::byte> bytes = s::write_replay(rep);
    const auto back = s::parse_replay(bytes);
    ASSERT_TRUE(back.has_value()) << back.error().message;
    EXPECT_EQ(*back, rep);
}

TEST(SimReplay, PlaybackReproducesEveryHash) {
    // Recording starts at tick 0, so the initial spawn is in the log.
    const s::Replay rep = record(0, 1200);
    sim_test::Skirmish fresh(1); // a different seed: the snapshot's RNG wins
    const auto check = s::play_replay(fresh.world, rep);
    ASSERT_TRUE(check.has_value()) << check.error().message;
    EXPECT_FALSE(check->first_mismatch.has_value()) << "first mismatch at tick " << *check->first_mismatch;
    EXPECT_EQ(check->tick, 1200U);
    EXPECT_EQ(fresh.world.hash(), rep.ticks.back().hash);
}

TEST(SimReplay, PlaybackFromAMidMatchSnapshot) {
    // Commands pending when recording started (the rallies submitted at
    // tick 249 for tick 251) are in the log, applied at their tick.
    const s::Replay rep = record(250, 400);
    sim_test::Skirmish fresh;
    const auto check = s::play_replay(fresh.world, rep);
    ASSERT_TRUE(check.has_value()) << check.error().message;
    EXPECT_FALSE(check->first_mismatch.has_value());
    EXPECT_EQ(check->tick, 650U);
    EXPECT_TRUE(std::any_of(rep.commands.begin(), rep.commands.end(),
                            [](const s::Command& c) { return c.tick == 251U; }));
}

TEST(SimReplay, UntilTickStopsEarly) {
    const s::Replay rep = record(0, 100);
    sim_test::Skirmish fresh;
    const auto check = s::play_replay(fresh.world, rep, 40U);
    ASSERT_TRUE(check.has_value());
    EXPECT_EQ(check->tick, 40U);
    EXPECT_EQ(fresh.world.hash(), rep.ticks[39].hash);
}

TEST(SimReplay, ReportsTheFirstDivergingTick) {
    s::Replay rep = record(0, 600);
    // Move team 1's first rally (submitted at tick 249, applied at 251).
    bool changed = false;
    for (s::Command& c : rep.commands) {
        if (c.kind == sim_test::k_rally_kind && c.tick == 251U && c.player == 1U) {
            c.target.point.x += s::Fix32::from_int(30);
            changed = true;
        }
    }
    ASSERT_TRUE(changed);
    sim_test::Skirmish fresh;
    const auto check = s::play_replay(fresh.world, rep);
    ASSERT_TRUE(check.has_value()) << check.error().message;
    ASSERT_TRUE(check->first_mismatch.has_value());
    EXPECT_EQ(*check->first_mismatch, 251U);
    EXPECT_NE(check->expected, check->actual);
    EXPECT_EQ(check->tick, 251U) << "stops at the mismatch";
}

TEST(SimReplay, PlayerStepsOneTickAtATime) {
    const s::Replay rep = record(0, 50);
    sim_test::Skirmish fresh;
    s::ReplayPlayer player;
    ASSERT_TRUE(player.begin(fresh.world, rep));
    std::uint32_t steps = 0;
    for (;;) {
        const auto stepped = player.step(fresh.world);
        ASSERT_TRUE(stepped.has_value());
        if (!*stepped) break;
        ++steps;
    }
    EXPECT_EQ(steps, 50U);
    EXPECT_TRUE(player.finished(fresh.world));
    EXPECT_FALSE(player.check().first_mismatch.has_value());
}

TEST(SimReplay, RefusesMalformedFiles) {
    const std::vector<std::byte> good = s::write_replay(record(0, 30));
    for (std::size_t n = 0; n < good.size(); n += 7) {
        EXPECT_FALSE(s::parse_replay(std::span<const std::byte>(good).first(n)).has_value()) << n;
    }
    auto trailing = good;
    trailing.push_back(std::byte{0});
    EXPECT_EQ(s::parse_replay(trailing).error().message, "replay: trailing bytes");
    auto magic = good;
    magic[1] = std::byte{0};
    EXPECT_EQ(s::parse_replay(magic).error().message, "replay: not a replay file");

    // A tick record out of sequence.
    s::Replay rep = record(0, 5);
    rep.ticks[2].tick = 9;
    const auto gap = s::parse_replay(s::write_replay(rep));
    ASSERT_FALSE(gap.has_value());
    EXPECT_EQ(gap.error().message, "replay: tick 9 follows tick 2");

    // A snapshot from a world with other state blocks.
    s::Replay foreign = record(0, 5);
    s::SimWorld plain({});
    foreign.snapshot = plain.save();
    sim_test::Skirmish fresh;
    const auto refused = s::play_replay(fresh.world, foreign);
    ASSERT_FALSE(refused.has_value());
    EXPECT_EQ(refused.error().message, "replay: sim state: missing block 'skirmish'");
}

// A forged snapshot (a unit id at or above next_id: the next spawn would
// reuse a SimId) is refused by the load, and the world is left unchanged.
TEST(SimReplay, ForgedSnapshotIsRefusedAndChangesNothing) {
    s::Replay rep = record(10, 20);
    // State layout (world_state.cpp): u32 magic, u16 version, u32 count, then
    // "sim.core" first: u32 name length, 8 bytes of name, u32 block length,
    // then tick u32, tick_hz u32, rng state u64, rng inc u64, next_id u32.
    constexpr std::size_t k_next_id = 4 + 2 + 4 + 4 + 8 + 4 + 4 + 4 + 8 + 8;
    ASSERT_GT(rep.snapshot.size(), k_next_id + 4);
    for (std::size_t k = 0; k < 4; ++k) rep.snapshot[k_next_id + k] = k == 0 ? std::byte{1} : std::byte{0};

    sim_test::Skirmish fresh;
    fresh.run_until(7);
    const std::vector<std::byte> before = fresh.world.save();
    const std::uint64_t hash_before = fresh.world.hash();
    const auto check = s::play_replay(fresh.world, rep);
    ASSERT_FALSE(check.has_value());
    EXPECT_NE(check.error().message.find("is not below next_id 1"), std::string::npos) << check.error().message;
    EXPECT_EQ(fresh.world.save(), before);
    EXPECT_EQ(fresh.world.hash(), hash_before);
    EXPECT_EQ(fresh.world.tick(), 7U);
}

TEST(SimReplay, HeaderThatDisagreesWithItsSnapshotIsRefusedBeforeLoading) {
    s::Replay rep = record(10, 5);
    EXPECT_EQ(s::SimWorld::tick_of(rep.snapshot), std::optional<std::uint32_t>(10U));
    EXPECT_FALSE(s::SimWorld::tick_of(std::span<const std::byte>(rep.snapshot).first(9)).has_value());
    sim_test::Skirmish other;
    other.run_until(3);
    rep.snapshot = other.world.save(); // tick 3, the header says 10
    sim_test::Skirmish fresh;
    fresh.run_until(6);
    const std::vector<std::byte> before = fresh.world.save();
    const auto oldest = fresh.world.oldest_hashed_tick();
    const auto check = s::play_replay(fresh.world, rep);
    ASSERT_FALSE(check.has_value());
    EXPECT_EQ(check.error().message, "replay: the snapshot is at tick 3, the header says 10");
    EXPECT_EQ(fresh.world.save(), before);
    EXPECT_EQ(fresh.world.oldest_hashed_tick(), oldest) << "the hash history is kept";
}

TEST(SimReplay, ForgedCommandsCannotCrashPlayback) {
    s::Replay rep = record(0, 20);
    s::Command forged;
    forged.tick = 10;
    forged.player = 200;
    forged.kind = static_cast<std::uint16_t>(s::CommandKind::spawn);
    forged.data = {std::byte{0xFF}, std::byte{0xFF}}; // not a spawn payload
    rep.commands.push_back(forged);
    std::sort(rep.commands.begin(), rep.commands.end(), s::command_before);
    sim_test::Skirmish fresh;
    const auto check = s::play_replay(fresh.world, rep);
    ASSERT_TRUE(check.has_value()) << check.error().message;
    EXPECT_FALSE(check->first_mismatch.has_value()) << "a payload that cannot decode spawns nothing";
}
