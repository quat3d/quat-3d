// The fixed-tick simulation world (ROADMAP G21.0, docs/design/rts.md §4,
// §5.2, §9.3): SimId storage, the command scheduler, systems, the state
// hash and serialisation.

#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "engine/sim/bytes.hpp"
#include "engine/sim/tick_scheduler.hpp"
#include "engine/sim/world.hpp"
#include "sim/sim_test_util.hpp"

namespace s = engine::sim;
using s::Fix32;
using sim_test::at;
using sim_test::spawn_command;

TEST(SimWorld, SpawnAppliesAtTheNextTickWithSequentialIds) {
    s::SimWorld w({.seed = 1});
    const auto stamp = w.submit(spawn_command("tank", 0, 1, {at(1, 2), at(3, 4), at(5, 6)}));
    ASSERT_TRUE(stamp.has_value()) << stamp.error().message;
    EXPECT_EQ(stamp->tick, 1U);
    EXPECT_EQ(stamp->sequence, 0U);
    EXPECT_TRUE(w.units().empty());
    w.step();
    ASSERT_EQ(w.units().size(), 3U);
    EXPECT_EQ(w.units().id[0].value, 1U);
    EXPECT_EQ(w.units().id[2].value, 3U);
    EXPECT_EQ(w.units().pos[1], at(3, 4));
    EXPECT_EQ(w.units().team[0], 1U);
    EXPECT_EQ(w.defs().name(w.units().def[0]), "tank");
    EXPECT_EQ(w.next_id().value, 4U);
    EXPECT_TRUE(w.pending().empty());
}

TEST(SimWorld, SameTickCommandsApplyInPlayerThenSequenceOrder) {
    s::SimWorld w({});
    ASSERT_TRUE(w.submit(spawn_command("b", 2, 0, {at(0, 0)})));
    ASSERT_TRUE(w.submit(spawn_command("a", 1, 0, {at(0, 0)})));
    ASSERT_TRUE(w.submit(spawn_command("c", 1, 0, {at(0, 0)})));
    std::vector<std::string> applied;
    w.set_command_observer([&](const s::Command& c) {
        applied.push_back(std::to_string(c.player) + ":" + std::to_string(c.sequence));
    });
    w.step();
    EXPECT_EQ(applied, (std::vector<std::string>{"1:0", "1:1", "2:0"}));
    // Ids follow application order, not submission order.
    EXPECT_EQ(w.defs().name(w.units().def[0]), "a");
    EXPECT_EQ(w.defs().name(w.units().def[1]), "c");
    EXPECT_EQ(w.defs().name(w.units().def[2]), "b");
}

TEST(SimWorld, CommandsWaitForTheirTick) {
    s::SimWorld w({});
    ASSERT_TRUE(w.submit(spawn_command("x", 0, 0, {at(0, 0)}), 3));
    w.step();
    w.step();
    EXPECT_TRUE(w.units().empty());
    w.step();
    EXPECT_EQ(w.units().size(), 1U);
}

TEST(SimWorld, RefusesWithPreciseErrors) {
    s::SimWorld w({});
    s::Command unknown;
    unknown.kind = 999;
    ASSERT_FALSE(w.submit(unknown));
    EXPECT_NE(w.submit(unknown).error().message.find("unknown command kind 999"), std::string::npos);

    const auto empty = w.submit(spawn_command("x", 0, 0, {}));
    ASSERT_FALSE(empty);
    EXPECT_EQ(empty.error().message, "spawn: no positions");

    const auto far = w.submit(spawn_command("x", 0, 0, {at(0, 0), at(20000, 0)}));
    ASSERT_FALSE(far);
    EXPECT_EQ(far.error().message, "spawn: positions[1] is outside ±16384");

    auto bad_payload = spawn_command("x", 0, 0, {at(0, 0)});
    bad_payload.data.pop_back();
    EXPECT_FALSE(w.submit(bad_payload));

    EXPECT_FALSE(w.submit(spawn_command("x", 0, 0, {at(0, 0)}), 0));

    w.step();
    s::Command late = spawn_command("x", 0, 0, {at(0, 0)});
    late.tick = 1;
    const auto r = w.submit_stamped(late);
    ASSERT_FALSE(r);
    EXPECT_NE(r.error().message.find("too late"), std::string::npos);

    s::Command removal;
    removal.kind = static_cast<std::uint16_t>(s::CommandKind::remove);
    EXPECT_EQ(w.submit(removal).error().message, "remove: no units");
}

TEST(SimWorld, StampedCommandsMustNotRepeatASequence) {
    s::SimWorld w({});
    s::Command c = spawn_command("x", 4, 0, {at(0, 0)});
    c.tick = 2;
    c.sequence = 10;
    ASSERT_TRUE(w.submit_stamped(c));
    EXPECT_FALSE(w.submit_stamped(c));
    // The next stamped-by-us command from that player continues after it.
    const auto next = w.submit(spawn_command("x", 4, 0, {at(0, 0)}));
    ASSERT_TRUE(next);
    EXPECT_EQ(next->sequence, 11U);
}

TEST(SimWorld, RemoveKeepsSimIdOrder) {
    s::SimWorld w({});
    ASSERT_TRUE(w.submit(spawn_command("x", 0, 0, {at(0, 0), at(1, 0), at(2, 0), at(3, 0), at(4, 0)})));
    w.step();
    s::Command removal;
    removal.kind = static_cast<std::uint16_t>(s::CommandKind::remove);
    removal.units = {s::SimId{4}, s::SimId{2}, s::SimId{77}};
    ASSERT_TRUE(w.submit(removal));
    w.step();
    ASSERT_EQ(w.units().size(), 3U);
    EXPECT_EQ(w.units().id[0].value, 1U);
    EXPECT_EQ(w.units().id[1].value, 3U);
    EXPECT_EQ(w.units().id[2].value, 5U);
    EXPECT_EQ(w.units().pos[2], at(4, 0));
    EXPECT_EQ(w.units().find(s::SimId{3}), std::optional<std::size_t>(1));
    EXPECT_FALSE(w.units().find(s::SimId{2}).has_value());
    // Ids are never reused.
    ASSERT_TRUE(w.submit(spawn_command("x", 0, 0, {at(9, 9)})));
    w.step();
    EXPECT_EQ(w.units().id.back().value, 6U);
}

TEST(SimWorld, IntegrateMovesByVelocityTimesDt) {
    s::SimWorld w({.tick_hz = 20});
    ASSERT_TRUE(w.submit(spawn_command("x", 0, 0, {at(0, 0)})));
    w.step();
    w.units().vel[0] = at(2, -1); // the tests poke state directly; games use commands
    for (int i = 0; i < 20; ++i) w.step();
    // dt = 1/20 rounded toward zero: 3276 / 65536 s per tick.
    EXPECT_EQ(w.units().pos[0].x.raw(), 20 * ((2 * 65536 * 3276 + 32768) >> 16));
    EXPECT_EQ(w.units().pos[0].y.raw(), -20 * ((65536 * 3276 + 32768) >> 16));
    EXPECT_EQ(w.dt().raw(), 3276);
}

TEST(SimWorld, RegistrationRules) {
    s::SimWorld w({});
    const auto noop_apply = [](s::SimWorld&, const s::Command&) {};
    EXPECT_FALSE(w.register_command(0, {"zero", nullptr, noop_apply}));
    EXPECT_FALSE(w.register_command(1, {"again", nullptr, noop_apply})); // spawn's kind
    EXPECT_FALSE(w.register_command(2000, {"spawn", nullptr, noop_apply}));
    EXPECT_TRUE(w.register_command(2000, {"wave", nullptr, noop_apply}));
    EXPECT_FALSE(w.register_system("integrate", [](s::SimWorld&) {}));
    EXPECT_TRUE(w.register_system("combat", [](s::SimWorld&) {}));
    const s::StateBlock block{[](const s::SimWorld&, s::ByteWriter&) {}, [](s::SimWorld&, s::ByteReader&) { return true; }};
    EXPECT_FALSE(w.register_state("sim.economy", block));
    EXPECT_FALSE(w.register_state("", block));
    EXPECT_TRUE(w.register_state("economy", block));
    EXPECT_FALSE(w.register_state("economy", block));
}

namespace {

// A game-side system and state block: gold per team, earned at random
// through the sim RNG, to show game state is hashed and serialised.
struct Economy {
    std::vector<std::int32_t> gold = std::vector<std::int32_t>(4, 0);
};

void install_economy(s::SimWorld& w, Economy& eco) {
    ASSERT_TRUE(w.register_system("economy", [&eco](s::SimWorld& world) {
        for (std::size_t t = 0; t < eco.gold.size(); ++t) {
            const std::int32_t earned = world.rng().range(0, 5);
            eco.gold[t] += earned;
        }
    }));
    ASSERT_TRUE(w.register_state(
        "economy", s::StateBlock{[&eco](const s::SimWorld&, s::ByteWriter& out) {
                                     for (const std::int32_t g : eco.gold) out.i32(g);
                                 },
                                 [&eco](s::SimWorld&, s::ByteReader& in) {
                                     for (std::int32_t& g : eco.gold) g = in.i32();
                                     return in.ok();
                                 }}));
}

} // namespace

// When a command arrives is not state: a command queued early and the same
// command queued just before its tick give the same hashes.
TEST(SimWorld, PendingCommandsAreNotHashed) {
    s::SimWorld early({});
    s::SimWorld late({});
    ASSERT_TRUE(early.submit(spawn_command("x", 0, 0, {at(1, 1)}), 5));
    for (int i = 0; i < 4; ++i) {
        early.step();
        late.step();
        ASSERT_EQ(early.hash(), late.hash());
    }
    ASSERT_TRUE(late.submit(spawn_command("x", 0, 0, {at(1, 1)})));
    EXPECT_EQ(early.hash(), late.hash());
    early.step();
    late.step();
    EXPECT_EQ(early.units().size(), 1U);
    EXPECT_EQ(early.hash(), late.hash());
}

TEST(SimWorld, HashCoversEveryBlockAndHistoryIsKept) {
    s::SimWorld w({.seed = 5, .hash_history = 8});
    Economy eco;
    install_economy(w, eco);
    w.rehash();
    const std::uint64_t h0 = w.hash();
    EXPECT_EQ(w.hash_at(0), h0);
    for (int i = 0; i < 20; ++i) w.step();
    EXPECT_NE(w.hash(), h0);
    EXPECT_EQ(w.hash_at(20), w.hash());
    EXPECT_TRUE(w.hash_at(13).has_value());
    EXPECT_FALSE(w.hash_at(12).has_value()); // out of the 8-tick ring
    EXPECT_FALSE(w.hash_at(21).has_value());
    EXPECT_EQ(w.oldest_hashed_tick(), 13U);
    const std::uint64_t before = w.hash();
    eco.gold[2] += 1;
    w.rehash();
    EXPECT_NE(w.hash(), before) << "game state blocks are part of the hash";
}

TEST(SimWorld, SaveLoadRoundTripsAndContinuesIdentically) {
    Economy eco_a;
    s::SimWorld a({.seed = 99});
    install_economy(a, eco_a);
    ASSERT_TRUE(a.submit(spawn_command("tank", 0, 1, {at(1, 1), at(2, 2)})));
    a.step();
    a.units().vel[1] = at(1, 0);
    ASSERT_TRUE(a.submit(spawn_command("jeep", 1, 2, {at(-5, 7)}), 4)); // still pending at save
    for (int i = 0; i < 2; ++i) a.step();
    const std::vector<std::byte> saved = a.save();
    const std::vector<std::byte> pending = a.save_pending();

    Economy eco_b;
    s::SimWorld b({.seed = 12345}); // a different seed: the saved RNG state wins
    install_economy(b, eco_b);
    const auto loaded = b.load(saved);
    ASSERT_TRUE(loaded.has_value()) << loaded.error().message;
    EXPECT_TRUE(b.pending().empty());
    const auto restored = b.load_pending(pending);
    ASSERT_TRUE(restored.has_value()) << restored.error().message;
    EXPECT_EQ(b.save(), saved);
    EXPECT_EQ(b.hash(), a.hash());
    EXPECT_EQ(b.tick(), 3U);
    EXPECT_EQ(b.pending().size(), 1U);
    for (int i = 0; i < 30; ++i) {
        a.step();
        b.step();
        ASSERT_EQ(a.hash(), b.hash()) << "tick " << a.tick();
    }
    EXPECT_EQ(b.units().size(), 3U);
    // A spawn after the load gets the next id in both worlds (next_id was
    // carried over, not reset).
    ASSERT_TRUE(a.submit(spawn_command("late", 0, 0, {at(4, 4)})));
    ASSERT_TRUE(b.submit(spawn_command("late", 0, 0, {at(4, 4)})));
    a.step();
    b.step();
    EXPECT_EQ(b.units().id.back().value, 4U);
    EXPECT_EQ(a.hash(), b.hash());
    EXPECT_EQ(eco_a.gold, eco_b.gold);
    EXPECT_FALSE(b.hash_at(2).has_value()) << "history starts at the loaded tick";
}

TEST(SimWorld, LoadRefusesMalformedState) {
    s::SimWorld a({});
    ASSERT_TRUE(a.submit(spawn_command("tank", 0, 1, {at(1, 1)})));
    a.step();
    const std::vector<std::byte> saved = a.save();
    s::SimWorld b({});
    for (std::size_t n = 0; n < saved.size(); n += 3) {
        EXPECT_FALSE(b.load(std::span<const std::byte>(saved).first(n))) << n;
    }
    auto bad_magic = saved;
    bad_magic[0] = std::byte{0};
    EXPECT_EQ(b.load(bad_magic).error().message, "sim state: not a QSIM state");
    auto trailing = saved;
    trailing.push_back(std::byte{0});
    EXPECT_EQ(b.load(trailing).error().message, "sim state: trailing bytes");

    // A world with a game block cannot load a state without it, and the
    // other way round.
    s::SimWorld c({});
    Economy eco;
    install_economy(c, eco);
    const auto missing = c.load(saved);
    ASSERT_FALSE(missing);
    EXPECT_EQ(missing.error().message, "sim state: missing block 'economy'");
    const auto extra = b.load(c.save());
    ASSERT_FALSE(extra);
    EXPECT_EQ(extra.error().message, "sim state: unexpected block 'economy'");
}

namespace {

// Rewrites one named block of a saved state (the container format of
// world_state.cpp), to forge states the loader must refuse.
std::vector<std::byte> with_block(const std::vector<std::byte>& state, const std::string& name,
                                  const std::function<void(std::vector<std::byte>&)>& edit) {
    s::ByteReader r(state);
    s::ByteWriter w;
    w.u32(r.u32());
    w.u16(r.u16());
    const std::uint32_t count = r.u32();
    w.u32(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        const std::string block = r.str(128);
        const auto data = r.take(r.u32());
        std::vector<std::byte> bytes(data.begin(), data.end());
        if (block == name) edit(bytes);
        w.str(block);
        w.u32(static_cast<std::uint32_t>(bytes.size()));
        w.raw(bytes);
    }
    EXPECT_TRUE(r.ok() && r.at_end());
    return w.take();
}

void put_u32(std::vector<std::byte>& b, std::size_t at, std::uint32_t v) {
    for (std::size_t k = 0; k < 4; ++k) b[at + k] = static_cast<std::byte>((v >> (8 * k)) & 0xFFU);
}

} // namespace

// Saved states come from replay files and requests: a forged one is
// refused with a precise message, and the world is left exactly as it was.
TEST(SimWorld, LoadRefusesInconsistentStateAndChangesNothing) {
    s::SimWorld a({});
    ASSERT_TRUE(a.submit(spawn_command("tank", 0, 1, {at(1, 1)})));
    a.step();
    const std::vector<std::byte> saved = a.save(); // unit 1, next_id 2

    // sim.core: tick u32, tick_hz u32, rng state u64, rng inc u64, next_id u32.
    const auto next_id_one = with_block(saved, "sim.core", [](auto& b) { put_u32(b, 24, 1); });
    // sim.units: count u32, then rows of id u32, def u16, team u8, owner u8,
    // pos 2 x i32, vel 2 x i32, facing u16, radius i32.
    const auto bad_def = with_block(saved, "sim.units", [](auto& b) {
        b[8] = std::byte{7};
        b[9] = std::byte{0};
    });
    const auto outside = with_block(saved, "sim.units", [](auto& b) { put_u32(b, 12, 0x7FFFFFFFU); });
    const auto zero_radius = with_block(saved, "sim.units", [](auto& b) { put_u32(b, 30, 0); });
    const auto twin_defs = with_block(saved, "sim.defs", [](auto& b) {
        s::ByteWriter w;
        w.u32(2);
        w.str("tank");
        w.str("tank");
        b.assign(w.bytes().begin(), w.bytes().end());
    });

    s::SimWorld b({.seed = 77});
    ASSERT_TRUE(b.submit(spawn_command("jeep", 2, 0, {at(9, 9), at(8, 8)})));
    b.step();
    const std::vector<std::byte> before = b.save();
    const std::uint64_t hash_before = b.hash();
    const std::size_t pending_before = b.pending().size();
    for (const auto& [forged, message] : std::vector<std::pair<std::vector<std::byte>, std::string>>{
             {next_id_one, "sim state: unit 1 is not below next_id 1"},
             {bad_def, "sim state: unit 1 has def index 7 of 1"},
             {outside, "sim state: unit 1 is outside the world"},
             {zero_radius, "sim state: unit 1 has a radius <= 0"},
             {twin_defs, "sim state: malformed block 'sim.defs'"},
         }) {
        const auto r = b.load(forged);
        ASSERT_FALSE(r.has_value()) << message;
        EXPECT_EQ(r.error().message, message);
        EXPECT_EQ(b.save(), before) << "a refused load leaves the world as it was: " << message;
        EXPECT_EQ(b.hash(), hash_before);
        EXPECT_EQ(b.pending().size(), pending_before);
    }
    // The untouched original still loads, and the next spawn takes id 2.
    ASSERT_TRUE(b.load(saved));
    ASSERT_TRUE(b.submit(spawn_command("tank", 0, 1, {at(2, 2)})));
    b.step();
    EXPECT_EQ(b.units().id.back().value, 2U);
}

TEST(SimWorld, LoadPendingRefusesInconsistentCounters) {
    s::SimWorld a({});
    ASSERT_TRUE(a.submit(spawn_command("x", 3, 0, {at(0, 0)}), 5));
    const std::vector<std::byte> good = a.save_pending();
    s::SimWorld b({});
    ASSERT_TRUE(b.load_pending(good));
    EXPECT_EQ(b.pending().size(), 1U);

    // Layout: u32 player count, (u8 player, u32 next) per player, then the queue.
    auto twice = good;
    twice[0] = std::byte{2};
    const std::vector<std::byte> entry(good.begin() + 4, good.begin() + 9);
    twice.insert(twice.begin() + 9, entry.begin(), entry.end());
    s::SimWorld c({});
    const auto dup = c.load_pending(twice);
    ASSERT_FALSE(dup);
    EXPECT_EQ(dup.error().message, "pending: player 3's counter is zero or listed twice");

    auto behind = good;
    put_u32(behind, 5, 0); // counter 0
    EXPECT_FALSE(c.load_pending(behind));
    auto stale_seq = good; // a command whose sequence is not below the counter
    s::ByteWriter w;
    w.u32(1);
    w.u8(3);
    w.u32(1);
    s::Command cmd = a.pending()[0];
    cmd.sequence = 1;
    w.u32(1);
    s::encode(w, cmd);
    const auto r = c.load_pending(std::vector<std::byte>(w.bytes().begin(), w.bytes().end()));
    ASSERT_FALSE(r);
    EXPECT_EQ(r.error().message, "pending: player 3's sequence 1 is not below its counter");
    EXPECT_TRUE(c.pending().empty());
}

TEST(SimWorld, IntegrateClampsInsteadOfWrapping) {
    s::SimWorld w({.tick_hz = 1}); // dt = 1 s
    ASSERT_TRUE(w.submit(spawn_command("fast", 0, 0, {at(16000, -16000)})));
    w.step();
    w.units().vel[0] = {Fix32::from_int(30000), Fix32::from_int(-30000)};
    w.step();
    EXPECT_EQ(w.units().pos[0].x.raw(), s::SimWorld::k_max_coordinate_raw);
    EXPECT_EQ(w.units().pos[0].y.raw(), -s::SimWorld::k_max_coordinate_raw);
}

TEST(SimWorld, ConfigIsBoundedAndRegistrationClosesAtTheFirstTick) {
    s::SimWorld huge({.tick_hz = 0, .hash_history = 0xFFFFFFFFU});
    EXPECT_EQ(huge.tick_hz(), 1U);
    for (int i = 0; i < 5; ++i) huge.step();
    EXPECT_EQ(huge.oldest_hashed_tick(), 0U);

    s::SimWorld w({});
    const s::StateBlock block{[](const s::SimWorld&, s::ByteWriter& out) { out.u8(1); },
                              [](s::SimWorld&, s::ByteReader& in) { return in.u8() == 1U; }};
    const std::uint64_t before = w.hash();
    ASSERT_TRUE(w.register_state("late", block));
    EXPECT_NE(w.hash(), before) << "register_state rehashes";
    EXPECT_EQ(w.hash_at(0), w.hash());
    w.step();
    const auto refused = w.register_state("later", block);
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find("before the first tick"), std::string::npos);
    EXPECT_FALSE(w.register_system("sys", [](s::SimWorld&) {}));
}

namespace {

// A scenario script: commands keyed by the tick they are submitted at, plus
// a game system that uses every kind of sim math. Running it must give the
// same hashes however the ticks are driven.
struct Scenario {
    Economy eco;
    s::SimWorld world{{.seed = 0xC0FFEE}};

    Scenario() {
        install_economy(world, eco);
        EXPECT_TRUE(world.register_system("steer", [](s::SimWorld& w) {
            s::UnitTable& u = w.units();
            for (std::size_t i = 0; i < u.size(); ++i) {
                const s::Angle16 turn = s::Angle16::from_raw(static_cast<std::uint16_t>(w.rng().below(2048)));
                u.facing[i] += turn - s::Angle16::from_raw(1024);
                u.vel[i] = s::direction(u.facing[i]) * Fix32::from_int(3);
            }
        }));
    }

    void before_tick(std::uint32_t next) {
        if (next == 1) {
            ASSERT_TRUE(world.submit(spawn_command("a", 0, 0, {at(0, 0), at(5, 5), at(-5, 5)})));
        }
        if (next == 40) {
            ASSERT_TRUE(world.submit(spawn_command("b", 1, 1, {at(30, 30)})));
        }
        if (next == 70) {
            s::Command removal;
            removal.kind = static_cast<std::uint16_t>(s::CommandKind::remove);
            removal.units = {s::SimId{2}};
            ASSERT_TRUE(world.submit(removal));
        }
    }
};

} // namespace

TEST(SimWorld, IdenticalAcrossRuns) {
    Scenario a;
    Scenario b;
    for (std::uint32_t t = 0; t < 200; ++t) {
        a.before_tick(a.world.tick() + 1);
        b.before_tick(b.world.tick() + 1);
        a.world.step();
        b.world.step();
        ASSERT_EQ(a.world.hash(), b.world.hash()) << "tick " << a.world.tick();
    }
    EXPECT_EQ(a.world.units().size(), 3U);
}

// The frame rate only decides when ticks run, never what they compute: drive
// the same scenario from 30, 60 and 144 Hz frames with jittered frame times
// and compare every tick's hash with a world stepped directly.
TEST(SimWorld, IdenticalAtEveryFrameRate) {
    Scenario reference;
    std::vector<std::uint64_t> expected;
    for (std::uint32_t t = 0; t < 120; ++t) {
        reference.before_tick(reference.world.tick() + 1);
        reference.world.step();
        expected.push_back(reference.world.hash());
    }
    for (const std::int64_t fps : {30, 60, 144, 7}) {
        Scenario run;
        s::TickScheduler sched(run.world.tick_hz());
        s::SimRng jitter(static_cast<std::uint64_t>(fps));
        while (run.world.tick() < 120U) {
            const std::int64_t frame_us = 1000000 / fps + jitter.range(-2000, 2000);
            const std::uint32_t ticks = sched.advance(frame_us);
            for (std::uint32_t i = 0; i < ticks && run.world.tick() < 120U; ++i) {
                run.before_tick(run.world.tick() + 1);
                run.world.step();
                ASSERT_EQ(run.world.hash(), expected[run.world.tick() - 1]) << fps << " fps, tick " << run.world.tick();
            }
        }
    }
}
