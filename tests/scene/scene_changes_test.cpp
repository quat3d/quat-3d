// SceneChangeLog (A11.2): scene changes reach the event ring once per frame,
// coalesced per entity and bounded per frame.

#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

#include "engine/core/event_ring.hpp"
#include "engine/scene/component_json.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/scene.hpp"
#include "engine/scene/scene_changes.hpp"

namespace {

using engine::core::Event;
using engine::core::EventKind;
using engine::core::EventRing;
using engine::scene::Scene;
using engine::scene::SceneChangeLog;

std::vector<Event> drain(Scene& scene, EventRing& ring, std::size_t budget = 256) {
    auto* log = engine::scene::change_log(scene.registry());
    EXPECT_NE(log, nullptr);
    const std::uint64_t before = ring.last_seq();
    if (log != nullptr) (void)log->flush(ring, 1.5, budget);
    return ring.query(before, 10'000).events;
}

std::uint32_t id(entt::entity e) { return static_cast<std::uint32_t>(entt::to_integral(e)); }

TEST(SceneChanges, NewSceneReportsALoadFirst) {
    Scene scene;
    EventRing ring(64);
    const auto events = drain(scene, ring);
    ASSERT_EQ(events.size(), 1U);
    EXPECT_EQ(events[0].kind, EventKind::scene_loaded);
    EXPECT_EQ(events[0].time_s, 1.5);
    EXPECT_TRUE(drain(scene, ring).empty()) << "a flush starts a new frame";
}

TEST(SceneChanges, OneEventPerEntityAndFrame) {
    Scene scene;
    EventRing ring(64);
    (void)drain(scene, ring);

    const entt::entity a = scene.create_entity("A");
    const entt::entity b = scene.create_entity("B");
    (void)drain(scene, ring);

    // A created entity edited in the same frame is just created; an existing
    // one edited twice is one component_changed naming both components.
    const entt::entity c = scene.create_entity("C");
    auto& r = scene.registry();
    ASSERT_TRUE(engine::scene::apply_component(r, c, "point_light", {{"radius", 2.0}}, true));
    ASSERT_TRUE(engine::scene::apply_component(r, a, "point_light", {{"radius", 3.0}}, true));
    ASSERT_TRUE(engine::scene::apply_component(r, a, "transform", {{"position", {1, 2, 3}}}, true));
    r.destroy(b);
    const auto events = drain(scene, ring);
    ASSERT_EQ(events.size(), 3U);
    EXPECT_EQ(events[0].kind, EventKind::component_changed);
    EXPECT_EQ(events[0].entity_a, id(a));
    const std::uint64_t want = SceneChangeLog::component_bit("point_light") |
                               SceneChangeLog::component_bit("transform");
    EXPECT_NE(SceneChangeLog::component_bit("point_light"), 0U);
    EXPECT_EQ(events[0].components, want);
    EXPECT_EQ(events[1].kind, EventKind::entity_destroyed);
    EXPECT_EQ(events[1].entity_a, id(b));
    EXPECT_EQ(events[2].kind, EventKind::entity_created);
    EXPECT_EQ(events[2].entity_a, id(c));
}

TEST(SceneChanges, FailedWritesAndTransientEntitiesLeaveNothing) {
    Scene scene;
    EventRing ring(64);
    (void)drain(scene, ring);
    const entt::entity a = scene.create_entity("A");
    (void)drain(scene, ring);

    auto& r = scene.registry();
    EXPECT_FALSE(engine::scene::apply_component(r, a, "point_light", {{"radius", -1.0}}, true));
    EXPECT_FALSE(engine::scene::remove_component(r, a, "rigidbody"));
    const entt::entity t = scene.create_entity("Temp");
    r.destroy(t);
    EXPECT_TRUE(drain(scene, ring).empty());

    // Removing a component is a change too; an in-place edit names no
    // component.
    ASSERT_TRUE(engine::scene::apply_component(r, a, "point_light", {{"radius", 1.0}}, true));
    (void)drain(scene, ring);
    EXPECT_TRUE(engine::scene::remove_component(r, a, "point_light"));
    auto events = drain(scene, ring);
    ASSERT_EQ(events.size(), 1U);
    EXPECT_EQ(events[0].components, SceneChangeLog::component_bit("point_light"));
    engine::scene::mark_component_changed(r, a);
    events = drain(scene, ring);
    ASSERT_EQ(events.size(), 1U);
    EXPECT_EQ(events[0].kind, EventKind::component_changed);
    EXPECT_EQ(events[0].components, 0U);
}

TEST(SceneChanges, BigFramesCollapseIntoOneEvent) {
    Scene scene;
    EventRing ring(64);
    (void)drain(scene, ring);
    for (int i = 0; i < 40; ++i) (void)scene.create_entity();
    const auto events = drain(scene, ring, 16);
    ASSERT_EQ(events.size(), 1U);
    EXPECT_EQ(events[0].kind, EventKind::scene_changed);
    EXPECT_EQ(events[0].components, 40U);
}

TEST(SceneChanges, LoadsSelectionAndFiles) {
    Scene scene;
    EventRing ring(64);
    (void)drain(scene, ring);
    auto* log = engine::scene::change_log(scene.registry());
    ASSERT_NE(log, nullptr);

    // A load supersedes the frame's entity events.
    (void)scene.create_entity("Gone");
    log->scene_loaded();
    const entt::entity sel = scene.create_entity("Picked");
    log->selection_changed(sel);
    log->file_changed(EventKind::script_changed);
    log->file_changed(EventKind::script_changed);
    log->file_changed(EventKind::shader_changed);
    const auto events = drain(scene, ring);
    ASSERT_EQ(events.size(), 4U);
    EXPECT_EQ(events[0].kind, EventKind::scene_loaded);
    EXPECT_EQ(events[1].kind, EventKind::selection_changed);
    EXPECT_EQ(events[1].entity_a, id(sel));
    EXPECT_EQ(events[2].kind, EventKind::script_changed);
    EXPECT_EQ(events[3].kind, EventKind::shader_changed);

    log->selection_changed(entt::null);
    const auto cleared = drain(scene, ring);
    ASSERT_EQ(cleared.size(), 1U);
    EXPECT_EQ(cleared[0].entity_a, Event::no_entity);
}

TEST(SceneChanges, MovedScenesKeepReporting) {
    Scene first;
    Scene scene = std::move(first);
    EventRing ring(64);
    (void)drain(scene, ring);
    const entt::entity e = scene.create_entity("After move");
    const auto events = drain(scene, ring);
    ASSERT_EQ(events.size(), 1U);
    EXPECT_EQ(events[0].entity_a, id(e));
}

TEST(SceneChanges, ReparentsAndRenamesAreReported) {
    Scene scene;
    EventRing ring(64);
    const entt::entity a = scene.create_entity("A");
    const entt::entity b = scene.create_entity("B");
    const entt::entity child = scene.create_entity("Child");
    ASSERT_TRUE(scene.set_parent(child, a));
    (void)drain(scene, ring);

    // Moving the child touches it and both parents' child lists.
    ASSERT_TRUE(scene.set_parent(child, b));
    auto events = drain(scene, ring);
    ASSERT_EQ(events.size(), 3U);
    for (const Event& e : events) EXPECT_EQ(e.kind, EventKind::component_changed);
    EXPECT_EQ(events[0].entity_a, id(a));
    EXPECT_EQ(events[1].entity_a, id(b));
    EXPECT_EQ(events[2].entity_a, id(child));

    // A refused re-parent (a cycle) reports nothing.
    EXPECT_FALSE(scene.set_parent(b, child));
    EXPECT_TRUE(drain(scene, ring).empty());

    // Renames through the registry (remote scene.update, scene files).
    scene.registry().emplace_or_replace<engine::scene::Name>(a, "Renamed");
    events = drain(scene, ring);
    ASSERT_EQ(events.size(), 1U);
    EXPECT_EQ(events[0].entity_a, id(a));
}

// Notes (script errors, play / pause, behaviour-tree status) are the
// gameplay events' memory bound: at most notes_per_frame per frame, the rest
// reported as dropped once, in noted order.
TEST(SceneChanges, NotesAreCappedPerFrameAndTheRestCountAsDropped) {
    constexpr std::size_t cap = SceneChangeLog::notes_per_frame;
    SceneChangeLog log;
    EventRing ring(2 * cap);
    for (std::size_t i = 0; i < cap + 10; ++i) log.note(EventKind::bt_status, 7, i);
    EXPECT_FALSE(log.empty()) << "dropped notes alone still need a flush";
    EXPECT_EQ(log.flush(ring, 1.0, 256), cap);

    const auto first = ring.query(0, 10 * cap);
    ASSERT_EQ(first.events.size(), cap);
    EXPECT_EQ(first.dropped, 10U) << "the ten notes past the cap";
    for (std::size_t i = 0; i < cap; ++i) {
        EXPECT_EQ(first.events[i].kind, EventKind::bt_status);
        EXPECT_EQ(first.events[i].entity_a, 7U);
        EXPECT_EQ(first.events[i].components, i) << "in noted order";
    }

    // The next frame starts a fresh budget, with no drops carried over.
    log.note(EventKind::script_error, 9, 42);
    EXPECT_EQ(log.flush(ring, 2.0, 256), 1U);
    const auto second = ring.query(first.cursor, 10 * cap);
    EXPECT_EQ(second.dropped, 0U);
    ASSERT_EQ(second.events.size(), 1U);
    EXPECT_EQ(second.events[0].kind, EventKind::script_error);
    EXPECT_EQ(second.events[0].components, 42U);
    EXPECT_TRUE(log.empty());
    EXPECT_EQ(log.flush(ring, 3.0, 256), 0U);
    EXPECT_EQ(ring.query(second.cursor, 10).dropped, 0U) << "an empty frame drops nothing";
}

TEST(SceneChanges, EventKindsHaveNames) {
    for (std::size_t i = 0; i < engine::core::k_event_kind_count; ++i) {
        EXPECT_NE(engine::core::to_string(static_cast<EventKind>(i)), "unknown") << i;
    }
}

} // namespace
