// G15.2: choosing the game camera (app/game_camera.hpp), the one path behind
// QUAT_GAME_CAMERA, remote camera.active.set and (through
// scene::set_active_camera) the Inspector and Lua.

#include <entt/entity/registry.hpp>
#include <gtest/gtest.h>

#include "app/game_camera.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/scene.hpp"

namespace quat::test {
namespace {

using engine::scene::Camera;
using engine::scene::Transform;

TEST(GameCamera, ChoosesTheCameraAndTheView) {
    entt::registry r;
    const entt::entity a = r.create();
    r.emplace<Transform>(a);
    r.emplace<Camera>(a).is_active = true;
    const entt::entity b = r.create();
    r.emplace<Transform>(b);
    r.emplace<Camera>(b).is_active = false;
    const entt::entity lamp = r.create();
    r.emplace<Transform>(lamp);

    bool view = false;
    ASSERT_TRUE(app::choose_game_camera(&r, &view, {.camera = b, .view = true}).has_value());
    EXPECT_TRUE(view);
    EXPECT_FALSE(r.get<Camera>(a).is_active);
    EXPECT_TRUE(r.get<Camera>(b).is_active);
    EXPECT_EQ(engine::scene::find_active_camera(r), b);

    // A bad camera changes nothing, not even the view flag.
    EXPECT_FALSE(app::choose_game_camera(&r, &view, {.camera = lamp, .view = false}).has_value());
    EXPECT_TRUE(view);
    EXPECT_TRUE(r.get<Camera>(b).is_active);

    // Startup (QUAT_GAME_CAMERA): only the view, before a scene exists.
    view = false;
    ASSERT_TRUE(app::choose_game_camera(nullptr, &view, {.view = true}).has_value());
    EXPECT_TRUE(view);
    EXPECT_FALSE(app::choose_game_camera(nullptr, &view, {.camera = b}).has_value());
}

TEST(GameCamera, BuildsWithoutTheEditorAlwaysViewThroughIt) {
    entt::registry r;
    const entt::entity a = r.create();
    r.emplace<Transform>(a);
    r.emplace<Camera>(a).is_active = false;
    EXPECT_TRUE(app::choose_game_camera(&r, nullptr, {.camera = a, .view = true}).has_value());
    EXPECT_TRUE(r.get<Camera>(a).is_active);
    const auto off = app::choose_game_camera(&r, nullptr, {.view = false});
    ASSERT_FALSE(off.has_value());
    EXPECT_NE(off.error().message.find("QUAT_FREE_CAMERA"), std::string::npos);
}

} // namespace
} // namespace quat::test
