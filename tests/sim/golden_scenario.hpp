#pragma once

// A headless two-army skirmish for the simulation's determinism tests
// (ROADMAP G21.0, docs/design/rts.md §9.5 item 4). It stands in for the
// AI-vs-AI match the design asks for until the real systems land: a scripted
// "AI" issues spawn and rally commands on a schedule, and three game
// systems (target acquisition, steering and combat, deaths) use every part
// of the fixed-point math, the RNG, game state blocks and unit removal.
// Its hashes are pinned in sim_golden_test.cpp and checked on every OS.

#include <algorithm>
#include <cstdint>
#include <expected>
#include <optional>
#include <vector>

#include <gtest/gtest.h>

#include "engine/sim/angle.hpp"
#include "engine/sim/bytes.hpp"
#include "engine/sim/command.hpp"
#include "engine/sim/world.hpp"

namespace sim_test {

namespace gs = engine::sim;

inline constexpr std::uint16_t k_rally_kind = gs::k_first_game_kind;

struct Skirmish {
    struct Soldier {
        gs::SimId id;
        std::int32_t hp = 100;
        gs::SimId target;
    };

    std::vector<Soldier> soldiers;                 // sorted by SimId, mirrors the unit table
    std::vector<gs::FixVec2> rally = std::vector<gs::FixVec2>(2); // per team
    std::vector<std::int32_t> kills = std::vector<std::int32_t>(2, 0);
    gs::SimWorld world;

    explicit Skirmish(std::uint64_t seed = 0x5EED5EEDULL) : world({.seed = seed}) { install(); }

    void install() {
        EXPECT_TRUE(world.register_command(
            k_rally_kind,
            gs::CommandHandler{"rally",
                               [](const gs::SimWorld&, const gs::Command& c) -> std::expected<void, engine::core::Error> {
                                   if (c.param > 1U) return std::unexpected(engine::core::make_error("team must be 0 or 1"));
                                   if (c.target.kind != gs::TargetKind::point) {
                                       return std::unexpected(engine::core::make_error("needs a point target"));
                                   }
                                   return {};
                               },
                               [this](gs::SimWorld&, const gs::Command& c) {
                                   if (c.param <= 1U && c.target.kind == gs::TargetKind::point) rally[c.param] = c.target.point;
                               }}));
        EXPECT_TRUE(world.register_system("skirmish.seek", [this](gs::SimWorld& w) { seek(w); }));
        EXPECT_TRUE(world.register_system("skirmish.combat", [this](gs::SimWorld& w) { combat(w); }));
        EXPECT_TRUE(world.register_system("skirmish.cleanup", [this](gs::SimWorld& w) { cleanup(w); }));
        EXPECT_TRUE(world.register_state(
            "skirmish", gs::StateBlock{[this](const gs::SimWorld&, gs::ByteWriter& out) { save(out); },
                                       [this](gs::SimWorld&, gs::ByteReader& in) { return load(in); }}));
    }

    // The scripted AI: runs before each tick, issuing commands like a player.
    void script(std::uint32_t next) {
        if (next == 1U || next % 1000U == 0U) {
            const std::int32_t count = next == 1U ? 40 : 10;
            for (std::uint8_t team = 0; team < 2; ++team) {
                std::vector<gs::FixVec2> positions;
                for (std::int32_t i = 0; i < count; ++i) {
                    const std::int32_t side = team == 0 ? -60 : 60;
                    positions.push_back({gs::Fix32::from_int(side + (i % 5) * 2), gs::Fix32::from_int((i / 5) * 2 - 8)});
                }
                gs::SpawnData d;
                d.def = team == 0 ? "rifle" : "rebel";
                d.team = team;
                d.owner = team;
                d.facing = gs::Angle16::from_degrees(team == 0 ? 0 : 180);
                d.radius = gs::Fix32::ratio(9, 20);
                d.positions = positions;
                gs::Command c;
                c.kind = static_cast<std::uint16_t>(gs::CommandKind::spawn);
                c.player = team;
                c.data = gs::encode_spawn(d);
                EXPECT_TRUE(world.submit(c));
            }
        }
        if (next % 250U == 0U) {
            for (std::uint8_t team = 0; team < 2; ++team) {
                gs::Command c;
                c.kind = k_rally_kind;
                c.player = team;
                c.param = team;
                c.target.kind = gs::TargetKind::point;
                const gs::Angle16 a = gs::Angle16::from_raw(static_cast<std::uint16_t>((next * 977U + team * 20000U) & 0xFFFFU));
                c.target.point = gs::direction(a) * gs::Fix32::from_int(40);
                EXPECT_TRUE(world.submit(c, 2));
            }
        }
    }

    void run_until(std::uint32_t tick) {
        while (world.tick() < tick) {
            script(world.tick() + 1U);
            world.step();
        }
    }

    // Keeps `soldiers` aligned with the unit table (both sorted by SimId).
    void sync() {
        const gs::UnitTable& u = world.units();
        std::vector<Soldier> next;
        next.reserve(u.size());
        std::size_t j = 0;
        for (std::size_t i = 0; i < u.size(); ++i) {
            while (j < soldiers.size() && soldiers[j].id < u.id[i]) ++j;
            if (j < soldiers.size() && soldiers[j].id == u.id[i]) {
                next.push_back(soldiers[j]);
            } else {
                next.push_back(Soldier{u.id[i], 100, gs::SimId{}});
            }
        }
        soldiers = std::move(next);
    }

    // Every 4 ticks (staggered by SimId) a soldier picks the nearest enemy,
    // ties broken by SimId; then each steers toward its target or its rally
    // point with a turn-rate limit, and stops in range.
    void seek(gs::SimWorld& w) {
        sync();
        gs::UnitTable& u = w.units();
        const gs::Fix32 range = gs::Fix32::from_int(4);
        const gs::Fix32 speed = gs::Fix32::ratio(7, 2);
        for (std::size_t i = 0; i < u.size(); ++i) {
            Soldier& me = soldiers[i];
            const auto target_row = me.target.valid() ? u.find(me.target) : std::nullopt;
            if (!target_row || (u.id[i].value % 4U) == (w.tick() % 4U)) {
                me.target = gs::SimId{};
                std::uint64_t best = ~std::uint64_t{0};
                for (std::size_t k = 0; k < u.size(); ++k) {
                    if (u.team[k] == u.team[i]) continue;
                    const std::uint64_t d2 = gs::length_sq_q32(u.pos[k] - u.pos[i]);
                    if (d2 < best) {
                        best = d2;
                        me.target = u.id[k];
                    }
                }
            }
            const auto row = me.target.valid() ? u.find(me.target) : std::nullopt;
            const gs::FixVec2 goal = row ? u.pos[*row] : rally[u.team[i]];
            const gs::FixVec2 to = goal - u.pos[i];
            if (gs::length(to) <= range) {
                u.vel[i] = {};
                continue;
            }
            const std::int32_t turn = std::clamp(gs::turn_between(u.facing[i], gs::heading(to)), -2048, 2048);
            u.facing[i] += gs::Angle16::from_raw(static_cast<std::uint16_t>(static_cast<std::uint32_t>(turn) & 0xFFFFU));
            u.vel[i] = gs::direction(u.facing[i]) * speed;
        }
    }

    void combat(gs::SimWorld& w) {
        const gs::UnitTable& u = w.units();
        const std::uint64_t range_sq = gs::length_sq_q32({gs::Fix32::from_int(4), gs::Fix32::zero()}) + 1U;
        for (std::size_t i = 0; i < u.size(); ++i) {
            const auto row = soldiers[i].target.valid() ? u.find(soldiers[i].target) : std::nullopt;
            if (!row || gs::length_sq_q32(u.pos[*row] - u.pos[i]) > range_sq) continue;
            const bool hit = w.rng().chance(1, 3);
            if (!hit) continue;
            const std::int32_t damage = w.rng().range(5, 15);
            soldiers[*row].hp -= damage;
        }
    }

    void cleanup(gs::SimWorld& w) {
        std::vector<gs::SimId> dead;
        for (std::size_t i = 0; i < soldiers.size(); ++i) {
            if (soldiers[i].hp > 0) continue;
            dead.push_back(soldiers[i].id);
            ++kills[1U - w.units().team[i]];
        }
        w.units().remove(dead);
        sync();
    }

    void save(gs::ByteWriter& out) const {
        out.u32(static_cast<std::uint32_t>(soldiers.size()));
        for (const Soldier& s : soldiers) {
            out.id(s.id);
            out.i32(s.hp);
            out.id(s.target);
        }
        for (const gs::FixVec2& p : rally) out.vec(p);
        for (const std::int32_t k : kills) out.i32(k);
    }

    bool load(gs::ByteReader& in) {
        const std::uint32_t n = in.u32();
        if (!in.ok() || n > in.remaining() / 12U) return false;
        soldiers.assign(n, Soldier{});
        for (Soldier& s : soldiers) {
            s.id = in.id();
            s.hp = in.i32();
            s.target = in.id();
        }
        for (gs::FixVec2& p : rally) p = in.vec();
        for (std::int32_t& k : kills) k = in.i32();
        return in.ok();
    }
};

} // namespace sim_test
