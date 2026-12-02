// scene.batch {atomic: true} (issue #334): all commands apply or none does —
// a failure anywhere (the last command included) leaves the scene exactly as
// it was, and a run that diverges from its dry run is rolled back.

#include <string>

#include <gtest/gtest.h>

#include "engine/core/json_fields.hpp"
#include "engine/scene/component_registry.hpp"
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

TEST_F(AtomicBatch, RollsBackALiveRunThatDiverges) {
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
    // scene.update applies a component twice (apply_components_atomic
    // validates on a scratch entity, then applies): the dry run takes the
    // counter from -2 to 0, the live run's validation to 1, and its real
    // apply (the 2nd) fails.
    g_flaky_applies = -2;
    const Json commands = {
        {{"method", "scene.destroy"}, {"params", {{"entity", "lamp"}}}},
        {{"method", "scene.update"}, {"params", {{"entity", "crate"}, {"components", {{"test_flaky", {{"value", 7}}}}}}}}};
    const Json r = ok("scene.batch", {{"commands", commands}, {"atomic", true}});
    EXPECT_EQ(r["applied"], false) << r.dump();
    EXPECT_EQ(r["rolled_back"], true) << r.dump();
    EXPECT_EQ(r["failed_command"], 1);
    // The destroyed lamp is back with its id, and the crate has no test_flaky.
    EXPECT_TRUE(reg().valid(entity(lamp_id)));
    EXPECT_FLOAT_EQ(reg().get<s::PointLight>(entity(lamp_id)).radius, 3.0F);
    EXPECT_FALSE(reg().all_of<Flaky>(entity(crate_id)));
    EXPECT_EQ(entity_count(), 2U);
}

} // namespace
