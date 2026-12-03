// DebugOverlayRuntime (issue #277): what the frame loop hands the renderer.
// With the default toggles nothing is drawn, so CI screenshot rows and games
// without the editor never show overlays unless a screenshot asks for them.

#include <optional>

#include <entt/entity/registry.hpp>
#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "app/debug_overlays.hpp"
#include "engine/scene/components.hpp"

namespace {

namespace s = engine::scene;

entt::registry one_box() {
    entt::registry r;
    const entt::entity e = r.create();
    r.emplace<s::Transform>(e);
    r.emplace<s::Collider>(e);
    return r;
}

TEST(DebugOverlayRuntime, DefaultsDrawNothing) {
    quat::app::DebugOverlayRuntime runtime;
    const entt::registry           r = one_box();
    EXPECT_FALSE(runtime.overlays().any());
    EXPECT_TRUE(runtime.collect(r, nullptr, std::nullopt).empty());
}

TEST(DebugOverlayRuntime, AScreenshotOverrideReplacesTheToggles) {
    quat::app::DebugOverlayRuntime runtime;
    const entt::registry           r = one_box();
    s::DebugOverlays               shot;
    shot.colliders = true;
    const auto lines = runtime.collect(r, nullptr, shot);
    ASSERT_EQ(lines.size(), 12U);
    EXPECT_EQ(lines[0].rgba, s::k_debug_static_rgba);

    // Toggles on, but the shot asked for none: nothing.
    runtime.overlays().colliders = true;
    EXPECT_TRUE(runtime.collect(r, nullptr, s::DebugOverlays{}).empty());
    EXPECT_EQ(runtime.collect(r, nullptr, std::nullopt).size(), 12U);
}

} // namespace
