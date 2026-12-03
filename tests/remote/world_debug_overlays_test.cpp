// debug.overlays and debug.shapes (issue #277): the debug overlay toggles the
// renderer draws, and the overlay geometry as data.

#include <string>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include "engine/scene/debug_lines.hpp"
#include "remote/world_fixture.hpp"

namespace {

using quat::test::Json;
namespace code = engine::remote::rpc_code;
namespace s = engine::scene;

class DebugOverlays : public quat::test::WorldCommands {
protected:
    s::DebugOverlays toggles;

    void SetUp() override {
        services.debug_overlays = [this] { return &toggles; };
        register_commands();
    }

    entt::entity box(const std::string& name, const glm::vec3& at) {
        const entt::entity e = scene.create_entity(name);
        reg().get_or_emplace<s::Transform>(e).world = glm::translate(glm::mat4(1.0F), at);
        reg().emplace<s::Collider>(e).half_extents = glm::vec3(0.5F);
        return e;
    }
};

TEST_F(DebugOverlays, SetsOnlyTheGivenToggles) {
    Json state = ok("debug.overlays");
    EXPECT_EQ(state["colliders"], false);
    EXPECT_EQ(state["sensors"], true);

    state = ok("debug.overlays", {{"colliders", true}, {"sensors", false}});
    EXPECT_EQ(state["colliders"], true);
    EXPECT_EQ(state["sensors"], false);
    EXPECT_EQ(state["navmesh"], false);
    EXPECT_TRUE(toggles.colliders);
    EXPECT_FALSE(toggles.sensors);

    // A bad field changes nothing.
    const std::string msg =
        err("debug.overlays", {{"navmesh", true}, {"joints", "yes"}}, code::invalid_params);
    EXPECT_NE(msg.find("joints"), std::string::npos) << msg;
    EXPECT_FALSE(toggles.navmesh);
    err("debug.overlays", {{"wireframe", true}}, code::invalid_params);
}

TEST_F(DebugOverlays, UnavailableWithoutRendering) {
    services = {};
    register_commands();
    err("debug.overlays", Json::object(), code::unavailable);
}

TEST_F(DebugOverlays, ShapesReturnWorldSegmentsWhateverTheToggles) {
    const entt::entity a = box("crate", glm::vec3(4, 0, 0));
    box("barrel", glm::vec3(-4, 0, 0));
    ASSERT_FALSE(toggles.colliders);

    Json shapes = ok("debug.shapes");
    EXPECT_EQ(shapes["count"], 24);
    EXPECT_EQ(shapes["truncated"], false);
    const Json& first = shapes["segments"][0];
    EXPECT_EQ(first["kind"], "collider");
    EXPECT_EQ(first["color"], "#5ADC5AC8") << "static: green";
    EXPECT_TRUE(first["a"].is_array());

    shapes = ok("debug.shapes", {{"entity", "crate"}});
    ASSERT_EQ(shapes["count"], 12);
    for (const Json& seg : shapes["segments"]) {
        EXPECT_EQ(seg["entity"], entt::to_integral(a));
        EXPECT_NEAR(seg["a"][0].get<float>(), 4.0F, 0.51F);
    }

    shapes = ok("debug.shapes", {{"max", 5}});
    EXPECT_EQ(shapes["count"], 5);
    EXPECT_EQ(shapes["truncated"], true);

    shapes = ok("debug.shapes", {{"kinds", {"joints", "routes"}}});
    EXPECT_EQ(shapes["count"], 0) << "no skins or routes in the scene";

    const std::string bad =
        err("debug.shapes", {{"kinds", {"colliders", "ghosts"}}}, code::invalid_params);
    EXPECT_NE(bad.find("kinds[1]"), std::string::npos) << bad;
    EXPECT_NE(bad.find("known: colliders, navmesh, joints, routes"), std::string::npos) << bad;
    err("debug.shapes", {{"max", 0}}, code::invalid_params);
    err("debug.shapes", {{"entity", "nobody"}}, code::not_found);
}

} // namespace
