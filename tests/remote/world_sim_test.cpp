// sim.* and units.* (ROADMAP G21.0, docs/design/rts.md §12): the remote
// surface of the deterministic simulation, on a bare scene whose session is
// started the way Play starts it.

#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "engine/scene/sim_session.hpp"
#include "engine/sim/replay.hpp"
#include "remote/world_fixture.hpp"
#include "support/temp_dir.hpp"

namespace {

using quat::test::Json;
namespace code = engine::remote::rpc_code;
namespace s = engine::scene;

bool contains(const std::string& haystack, const std::string& needle) {
    return haystack.find(needle) != std::string::npos;
}

class SimCommands : public quat::test::WorldCommands {
protected:
    quat::test::TempDir dir{"sim-commands"};

    void SetUp() override {
        services.project_root = [this] { return dir.path(); };
        register_commands();
    }
    // What Play does for a scene with a sim_world component.
    void play(std::uint64_t seed = 7) {
        const entt::entity e = reg().create();
        reg().emplace<s::SimWorldSettings>(e, s::SimWorldSettings{.seed = seed, .tick_hz = 20});
        ASSERT_TRUE(s::start_sim_if_configured(reg()));
    }
};

TEST_F(SimCommands, WithoutASimulation) {
    EXPECT_EQ(ok("sim.status")["running"], false);
    const std::string msg = err("sim.step", Json::object(), code::unavailable);
    EXPECT_TRUE(contains(msg, "sim_world")) << msg;
    err("units.spawn", {{"def", "tank"}, {"positions", {{0, 0}}}}, code::unavailable);
    err("units.query", Json::object(), code::unavailable);
}

TEST_F(SimCommands, SpawnStepQuery) {
    play();
    const Json spawned = ok("units.spawn", {{"def", "tank"}, {"team", 1}, {"player", 1}, {"positions", {{1, 2}, {3.5, -4}}},
                                            {"facing_deg", 90}});
    EXPECT_EQ(spawned["tick"], 1);
    EXPECT_EQ(spawned["count"], 2);
    EXPECT_EQ(ok("units.query")["total"], 0) << "units appear at their tick";

    const Json stepped = ok("sim.step");
    EXPECT_EQ(stepped["tick"], 1);
    EXPECT_TRUE(stepped["hash"].get<std::string>().starts_with("0x"));

    const Json q = ok("units.query");
    ASSERT_EQ(q["total"], 2);
    const Json& u = q["units"][1];
    EXPECT_EQ(u["sim_id"], 2);
    EXPECT_EQ(u["def"], "tank");
    EXPECT_EQ(u["team"], 1);
    EXPECT_EQ(u["player"], 1);
    EXPECT_EQ(u["pos"], Json::array({3.5, -4.0}));
    EXPECT_EQ(u["facing_deg"], 90.0);
    EXPECT_EQ(u["radius"], 0.5);
    // The mirror entity exists and sits at the unit's ground position.
    ASSERT_TRUE(u["id"].is_number_integer());
    const entt::entity e = entity(u["id"]);
    ASSERT_TRUE(reg().valid(e));
    EXPECT_EQ(reg().get<s::SimUnitView>(e).sim_id, 2U);
    const glm::mat4& world = reg().get<s::Transform>(e).world;
    EXPECT_FLOAT_EQ(world[3].x, 3.5F);
    EXPECT_FLOAT_EQ(world[3].z, -4.0F);
    EXPECT_EQ(reg().get<s::Name>(e).value, "tank#2");
}

TEST_F(SimCommands, SpawnGridAndQueryFilters) {
    play();
    ok("units.spawn", {{"def", "inf"}, {"grid", {{"origin", {0, 0}}, {"cols", 4}, {"rows", 3}, {"spacing", 2}}}});
    ok("units.spawn", {{"def", "tank"}, {"team", 2}, {"positions", {{100, 100}}}});
    ok("sim.step");
    EXPECT_EQ(ok("units.query")["total"], 13);
    EXPECT_EQ(ok("units.query", {{"team", 2}})["total"], 1);
    EXPECT_EQ(ok("units.query", {{"def", "inf"}})["total"], 12);
    EXPECT_EQ(ok("units.query", {{"def", "missing"}})["total"], 0);
    EXPECT_EQ(ok("units.query", {{"ids", {1, 13, 99}}})["total"], 2);
    EXPECT_EQ(ok("units.query", {{"region", {{"rect", {-1, -1, 2, 2}}}}})["total"], 4);
    EXPECT_EQ(ok("units.query", {{"region", {{"circle", {{"center", {0, 0}}, {"radius", 2}}}}}})["total"], 3);
    // Paging: limit, then continue after the last returned sim id.
    const Json page = ok("units.query", {{"limit", 5}});
    EXPECT_EQ(page["units"].size(), 5U);
    EXPECT_EQ(page["total"], 13);
    EXPECT_EQ(page["next_after"], 5);
    const Json rest = ok("units.query", {{"after", 5}, {"limit", 100}});
    EXPECT_EQ(rest["units"].size(), 8U);
    EXPECT_TRUE(rest["next_after"].is_null());
}

TEST_F(SimCommands, ErrorsNameTheField) {
    play();
    EXPECT_TRUE(contains(err("units.spawn", {{"positions", {{0, 0}}}}, code::invalid_params), "units.spawn.def"));
    EXPECT_TRUE(contains(err("units.spawn", {{"def", "x"}}, code::invalid_params), "exactly one of positions"));
    EXPECT_TRUE(contains(err("units.spawn", {{"def", "x"}, {"positions", {{0, 0}, {20000, 0}}}}, code::invalid_params),
                         "units.spawn.positions[1]"));
    EXPECT_TRUE(contains(err("units.spawn", {{"def", "x"}, {"positions", {{0, 0}}}, {"team", 300}}, code::invalid_params),
                         "team"));
    EXPECT_TRUE(contains(err("units.spawn", {{"def", "x"}, {"positions", {{0, 0}}}, {"bogus", 1}}, code::invalid_params),
                         "unknown field"));
    EXPECT_TRUE(contains(err("units.spawn", {{"def", "x"}, {"grid", {{"origin", {0, 0}}, {"cols", 200}, {"rows", 200}}}},
                             code::invalid_params),
                         "at most 10000"));
    EXPECT_TRUE(contains(err("units.query", {{"region", {{"rect", {0, 0, 1}}}}}, code::invalid_params), "region.rect"));
    EXPECT_TRUE(contains(err("units.query", {{"ids", {0}}}, code::invalid_params), "units.query.ids[0]"));
    EXPECT_TRUE(contains(err("sim.step", {{"ticks", 0}}, code::invalid_params), "ticks"));
    EXPECT_TRUE(contains(err("sim.speed", Json::object(), code::invalid_params), "factor: required"));
    EXPECT_TRUE(contains(err("sim.speed", {{"factor", 100}}, code::invalid_params), "factor"));
    EXPECT_TRUE(contains(err("sim.pause", Json::object(), code::invalid_params), "paused: required"));
    EXPECT_TRUE(contains(err("sim.record", {{"op", "rewind"}}, code::invalid_params), "start"));
}

TEST_F(SimCommands, PauseSpeedAndHashes) {
    play();
    EXPECT_EQ(ok("sim.pause", {{"paused", true}})["paused"], true);
    EXPECT_EQ(ok("sim.speed", {{"factor", 2}})["speed"], 2.0);
    const Json status = ok("sim.status");
    EXPECT_EQ(status["running"], true);
    EXPECT_EQ(status["paused"], true);
    EXPECT_EQ(status["tick_hz"], 20);
    EXPECT_EQ(status["seed"], 7);
    ok("sim.step", {{"ticks", 5}});
    const Json one = ok("sim.hash", {{"tick", 3}});
    ASSERT_EQ(one["hashes"].size(), 1U);
    EXPECT_EQ(one["hashes"][0]["tick"], 3);
    const Json range = ok("sim.hash", {{"range", {0, 5}}});
    EXPECT_EQ(range["hashes"].size(), 6U);
    EXPECT_EQ(range["hashes"][5]["hash"], ok("sim.status")["hash"]);
    EXPECT_TRUE(contains(err("sim.hash", {{"tick", 99}}, code::not_found), "not in the hash history"));
    EXPECT_TRUE(contains(err("sim.hash", {{"tick", 1}, {"range", {0, 1}}}, code::invalid_params), "not both"));
}

TEST_F(SimCommands, RecordThenReplayVerifies) {
    play();
    ok("units.spawn", {{"def", "inf"}, {"grid", {{"origin", {0, 0}}, {"cols", 3}, {"rows", 3}}}});
    EXPECT_EQ(ok("sim.record", {{"op", "start"}})["recording"], true);
    EXPECT_TRUE(contains(err("sim.record", {{"op", "start"}}, code::invalid_params), "already recording"));
    ok("sim.step", {{"ticks", 3}});
    ok("units.spawn", {{"def", "tank"}, {"positions", {{9, 9}}}});
    ok("sim.step", {{"ticks", 10}});
    const Json status = ok("sim.status");
    EXPECT_EQ(status["recording"]["ticks"], 13);
    const std::string final_hash = status["hash"];

    EXPECT_TRUE(contains(err("sim.record", {{"op", "stop"}, {"path", "../out.qreplay"}}, code::invalid_params), "path"));
    const Json saved = ok("sim.record", {{"op", "stop"}, {"path", "replays/test.qreplay"}});
    EXPECT_EQ(saved["ticks"], 13);
    EXPECT_EQ(saved["commands"], 2);
    EXPECT_EQ(saved["start_tick"], 0);
    EXPECT_EQ(saved["end_tick"], 13);
    EXPECT_GT(saved["bytes"].get<std::size_t>(), 0U);

    // Change the live world, then replay: the replay rebuilds it exactly.
    ok("units.spawn", {{"def", "extra"}, {"positions", {{50, 50}}}});
    ok("sim.step", {{"ticks", 4}});
    const Json r = ok("sim.replay", {{"path", "replays/test.qreplay"}});
    EXPECT_EQ(r["ok"], true);
    EXPECT_EQ(r["tick"], 13);
    EXPECT_TRUE(r["first_mismatch_tick"].is_null());
    EXPECT_EQ(ok("sim.status")["hash"], final_hash);
    EXPECT_EQ(ok("units.query")["total"], 10);
    EXPECT_EQ(ok("units.query", {{"def", "extra"}})["total"], 0) << "the mirror follows the replayed world";

    EXPECT_TRUE(contains(err("sim.replay", {{"path", "replays/missing.qreplay"}}, code::not_found), "cannot read"));
}

TEST_F(SimCommands, ReplayInPlayModeAdvancesWithTheFrameLoop) {
    play();
    ok("units.spawn", {{"def", "inf"}, {"positions", {{0, 0}}}});
    ok("sim.record", {{"op", "start"}});
    ok("sim.step", {{"ticks", 6}});
    ok("sim.record", {{"op", "stop"}, {"path", "r.qreplay"}});
    const Json started = ok("sim.replay", {{"path", "r.qreplay"}, {"mode", "play"}});
    EXPECT_EQ(started["playing"], true);
    EXPECT_EQ(started["end_tick"], 6);
    s::SimSession* session = s::find_sim_session(reg());
    ASSERT_NE(session, nullptr);
    for (int frame = 0; frame < 30; ++frame) session->frame(reg(), 16667);
    const Json status = ok("sim.status");
    EXPECT_EQ(status["tick"], 6) << "the replay stops at its end";
    EXPECT_EQ(status["paused"], true) << "and pauses there";
    EXPECT_TRUE(status["replay"].is_null());
}

namespace {

std::vector<std::byte> read_file(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    const std::vector<char> chars((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::vector<std::byte> out(chars.size());
    for (std::size_t i = 0; i < chars.size(); ++i) out[i] = static_cast<std::byte>(chars[i]);
    return out;
}

void write_file(const std::filesystem::path& p, const std::vector<std::byte>& bytes) {
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

} // namespace

// A replay that cannot start leaves the live simulation exactly as it was:
// its tick, hash, units, pending commands and the next sim id.
TEST_F(SimCommands, ARefusedReplayLeavesTheSessionUnchanged) {
    play();
    ok("units.spawn", {{"def", "inf"}, {"positions", {{0, 0}, {1, 0}}}});
    ok("sim.record", {{"op", "start"}});
    ok("sim.step", {{"ticks", 3}});
    ok("sim.record", {{"op", "stop"}, {"path", "good.qreplay"}});
    auto parsed = engine::sim::parse_replay(read_file(dir.path() / "good.qreplay"));
    ASSERT_TRUE(parsed.has_value());

    engine::sim::Replay malformed = *parsed; // a snapshot whose last block is cut short
    malformed.snapshot.pop_back();
    write_file(dir.path() / "malformed.qreplay", engine::sim::write_replay(malformed));
    // Live state to protect: tick 6, three units, a spawn still pending.
    ok("units.spawn", {{"def", "tank"}, {"positions", {{5, 5}}}});
    ok("sim.step", {{"ticks", 2}});
    // A well-formed file whose snapshot (this world at tick 5) disagrees with
    // its header's start tick (0): it loads, then is refused.
    engine::sim::Replay mismatched = *parsed;
    mismatched.snapshot = s::find_sim_session(reg())->world().save();
    write_file(dir.path() / "mismatched.qreplay", engine::sim::write_replay(mismatched));
    ok("sim.step"); // move on, so a loaded snapshot would show
    const Json pending = ok("units.spawn", {{"def", "jeep"}, {"positions", {{6, 6}}}});
    const Json before = ok("sim.status");
    const Json units_before = ok("units.query");
    const Json hashes_before = ok("sim.hash", {{"range", {0, before["tick"]}}});
    ASSERT_EQ(before["pending"], 1);

    for (const char* file : {"malformed.qreplay", "mismatched.qreplay"}) {
        const std::string msg = err("sim.replay", {{"path", file}}, code::invalid_params);
        EXPECT_TRUE(contains(msg, "sim.replay.path")) << msg;
        const Json after = ok("sim.status");
        EXPECT_EQ(after["tick"], before["tick"]) << file;
        EXPECT_EQ(after["hash"], before["hash"]) << file;
        EXPECT_EQ(after["pending"], 1) << file;
        EXPECT_TRUE(after["replay"].is_null()) << file;
        EXPECT_EQ(ok("units.query"), units_before) << file;
        EXPECT_EQ(ok("sim.hash", {{"range", {0, before["tick"]}}}), hashes_before) << file << ": history kept";
    }
    // The pending spawn still applies at its tick, with the next fresh id.
    ok("sim.step");
    const Json q = ok("units.query", {{"def", "jeep"}});
    ASSERT_EQ(q["total"], 1);
    EXPECT_EQ(q["units"][0]["sim_id"], 4);
    EXPECT_EQ(q["tick"], pending["tick"]);
}

TEST_F(SimCommands, CommandsAreRefusedWhileAReplayPlays) {
    play();
    ok("units.spawn", {{"def", "inf"}, {"positions", {{0, 0}}}});
    ok("sim.record", {{"op", "start"}});
    ok("sim.step", {{"ticks", 4}});
    ok("sim.record", {{"op", "stop"}, {"path", "r.qreplay"}});
    EXPECT_TRUE(ok("sim.status")["last_replay"].is_null());
    ok("sim.replay", {{"path", "r.qreplay"}, {"mode", "play"}});
    const std::string msg = err("units.spawn", {{"def", "x"}, {"positions", {{1, 1}}}}, code::invalid_params);
    EXPECT_TRUE(contains(msg, "a replay is playing")) << msg;
    ok("sim.step", {{"ticks", 10}}); // runs the replay to its end, and stops there
    const Json status = ok("sim.status");
    EXPECT_EQ(status["tick"], 4);
    EXPECT_EQ(status["paused"], true);
    EXPECT_TRUE(status["replay"].is_null());
    ASSERT_TRUE(status["last_replay"].is_object());
    EXPECT_EQ(status["last_replay"]["tick"], 4);
    EXPECT_EQ(status["last_replay"]["end_tick"], 4);
    EXPECT_TRUE(status["last_replay"]["first_mismatch_tick"].is_null());
    EXPECT_TRUE(status["last_replay"]["error"].is_null());
    ok("units.spawn", {{"def", "x"}, {"positions", {{1, 1}}}}); // live again
}

// A refused sim.replay while another plays leaves that one playing.
TEST_F(SimCommands, ARefusedReplayDoesNotDerailTheOnePlaying) {
    play();
    ok("units.spawn", {{"def", "inf"}, {"positions", {{0, 0}}}});
    ok("sim.record", {{"op", "start"}});
    ok("sim.step", {{"ticks", 8}});
    ok("sim.record", {{"op", "stop"}, {"path", "good.qreplay"}});
    // A different, longer recording, made unloadable: were it to replace the
    // player in progress, the replay's end tick would change.
    ok("sim.record", {{"op", "start"}});
    ok("sim.step", {{"ticks", 12}});
    ok("sim.record", {{"op", "stop"}, {"path", "long.qreplay"}});
    auto parsed = engine::sim::parse_replay(read_file(dir.path() / "long.qreplay"));
    ASSERT_TRUE(parsed.has_value());
    parsed->snapshot.pop_back();
    write_file(dir.path() / "bad.qreplay", engine::sim::write_replay(*parsed));

    ok("sim.replay", {{"path", "good.qreplay"}, {"mode", "play"}});
    ok("sim.step", {{"ticks", 3}});
    const Json playing = ok("sim.status");
    ASSERT_TRUE(playing["replay"].is_object());
    EXPECT_EQ(playing["replay"]["tick"], 3);
    err("sim.replay", {{"path", "bad.qreplay"}, {"mode", "play"}}, code::invalid_params);
    const Json still = ok("sim.status");
    EXPECT_EQ(still["tick"], 3);
    EXPECT_EQ(still["hash"], playing["hash"]);
    ASSERT_TRUE(still["replay"].is_object()) << "the replay in progress keeps playing";
    EXPECT_EQ(still["replay"]["end_tick"], 8);
    ok("sim.step", {{"ticks", 10}});
    const Json done = ok("sim.status");
    EXPECT_EQ(done["tick"], 8);
    EXPECT_TRUE(done["last_replay"]["first_mismatch_tick"].is_null()) << "it reproduced the recording";
    EXPECT_TRUE(done["last_replay"]["error"].is_null());
}

TEST_F(SimCommands, StoppingTheSessionRemovesItsMirror) {
    play();
    ok("units.spawn", {{"def", "inf"}, {"positions", {{0, 0}, {1, 1}}}});
    ok("sim.step");
    EXPECT_EQ(reg().view<s::SimUnitView>().size(), 2U);
    s::stop_sim_session(reg());
    EXPECT_EQ(reg().view<s::SimUnitView>().size(), 0U);
    EXPECT_EQ(ok("sim.status")["running"], false);
}

} // namespace
