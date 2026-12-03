// scene.snapshot / scene.snapshots / scene.diff (issue #328): what changed
// between two moments, and the bounded, expiring snapshot list.

#include <chrono>
#include <cstdint>
#include <string>
#include <unordered_set>
#include <utility>

#include <gtest/gtest.h>

#include "engine/scene/components.hpp"
#include "remote/world/scene_diff.hpp"
#include "remote/world_fixture.hpp"

namespace {

using quat::test::Json;
namespace code = engine::remote::rpc_code;
namespace s = engine::scene;
namespace w = engine::remote::world;

class SceneDiff : public quat::test::WorldCommands {
protected:
    void SetUp() override { register_commands(); }

    std::uint32_t create(const std::string& name, const Json& components) {
        return ok("scene.create", {{"name", name}, {"components", components}})["id"].get<std::uint32_t>();
    }

    // The change entries of entity `id` in a diff's `changed` list.
    static Json changes_of(const Json& diff, std::uint32_t id) {
        for (const Json& c : diff["changed"]) {
            if (c["entity"] == id) return c;
        }
        return nullptr;
    }
};

TEST_F(SceneDiff, ReportsAddedRemovedAndChangedFields) {
    const std::uint32_t crate = create("crate", {{"transform", {{"position", {1, 2, 3}}}},
                                                 {"primitive", {{"shape", "cube"}}}});
    const std::uint32_t doomed = create("doomed", Json::object());
    const std::uint32_t lamp = create("lamp", {{"point_light", {{"radius", 2}}}});
    const Json snap = ok("scene.snapshot", {{"label", "before"}});
    EXPECT_EQ(snap["id"], 1);
    EXPECT_EQ(snap["label"], "before");
    EXPECT_EQ(snap["entities"], 3);
    EXPECT_TRUE(snap["evicted"].empty());

    ok("scene.update", {{"entity", "crate"},
                        {"name", "red crate"},
                        {"components", {{"transform", {{"position", {1, 5, 3}}}}, {"rigidbody", Json::object()}}}});
    ok("scene.remove_components", {{"entity", "lamp"}, {"components", {"point_light"}}});
    ok("scene.destroy", {{"entity", "doomed"}});
    const std::uint32_t fresh = create("fresh", Json::object());
    const std::uint32_t untouched = create("untouched", Json::object());
    (void)untouched;

    const Json d = ok("scene.diff", {{"a", "before"}});
    EXPECT_EQ(d["b"], "now");
    EXPECT_EQ(d["a"]["id"], 1);
    ASSERT_EQ(d["removed"].size(), 1U);
    EXPECT_EQ(d["removed"][0]["entity"], doomed);
    ASSERT_EQ(d["added"].size(), 2U) << d.dump();
    // Sorted by id: "fresh" reuses the destroyed slot with a newer version.
    EXPECT_EQ(d["added"][1]["entity"], fresh);
    EXPECT_EQ(d["added"][1]["name"], "fresh");
    EXPECT_EQ(d["counts"]["added"], 2);
    EXPECT_EQ(d["counts"]["removed"], 1);
    EXPECT_EQ(d["counts"]["changed"], 2);
    EXPECT_EQ(d["truncated"], false);

    const Json c = changes_of(d, crate);
    ASSERT_FALSE(c.is_null()) << d.dump();
    EXPECT_EQ(c["name"], "red crate");
    EXPECT_EQ(c["name_change"], (Json{{"old", "crate"}, {"new", "red crate"}}));
    bool moved = false;
    bool body = false;
    for (const Json& e : c["components"]) {
        if (e["component"] == "transform" && e["path"] == "position") {
            moved = true;
            EXPECT_EQ(e["op"], "changed");
            EXPECT_FLOAT_EQ(e["old"][1].get<float>(), 2.0F);
            EXPECT_FLOAT_EQ(e["new"][1].get<float>(), 5.0F);
        }
        if (e["component"] == "rigidbody") {
            body = true;
            EXPECT_EQ(e["op"], "added");
            EXPECT_EQ(e["path"], "");
            EXPECT_TRUE(e["new"].is_object());
        }
        EXPECT_NE(e["component"], "primitive") << "unchanged component reported: " << e.dump();
    }
    EXPECT_TRUE(moved) << c.dump();
    EXPECT_TRUE(body) << c.dump();

    const Json l = changes_of(d, lamp);
    ASSERT_EQ(l["components"].size(), 1U) << l.dump();
    EXPECT_EQ(l["components"][0]["op"], "removed");
    EXPECT_EQ(l["components"][0]["old"]["radius"], 2.0);
}

TEST_F(SceneDiff, ComparesTwoSnapshotsAndFilters) {
    const std::uint32_t a = create("a", {{"point_light", {{"radius", 1}}}});
    const std::uint32_t b = create("b", {{"point_light", {{"radius", 1}}}});
    ok("scene.snapshot");
    ok("scene.update", {{"entity", "a"}, {"components", {{"point_light", {{"radius", 1.0005}}}}}});
    ok("scene.update", {{"entity", "b"}, {"components", {{"transform", {{"position", {0, 1, 0}}}}}}});
    ok("scene.snapshot", {{"label", "after"}});
    ok("scene.update", {{"entity", "b"}, {"components", {{"transform", {{"position", {0, 9, 0}}}}}}});

    // Between the snapshots (not now): b moved to y = 1.
    Json d = ok("scene.diff", {{"a", 1}, {"b", "after"}});
    EXPECT_EQ(d["counts"]["changed"], 2);
    EXPECT_FLOAT_EQ(changes_of(d, b)["components"][0]["new"][1].get<float>(), 1.0F);

    d = ok("scene.diff", {{"a", 1}, {"b", 2}, {"entities", {"b"}}});
    EXPECT_EQ(d["counts"]["changed"], 1);
    EXPECT_TRUE(changes_of(d, a).is_null());

    d = ok("scene.diff", {{"a", 1}, {"b", 2}, {"components", {"point_light"}}});
    EXPECT_EQ(d["counts"]["changed"], 1);
    EXPECT_FALSE(changes_of(d, a).is_null());

    // Small numeric drift is ignored with an epsilon.
    d = ok("scene.diff", {{"a", 1}, {"b", 2}, {"epsilon", 0.01}});
    EXPECT_EQ(d["counts"]["changed"], 1);
    EXPECT_TRUE(changes_of(d, a).is_null());
}

TEST_F(SceneDiff, CutsDetailAtMaxChangesButCountsEverything) {
    for (int i = 0; i < 10; ++i) create("e" + std::to_string(i), Json::object());
    ok("scene.snapshot");
    for (int i = 0; i < 10; ++i) {
        ok("scene.update", {{"entity", "e" + std::to_string(i)},
                            {"components", {{"transform", {{"position", {i, 1, 0}}}}}}});
    }
    // Each entity has two field changes (position and world_position).
    const Json d = ok("scene.diff", {{"a", 1}, {"max_changes", 6}});
    EXPECT_EQ(d["truncated"], true);
    EXPECT_EQ(d["changed"].size(), 3U) << d.dump();
    EXPECT_EQ(d["counts"]["changed"], 10);
    EXPECT_EQ(d["counts"]["field_changes"], 20);
}

TEST_F(SceneDiff, ListDeleteAndPreciseErrors) {
    ok("scene.snapshot", {{"label", "one"}});
    ok("scene.snapshot", {{"label", "two"}});
    Json list = ok("scene.snapshots");
    ASSERT_EQ(list["snapshots"].size(), 2U);
    EXPECT_EQ(list["limits"]["count"], 16);
    list = ok("scene.snapshots", {{"delete", 1}});
    ASSERT_EQ(list["snapshots"].size(), 1U);
    EXPECT_EQ(list["snapshots"][0]["label"], "two");

    std::string m = err("scene.diff", {{"a", 1}}, code::invalid_params);
    EXPECT_NE(m.find("no snapshot 1"), std::string::npos) << m;
    EXPECT_NE(m.find("2 'two'"), std::string::npos) << m;
    m = err("scene.diff", {{"a", "two"}, {"components", {"lamp"}}}, code::invalid_params);
    EXPECT_NE(m.find("unknown component \"lamp\""), std::string::npos) << m;
    m = err("scene.diff", {{"a", "two"}, {"entities", {"nobody"}}}, code::not_found);
    EXPECT_NE(m.find("entities[0]"), std::string::npos) << m;
    m = err("scene.diff", Json::object(), code::invalid_params);
    EXPECT_NE(m.find("a: required"), std::string::npos) << m;
    m = err("scene.diff", {{"a", "two"}, {"max_changes", 0}}, code::invalid_params);
    EXPECT_NE(m.find("max_changes"), std::string::npos) << m;
    m = err("scene.snapshot", {{"label", "now"}}, code::invalid_params);
    EXPECT_NE(m.find("label"), std::string::npos) << m;
    m = err("scene.snapshots", {{"delete", 99}}, code::invalid_params);
    EXPECT_NE(m.find("no snapshot 99"), std::string::npos) << m;

    list = ok("scene.snapshots", {{"delete", "all"}});
    EXPECT_TRUE(list["snapshots"].empty());
    m = err("scene.diff", {{"a", "two"}}, code::invalid_params);
    EXPECT_NE(m.find("none: take one with scene.snapshot"), std::string::npos) << m;
}

// A destroyed entity's recycled slot is a new id (the version differs): the
// diff reports one removed and one added, never a changed entity.
TEST_F(SceneDiff, RecycledSlotsAreNewEntities) {
    const std::uint32_t old_id = create("old", Json::object());
    ok("scene.snapshot");
    ok("scene.destroy", {{"entity", old_id}});
    const std::uint32_t new_id = create("new", Json::object());
    const Json d = ok("scene.diff", {{"a", 1}});
    EXPECT_EQ(d["counts"]["removed"], 1);
    EXPECT_EQ(d["counts"]["added"], 1);
    EXPECT_EQ(d["counts"]["changed"], 0);
    EXPECT_NE(old_id, new_id);
}

// The store itself: count and byte bounds evict the oldest; snapshots expire.
TEST(SceneSnapshotStore, BoundedAndExpiring) {
    auto t = std::chrono::steady_clock::time_point{};
    w::SnapshotLimits limits;
    limits.max_count = 2;
    limits.max_bytes = 1000;
    limits.ttl = std::chrono::seconds{60};
    w::SnapshotStore store(limits, [&t] { return t; });
    const auto sized = [](std::size_t bytes, const char* label) {
        w::Snapshot s;
        s.label = label;
        s.world.bytes = bytes;
        return s;
    };
    std::uint32_t id = 0;
    ASSERT_TRUE(store.add(sized(100, "a"), id).has_value());
    EXPECT_EQ(id, 1U);
    ASSERT_TRUE(store.add(sized(100, "b"), id).has_value());
    auto evicted = store.add(sized(100, "c"), id); // count bound
    ASSERT_TRUE(evicted.has_value());
    EXPECT_EQ(*evicted, (std::vector<std::uint32_t>{1}));
    evicted = store.add(sized(950, "d"), id); // count then bytes: b and c go
    ASSERT_TRUE(evicted.has_value());
    EXPECT_EQ(*evicted, (std::vector<std::uint32_t>{2, 3}));
    EXPECT_EQ(store.bytes(), 950U);
    EXPECT_FALSE(store.add(sized(1001, "huge"), id).has_value());
    EXPECT_NE(store.find("d"), nullptr);
    EXPECT_EQ(store.expires_in(*store.find(4)).count(), 60);

    t += std::chrono::seconds{59};
    EXPECT_NE(store.find(4), nullptr);
    t += std::chrono::seconds{1};
    EXPECT_EQ(store.find(4), nullptr) << "expired";
    EXPECT_EQ(store.all().size(), 1U) << "a lookup never frees";
    store.prune();
    EXPECT_EQ(store.bytes(), 0U);
    EXPECT_TRUE(store.all().empty());
}

TEST(SceneDiffJson, WalksObjectsAndLongArraysButNotVectors) {
    w::WorldRecord a;
    w::WorldRecord b;
    w::EntityRecord e;
    e.id = 7;
    e.components = R"({"thing":{"pos":[1,2,3],"list":[1,2,3,4,5],"nested":{"x":1,"gone":true}}})";
    a.entities.push_back(e);
    e.components = R"({"thing":{"pos":[1,2,4],"list":[1,2,9,4,5],"nested":{"x":2,"new":"y"}}})";
    b.entities.push_back(e);
    const Json d = w::diff_worlds(a, b, {});
    ASSERT_EQ(d["changed"].size(), 1U);
    const Json& c = d["changed"][0]["components"];
    ASSERT_EQ(c.size(), 5U) << c.dump();
    EXPECT_EQ(c[0]["path"], "list[2]");
    EXPECT_EQ(c[1]["path"], "nested.gone");
    EXPECT_EQ(c[1]["op"], "removed");
    EXPECT_EQ(c[2]["path"], "nested.x");
    EXPECT_EQ(c[3]["path"], "nested.new");
    EXPECT_EQ(c[3]["op"], "added");
    EXPECT_EQ(c[4]["path"], "pos");
    EXPECT_EQ(c[4]["new"], (Json::array({1, 2, 4})));
    EXPECT_EQ(d["counts"]["field_changes"], 5);
}


// scene.diff resolves `a`, then `b`; if `a` expires between the two lookups,
// the second must not free it while the first still points at it.
TEST(SceneSnapshotStore, LookupsNeverFreeSnapshots) {
    auto t = std::chrono::steady_clock::time_point{};
    w::SnapshotLimits limits;
    limits.ttl = std::chrono::seconds{60};
    w::SnapshotStore store(limits, [&t] { return t; });
    std::uint32_t id = 0;
    w::Snapshot first;
    first.label = "a";
    w::EntityRecord kept;
    kept.id = 7;
    kept.name = "kept";
    kept.components = "{}";
    first.world.entities.push_back(kept);
    first.world.bytes = 100;
    ASSERT_TRUE(store.add(std::move(first), id).has_value());
    t += std::chrono::seconds{30};
    w::Snapshot second;
    second.label = "b";
    second.world.bytes = 100;
    ASSERT_TRUE(store.add(std::move(second), id).has_value());

    const w::Snapshot* a = store.find("a");
    ASSERT_NE(a, nullptr);
    t += std::chrono::seconds{31}; // `a` expires between the two lookups
    const w::Snapshot* b = store.find("b");
    ASSERT_NE(b, nullptr);
    EXPECT_EQ(store.find("a"), nullptr) << "expired snapshots are not found";
    EXPECT_FALSE(store.erase(1)) << "nor erased";
    // `a` is still alive (ASan would flag a read of freed memory here).
    EXPECT_EQ(a->label, "a");
    ASSERT_EQ(a->world.entities.size(), 1U);
    EXPECT_EQ(a->world.entities[0].name, "kept");
    EXPECT_EQ(store.all().size(), 2U);

    store.prune(); // the next request
    EXPECT_EQ(store.all().size(), 1U);
    EXPECT_EQ(store.bytes(), 100U);
    EXPECT_EQ(store.find("b"), b);
}

// An entity whose one component holds a long list of points.
w::EntityRecord spline_entity(std::uint32_t id, std::size_t points, double shift) {
    Json list = Json::array();
    for (std::size_t i = 0; i < points; ++i) {
        list.push_back(Json::array({static_cast<double>(i) * 0.25 + shift, 1.5, -2.25}));
    }
    w::EntityRecord e;
    e.id = id;
    e.name = "road" + std::to_string(id);
    e.components = Json{{"spline", {{"points", std::move(list)}}}}.dump();
    return e;
}

// A list that gains an element reports its new length and the new element,
// not both lists whole; the reply stays inside the byte budget (#380 review).
TEST(SceneDiffJson, ResizedListsReportLengthAndNewIndices) {
    w::WorldRecord a;
    w::WorldRecord b;
    for (std::uint32_t id = 1; id <= 40; ++id) {
        a.entities.push_back(spline_entity(id, 4000, 0.0));
        b.entities.push_back(spline_entity(id, 4001, 0.0));
    }
    const Json d = w::diff_worlds(a, b, {});
    EXPECT_FALSE(d["truncated"].get<bool>());
    EXPECT_EQ(d["counts"]["changed"], 40);
    EXPECT_EQ(d["counts"]["field_changes"], 80);
    ASSERT_EQ(d["changed"].size(), 40U);
    const Json& c = d["changed"][0]["components"];
    ASSERT_EQ(c.size(), 2U) << c.dump();
    EXPECT_EQ(c[0]["op"], "resized");
    EXPECT_EQ(c[0]["path"], "points");
    EXPECT_EQ(c[0]["length"], (Json{{"old", 4000}, {"new", 4001}}));
    EXPECT_EQ(c[1]["op"], "added");
    EXPECT_EQ(c[1]["path"], "points[4000]");
    EXPECT_EQ(c[1]["new"], (Json::array({1000.0, 1.5, -2.25})));
    EXPECT_LT(d.dump().size(), std::size_t{64} << 10);
}

TEST(SceneDiffJson, HugeDiffsStayInsideTheByteBudget) {
    w::WorldRecord a;
    w::WorldRecord b;
    for (std::uint32_t id = 1; id <= 40; ++id) {
        a.entities.push_back(spline_entity(id, 4000, 0.0));
        b.entities.push_back(spline_entity(id, 4000, 1.0)); // every point moved
    }
    // A component too big to report whole, added to a new entity.
    b.entities.push_back(spline_entity(100, 16000, 0.0));
    w::DiffOptions o;
    o.max_changes = 5000;
    const Json d = w::diff_worlds(a, b, o);
    EXPECT_TRUE(d["truncated"].get<bool>());
    EXPECT_EQ(d["counts"]["field_changes"], 40 * 4000) << "counts cover everything";
    EXPECT_EQ(d["counts"]["added"], 1);
    const std::size_t size = d.dump().size();
    EXPECT_LE(size, o.max_bytes + (std::size_t{8} << 10)) << size;
    EXPECT_GT(size, o.max_bytes / 4) << "the budget is used, not wasted";

    // The same change, but only the new entity's component: elided.
    o.entities = std::unordered_set<std::uint32_t>{100};
    w::WorldRecord without = b;
    without.entities.back().components = "{}";
    const Json added = w::diff_worlds(without, b, o);
    ASSERT_EQ(added["changed"].size(), 1U) << added.dump().substr(0, 400);
    const Json& entry = added["changed"][0]["components"][0];
    EXPECT_EQ(entry["op"], "added");
    EXPECT_EQ(entry["component"], "spline");
    EXPECT_EQ(entry["new"], (Json{{"elided", "object"}, {"length", 1}}));
    EXPECT_LT(added.dump().size(), std::size_t{1} << 10);
}

} // namespace
