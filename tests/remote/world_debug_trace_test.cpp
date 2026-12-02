// debug.trace, the debug.log entity filter, the new events.poll kinds and
// physics.contacts (issue #330), on rings the test fills.

#include <cstdint>
#include <string>

#include <gtest/gtest.h>

#include "engine/core/event_ring.hpp"
#include "engine/core/log.hpp"
#include "engine/scene/components.hpp"
#include "remote/world_fixture.hpp"

namespace {

using quat::test::Json;
namespace code = engine::remote::rpc_code;
namespace core = engine::core;

// The process log ring: events are stamped on its clock (Event::log_time_s),
// so the trace's merge order holds only against it. Queries start after the
// lines earlier tests left (`mark`).
class DebugTrace : public quat::test::WorldCommands {
protected:
    core::LogRing&  log = core::log_ring();
    std::uint64_t   mark = 0;
    core::EventRing scene_ring{256};
    core::EventRing physics_ring{256};
    std::uint32_t   guard = 0;
    std::uint32_t   other = 0;

    void SetUp() override {
        services.log_ring = &log;
        mark = log.last_seq();
        services.scene_event_ring = &scene_ring;
        services.event_ring = &physics_ring;
        register_commands();
        guard = entt::to_integral(scene.create_entity("guard"));
        other = entt::to_integral(scene.create_entity("crate"));
    }

    [[nodiscard]] Json from_mark() const { return Json{{"log", mark}}; }

    void event(core::EventRing& ring, core::EventKind kind, std::uint32_t a, std::uint32_t b = core::Event::no_entity,
               std::uint64_t components = 0) {
        core::Event e;
        e.kind = kind;
        e.entity_a = a;
        e.entity_b = b;
        e.components = components;
        (void)ring.push(e);
    }
};

TEST_F(DebugTrace, MergesOneEntitysLogSceneAndPhysicsInOrder) {
    (void)log.push(core::LogLevel::info, "script", "guard.lua: patrolling", guard);
    (void)log.push(core::LogLevel::info, "script", "crate.lua: idle", other);
    (void)log.push(core::LogLevel::info, "test", "untagged");
    event(scene_ring, core::EventKind::bt_status, guard, core::Event::no_entity, 2); // running
    event(physics_ring, core::EventKind::contact_added, guard, other);
    event(scene_ring, core::EventKind::component_changed, other);
    const std::uint64_t err = log.push(core::LogLevel::error, "script", "guard.lua stopped: boom", guard);
    event(scene_ring, core::EventKind::script_error, guard, core::Event::no_entity, err);

    const Json t = ok("debug.trace", {{"entity", "guard"}, {"since", from_mark()}});
    EXPECT_EQ(t["name"], "guard");
    const Json& tl = t["timeline"];
    ASSERT_EQ(tl.size(), 5U) << t.dump();
    EXPECT_EQ(tl[0]["source"], "log");
    EXPECT_EQ(tl[0]["message"], "guard.lua: patrolling");
    EXPECT_EQ(tl[1]["kind"], "bt_status");
    EXPECT_EQ(tl[1]["status"], "running");
    EXPECT_EQ(tl[2]["source"], "physics");
    EXPECT_EQ(tl[2]["kind"], "contact_added");
    EXPECT_EQ(tl[2]["name_b"], "crate");
    EXPECT_EQ(tl[3]["level"], "error");
    EXPECT_EQ(tl[4]["kind"], "script_error");
    EXPECT_EQ(tl[4]["log_seq"], err) << "points at the line saying why";
    for (std::size_t i = 1; i < tl.size(); ++i) EXPECT_LE(tl[i - 1]["t"].get<double>(), tl[i]["t"].get<double>());
    EXPECT_EQ(t["more"], false);

    // Incremental: the cursors return only what is new.
    (void)log.push(core::LogLevel::warn, "script", "guard.lua: again", guard);
    const Json next = ok("debug.trace", {{"entity", guard}, {"since", t["cursors"]}});
    ASSERT_EQ(next["timeline"].size(), 1U) << next.dump();
    EXPECT_EQ(next["timeline"][0]["message"], "guard.lua: again");

    // Paged by max: the cursors stop at the last entry returned.
    const Json page = ok("debug.trace", {{"entity", guard}, {"max", 2}, {"since", from_mark()}});
    EXPECT_EQ(page["timeline"].size(), 2U);
    EXPECT_EQ(page["more"], true);
    const Json rest = ok("debug.trace", {{"entity", guard}, {"since", page["cursors"]}});
    EXPECT_EQ(rest["timeline"].size(), 4U) << rest.dump();

    // Only some sources.
    const Json logs = ok("debug.trace", {{"entity", guard}, {"sources", {"log"}}, {"since", from_mark()}});
    EXPECT_EQ(logs["timeline"].size(), 3U);
}

TEST_F(DebugTrace, TracesADestroyedEntityByIdAndValidates) {
    (void)log.push(core::LogLevel::info, "script", "x.lua: last words", 4242);
    const Json t = ok("debug.trace", {{"entity", 4242}, {"since", from_mark()}});
    EXPECT_EQ(t["destroyed"], true);
    EXPECT_EQ(t["timeline"].size(), 1U);
    std::string m = err("debug.trace", Json::object(), code::invalid_params);
    EXPECT_NE(m.find("entity: required"), std::string::npos) << m;
    m = err("debug.trace", {{"entity", guard}, {"sources", {"audio"}}}, code::invalid_params);
    EXPECT_NE(m.find("unknown source"), std::string::npos) << m;
    m = err("debug.trace", {{"entity", guard}, {"since", {{"lgo", 1}}}}, code::invalid_params);
    EXPECT_NE(m.find("lgo"), std::string::npos) << m;
}

TEST_F(DebugTrace, DebugLogFiltersAndReportsTheEntity) {
    (void)log.push(core::LogLevel::info, "script", "guard.lua: hi", guard);
    (void)log.push(core::LogLevel::info, "script", "crate.lua: hi", other);
    const Json r = ok("debug.log", {{"entity", "guard"}, {"since_seq", mark}});
    ASSERT_EQ(r["lines"].size(), 1U);
    EXPECT_EQ(r["lines"][0]["entity"], guard);
    const Json all = ok("debug.log", {{"since_seq", mark}, {"category", "script"}});
    EXPECT_EQ(all["lines"].size(), 2U);
}

TEST_F(DebugTrace, EventsPollReportsTheNewKinds) {
    event(scene_ring, core::EventKind::play_started, core::Event::no_entity);
    event(scene_ring, core::EventKind::sim_paused, core::Event::no_entity);
    event(scene_ring, core::EventKind::bt_status, guard, core::Event::no_entity, 1);
    const Json r = ok("events.poll", {{"stream", "scene"}, {"kinds", {"play_started", "sim_paused", "bt_status"}}});
    ASSERT_EQ(r["events"].size(), 3U) << r.dump();
    EXPECT_EQ(r["events"][0]["kind"], "play_started");
    EXPECT_EQ(r["events"][2]["status"], "failure");
    const std::string m = err("events.poll", {{"stream", "physics"}, {"kinds", {"script_error"}}}, code::invalid_params);
    EXPECT_NE(m.find("scene"), std::string::npos) << m;
}

TEST_F(DebugTrace, ContactsNeedThePhysicsWorld) {
    const std::string m = err("physics.contacts", {{"entity", guard}}, code::unavailable);
    EXPECT_NE(m.find("sim.play"), std::string::npos) << m;
}

} // namespace
