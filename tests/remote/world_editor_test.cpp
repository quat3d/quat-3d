// editor.selection.get / editor.select (issue #279): the editor's selection
// over remote control, framing through camera.frame, and the precise
// "unavailable in this build" error where there is no editor.

#include <string>

#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include "remote/world_fixture.hpp"

namespace quat::test {
namespace {

namespace rc = engine::remote::rpc_code;
namespace s = engine::scene;
using engine::remote::CameraPose;

class WorldEditor : public WorldCommands {
protected:
    entt::entity selected = entt::null; // what the "editor" has selected
    int          selections = 0;
    CameraPose   camera;
    bool         view_locked = false;

    void SetUp() override {
        services.editor_selection = [this] { return selected; };
        services.editor_select = [this](entt::entity e) {
            selected = e;
            ++selections;
        };
        services.camera_get = [this] { return camera; };
        services.camera_set = [this](const CameraPose& p) -> std::expected<void, engine::core::Error> {
            if (view_locked) return std::unexpected(engine::core::Error{"the game owns the view"});
            camera = p;
            return {};
        };
        register_commands();
    }
};

TEST_F(WorldEditor, ReadsAndSetsTheSelection) {
    EXPECT_EQ(ok("editor.selection.get"), Json({{"entity", nullptr}}));

    const entt::entity crate = scene.create_entity("crate");
    Json out = ok("editor.select", {{"entity", "crate"}});
    EXPECT_EQ(selected, crate);
    EXPECT_EQ(out["entity"], entt::to_integral(crate));
    EXPECT_EQ(out["name"], "crate");
    EXPECT_FALSE(out.contains("camera")) << "frame defaults to false";

    out = ok("editor.selection.get");
    EXPECT_EQ(out["entity"], entt::to_integral(crate));
    EXPECT_EQ(out["name"], "crate");

    out = ok("editor.select", {{"entity", nullptr}});
    EXPECT_EQ(out, Json({{"entity", nullptr}}));
    EXPECT_TRUE(selected == entt::null);

    // A stale selection (the entity was destroyed) reads as none.
    selected = crate;
    reg().destroy(crate);
    EXPECT_EQ(ok("editor.selection.get"), Json({{"entity", nullptr}}));
}

TEST_F(WorldEditor, FramesTheSelectionInTheViewport) {
    const entt::entity tower = scene.create_entity("tower");
    reg().emplace<s::Primitive>(tower);
    reg().get<s::Transform>(tower).local = glm::translate(glm::mat4(1.0F), glm::vec3(100.0F, 0.0F, 0.0F));
    reg().get<s::Transform>(tower).world = reg().get<s::Transform>(tower).local;

    const Json out = ok("editor.select", {{"entity", entt::to_integral(tower)}, {"frame", true}});
    EXPECT_EQ(selected, tower);
    ASSERT_TRUE(out.contains("camera"));
    EXPECT_TRUE(out["camera"].contains("position"));
    EXPECT_GT(camera.position.x, 50.0F) << "the viewport camera moved to the tower";

    // A camera that cannot move fails the call and keeps the old selection.
    const entt::entity other = scene.create_entity("other");
    view_locked = true;
    const int before = selections;
    err("editor.select", {{"entity", "other"}, {"frame", true}}, rc::unavailable);
    EXPECT_EQ(selected, tower);
    EXPECT_EQ(selections, before);
    (void)other;
}

TEST_F(WorldEditor, RefusesBadParameters) {
    scene.create_entity("a");
    scene.create_entity("dup");
    scene.create_entity("dup");
    const auto has = [](const std::string& s, const std::string& what) { return s.find(what) != std::string::npos; };
    EXPECT_TRUE(has(err("editor.select", Json::object(), rc::invalid_params), "entity: required"));
    EXPECT_TRUE(has(err("editor.select", {{"entity", "nobody"}}, rc::not_found), "nobody"));
    EXPECT_TRUE(has(err("editor.select", {{"entity", "dup"}}, rc::invalid_params), "2 entities"));
    EXPECT_TRUE(has(err("editor.select", {{"entity", 1.5}}, rc::invalid_params), "entity"));
    EXPECT_TRUE(has(err("editor.select", {{"entity", nullptr}, {"frame", true}}, rc::invalid_params),
                    "frame: needs an entity"));
    EXPECT_TRUE(has(err("editor.select", {{"entity", "a"}, {"frame", "yes"}}, rc::invalid_params), "frame"));
    EXPECT_TRUE(has(err("editor.select", {{"entity", "a"}, {"focus", true}}, rc::invalid_params), "unknown field"));
    EXPECT_TRUE(has(err("editor.selection.get", {{"entity", "a"}}, rc::invalid_params), "unknown field"));
    EXPECT_EQ(selections, 0) << "refused calls select nothing";
}

class WorldNoEditor : public WorldCommands {
protected:
    void SetUp() override { register_commands(); }
};

TEST_F(WorldNoEditor, UnavailableInThisBuild) {
    scene.create_entity("a");
    const std::string get = err("editor.selection.get", Json::object(), rc::unavailable);
    EXPECT_NE(get.find("unavailable in this build"), std::string::npos) << get;
    EXPECT_NE(get.find("editor builds"), std::string::npos) << get;
    const std::string sel = err("editor.select", {{"entity", "a"}}, rc::unavailable);
    EXPECT_NE(sel.find("editor.select: unavailable in this build"), std::string::npos) << sel;
    // Parameters are still validated first, so the message names the real problem.
    err("editor.select", {{"entity", "nobody"}}, rc::not_found);
}

} // namespace
} // namespace quat::test
