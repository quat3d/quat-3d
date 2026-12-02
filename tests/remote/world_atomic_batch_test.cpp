// scene.batch {atomic: true} (issue #334): all commands apply or none does —
// a failure anywhere (the last command included) leaves the scene exactly as
// it was, and a run that diverges from its dry run is rolled back.

#include <algorithm>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "engine/core/json_fields.hpp"
#include "engine/core/event_ring.hpp"
#include "engine/scene/component_json.hpp"
#include "engine/scene/component_registry.hpp"
#include "engine/scene/scene_changes.hpp"
#include "remote/world_fixture.hpp"

namespace {

using quat::test::Json;
namespace code = engine::remote::rpc_code;
namespace s = engine::scene;

bool contains(const std::string& haystack, const std::string& needle) {
    return haystack.find(needle) != std::string::npos;
}

class AtomicBatch : public quat::test::WorldCommands {
protected:
    Json crate_id;
    Json lamp_id;

    void SetUp() override {
        register_commands();
        crate_id = ok("scene.create", {{"name", "crate"},
                                       {"components", {{"primitive", {{"shape", "cube"}, {"roughness", 0.5}}}}}})["id"];
        lamp_id = ok("scene.create", {{"name", "lamp"}, {"components", {{"point_light", {{"radius", 3}}}}}})["id"];
    }

    [[nodiscard]] std::size_t entity_count() { return reg().view<s::Transform>().size(); }
};

TEST_F(AtomicBatch, AppliesEveryCommandWithBackReferences) {
    const Json commands = {
        {{"method", "scene.create"}, {"params", {{"name", "group"}}}},
        {{"method", "scene.create"}, {"params", {{"name", "child"}, {"parent", "@0"}}}},
        {{"method", "scene.update"}, {"params", {{"entity", "crate"}, {"components", {{"primitive", {{"roughness", 0.9}}}}}}}},
        {{"method", "scene.set_parent"}, {"params", {{"entity", "lamp"}, {"parent", "@0"}}}}};
    const Json r = ok("scene.batch", {{"commands", commands}, {"atomic", true}});
    EXPECT_EQ(r["atomic"], true);
    EXPECT_EQ(r["applied"], true);
    ASSERT_EQ(r["results"].size(), 4U);
    for (const Json& row : r["results"]) EXPECT_EQ(row["ok"], true) << row.dump();
    EXPECT_EQ(entity_count(), 4U);
    EXPECT_FLOAT_EQ(reg().get<s::Primitive>(entity(crate_id)).roughness, 0.9F);
    const entt::entity group = entity(r["results"][0]["result"]["id"]);
    EXPECT_EQ(reg().get<s::Parent>(entity(lamp_id)).entity, group);
}

TEST_F(AtomicBatch, AFailingLastCommandLeavesTheSceneUntouched) {
    const Json commands = {
        {{"method", "scene.create"}, {"params", {{"name", "group"}}}},
        {{"method", "scene.update"}, {"params", {{"entity", "crate"}, {"components", {{"primitive", {{"roughness", 0.9}}}}}}}},
        {{"method", "scene.destroy"}, {"params", {{"entity", "lamp"}}}},
        {{"method", "scene.update"}, {"params", {{"entity", "crate"}, {"components", {{"primitive", {{"roughnes", 1}}}}}}}}};
    const Json r = ok("scene.batch", {{"commands", commands}, {"atomic", true}});
    EXPECT_EQ(r["applied"], false);
    EXPECT_EQ(r["failed_command"], 3);
    EXPECT_FALSE(r.contains("rolled_back")); // caught on the copy: the scene was never touched
    EXPECT_TRUE(contains(r["error"]["message"].get<std::string>(), "roughnes")) << r.dump();
    EXPECT_EQ(r["results"][0], (Json{{"ok", true}, {"applied", false}}));
    EXPECT_EQ(r["results"][3]["ok"], false);

    EXPECT_EQ(entity_count(), 2U);
    EXPECT_TRUE(reg().valid(entity(lamp_id)));
    EXPECT_FLOAT_EQ(reg().get<s::Primitive>(entity(crate_id)).roughness, 0.5F);
    for (const auto [e, n] : reg().view<s::Name>().each()) EXPECT_NE(n.value, "group");
}

TEST_F(AtomicBatch, ABadBackReferenceFailsTheWholeBatch) {
    const Json commands = {
        {{"method", "scene.create"}, {"params", {{"name", "group"}}}},
        {{"method", "scene.update"}, {"params", {{"entity", "@5"}, {"name", "x"}}}}};
    const Json r = ok("scene.batch", {{"commands", commands}, {"atomic", true}});
    EXPECT_EQ(r["applied"], false);
    EXPECT_EQ(r["failed_command"], 1);
    EXPECT_EQ(entity_count(), 2U);
}

TEST_F(AtomicBatch, RefusesMethodsASnapshotCannotUndo) {
    Json commands = Json::array();
    commands.push_back({{"method", "scene.create"}});
    commands.push_back({{"method", "environment.set"}, {"params", {{"exposure", 1}}}});
    const std::string m =
        err("scene.batch", {{"atomic", true}, {"commands", commands}}, code::invalid_params);
    EXPECT_TRUE(contains(m, "commands[1].method: 'environment.set' cannot run in an atomic batch")) << m;
    EXPECT_TRUE(contains(m, "allowed: scene.create")) << m;
    EXPECT_EQ(entity_count(), 2U);
    EXPECT_TRUE(contains(err("scene.batch", {{"atomic", true}, {"stop_on_error", false}, {"commands", Json::array()}},
                             code::invalid_params),
                         "stop_on_error"));
}

// A component whose second apply fails: the dry run succeeds, the live run
// does not, so the batch must restore the snapshot it took.
struct Flaky {
    int value = 0;
};
int g_flaky_applies = 0;

// The whole scene, comparable: every entity (identifier and version), its
// name, parent, children in order and every component as the codec encodes
// it, plus the audio sources' session handles (not encoded).
Json scene_dump(const entt::registry& r) {
    std::vector<entt::entity> all;
    for (const entt::entity e : r.view<entt::entity>()) all.push_back(e);
    std::sort(all.begin(), all.end());
    Json out = Json::array();
    for (const entt::entity e : all) {
        Json row = {{"id", entt::to_integral(e)}};
        if (const auto* n = r.try_get<s::Name>(e)) row["name"] = n->value;
        if (const auto* p = r.try_get<s::Parent>(e)) row["parent"] = entt::to_integral(p->entity);
        if (const auto* c = r.try_get<s::Children>(e)) {
            Json kids = Json::array();
            for (const entt::entity k : c->entities) kids.push_back(entt::to_integral(k));
            row["children"] = std::move(kids);
        }
        if (r.all_of<s::Transform>(e)) row["components"] = s::encode_components(r, e);
        if (const auto* a = r.try_get<s::AudioSource>(e)) row["sound"] = a->sound;
        out.push_back(std::move(row));
    }
    return out;
}

TEST_F(AtomicBatch, RollsBackALiveRunThatDivergesLeavingNoTrace) {
    s::ComponentCodec codec{.name = "test_flaky", .summary = "Fails on its second apply"};
    codec.encode = [](const entt::registry& r, entt::entity e, const s::EncodeOptions&) {
        return Json{{"value", r.get<Flaky>(e).value}};
    };
    codec.apply = [](entt::registry& r, entt::entity e, const Json& v, bool strict)
        -> std::expected<void, engine::core::Error> {
        if (++g_flaky_applies == 2) return std::unexpected(engine::core::Error{"test_flaky: second apply"});
        Flaky f = r.all_of<Flaky>(e) ? r.get<Flaky>(e) : Flaky{};
        engine::core::JsonFields fields(v, "test_flaky", strict);
        fields.integer("value", f.value, 0, 100);
        if (auto ok = fields.finish(); !ok) return std::unexpected(ok.error());
        r.emplace_or_replace<Flaky>(e, f);
        return {};
    };
    auto& registry = s::component_registry();
    ASSERT_TRUE(registry.add(s::typed_codec<Flaky>(std::move(codec))));
    struct Unregister {
        ~Unregister() { (void)s::component_registry().remove("test_flaky"); }
    } unregister;

    // A richer scene: a hierarchy, a physics body and an audio preview
    // playing (its session handle must survive the rollback).
    const Json group = ok("scene.create", {{"name", "group"}})["id"];
    const Json kid_a = ok("scene.create", {{"name", "kid_a"}, {"parent", group}})["id"];
    ok("scene.create", {{"name", "kid_b"}, {"parent", group}});
    ok("scene.create", {{"name", "body"},
                        {"components", {{"collider", {{"shape", "box"}}}, {"rigidbody", {{"motion", "dynamic"}}}}}});
    const Json speaker = ok("scene.create", {{"name", "speaker"},
                                             {"components", {{"audio_source", {{"clip", "assets/audio/hit.wav"}}}}}})["id"];
    reg().get<s::AudioSource>(entity(speaker)).sound = 7; // a preview playing
    engine::core::EventRing observed;
    s::SceneChangeLog* log = s::change_log(reg());
    ASSERT_NE(log, nullptr);
    (void)log->flush(observed, 0.0); // what the setup reported is delivered
    const Json before = scene_dump(reg());

    // Every kind of op, then the flaky one: the dry run (scratch copy)
    // passes, the live run fails at the end. scene.update applies a
    // component twice (validate on a scratch entity, then apply), so the dry
    // run takes the counter from -2 to 0, the live validation to 1, and the
    // live apply (the 2nd) fails.
    g_flaky_applies = -2;
    const Json commands = Json::array({
        {{"method", "scene.create"}, {"params", {{"name", "new"}, {"parent", "group"}}}},
        {{"method", "scene.update"}, {"params", {{"entity", "crate"}, {"components", {{"point_light", {{"radius", 2}}}}}}}},
        {{"method", "scene.remove_components"}, {"params", {{"entity", "lamp"}, {"components", {"point_light"}}}}},
        {{"method", "scene.set_parent"}, {"params", {{"entity", "kid_b"}, {"parent", nullptr}}}},
        {{"method", "scene.duplicate"}, {"params", {{"entity", "group"}}}},
        {{"method", "scene.update"}, {"params", {{"entity", "body"}, {"components", {{"collider", {{"shape", "sphere"}}}}}}}},
        // By id: the duplicate above made a second "kid_a".
        {{"method", "scene.destroy"}, {"params", {{"entity", kid_a}}}},
        {{"method", "scene.update"}, {"params", {{"entity", "crate"}, {"components", {{"test_flaky", {{"value", 7}}}}}}}}});
    const Json r = ok("scene.batch", {{"commands", commands}, {"atomic", true}});
    EXPECT_EQ(r["applied"], false) << r.dump();
    EXPECT_EQ(r["rolled_back"], true) << r.dump();
    EXPECT_EQ(r["failed_command"], 7);

    EXPECT_EQ(scene_dump(reg()), before) << "the scene is not exactly as it was";
    EXPECT_EQ(reg().get<s::AudioSource>(entity(speaker)).sound, 7U) << "the preview was stopped";
    // Observers see nothing: no partial edit, no scene_loaded.
    EXPECT_TRUE(log->empty());
    EXPECT_EQ(log->flush(observed, 1.0), 0U);
}

TEST_F(AtomicBatch, AFailedDryRunReportsNothingToObservers) {
    engine::core::EventRing observed;
    s::SceneChangeLog* log = s::change_log(reg());
    ASSERT_NE(log, nullptr);
    (void)log->flush(observed, 0.0);
    const Json commands = Json::array({
        {{"method", "scene.create"}, {"params", {{"name", "temp"}}}},
        {{"method", "scene.update"}, {"params", {{"entity", "nobody"}, {"name", "x"}}}}});
    const Json r = ok("scene.batch", {{"commands", commands}, {"atomic", true}});
    EXPECT_EQ(r["applied"], false);
    EXPECT_TRUE(log->empty());
}

TEST_F(AtomicBatch, ACommittedBatchReportsItsEdits) {
    engine::core::EventRing observed;
    s::SceneChangeLog* log = s::change_log(reg());
    ASSERT_NE(log, nullptr);
    (void)log->flush(observed, 0.0);
    ok("scene.batch", {{"atomic", true},
                       {"commands", Json::array({{{"method", "scene.create"}, {"params", {{"name", "temp"}}}}})}});
    EXPECT_FALSE(log->empty());
}

} // namespace
