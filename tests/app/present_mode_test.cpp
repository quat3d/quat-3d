// Headless present mode's selection (ROADMAP S11.3, app/present_mode.hpp):
// QUAT_HEADLESS=1 turns it on and nothing else does (never a silent
// fallback), and it runs SDL on the offscreen video driver while a window
// lets SDL choose. The rendering side is tests/rhi/offscreen_present_target_test.cpp.

#include <string_view>

#include <gtest/gtest.h>

#include "app/app_config.hpp"
#include "app/present_mode.hpp"
#include "engine/rhi/present_target.hpp"
#include "support/scoped_env.hpp"

namespace {

using quat::app::app_config_from_environment;
using quat::app::PresentMode;
using quat::test::ScopedEnv;

TEST(PresentModeConfig, WindowedUnlessQuatHeadlessIsSet) {
    {
        const ScopedEnv headless("QUAT_HEADLESS", nullptr);
        EXPECT_FALSE(app_config_from_environment().headless);
    }
    {
        const ScopedEnv headless("QUAT_HEADLESS", "1");
        EXPECT_TRUE(app_config_from_environment().headless);
    }
    {
        const ScopedEnv headless("QUAT_HEADLESS", "0");
        EXPECT_FALSE(app_config_from_environment().headless);
    }
}

TEST(PresentModeConfig, OtherCaptureSettingsDoNotImplyHeadless) {
    // CI's screenshot runs set these; they keep their window until a run
    // asks for headless explicitly.
    const ScopedEnv headless("QUAT_HEADLESS", nullptr);
    const ScopedEnv frames("QUAT_MAX_FRAMES", "24");
    const ScopedEnv shot("QUAT_SCREENSHOT", "/tmp/shot.ppm");
    const ScopedEnv ui("QUAT_NO_UI", "1");
    EXPECT_FALSE(app_config_from_environment().headless);
}

TEST(PresentModeSdl, HeadlessRunsOnTheOffscreenVideoDriver) {
    EXPECT_EQ(std::string_view(quat::app::sdl_video_driver(PresentMode::headless)), "offscreen");
    EXPECT_EQ(quat::app::sdl_video_driver(PresentMode::window), nullptr);
}

TEST(PresentModeNames, NameEveryModeAndTargetKind) {
    EXPECT_EQ(std::string_view(quat::app::present_mode_name(PresentMode::window)), "window");
    EXPECT_EQ(std::string_view(quat::app::present_mode_name(PresentMode::headless)), "headless");
    using engine::rhi::PresentTargetKind;
    EXPECT_EQ(std::string_view(engine::rhi::present_target_kind_name(PresentTargetKind::window)),
              "window");
    EXPECT_EQ(
        std::string_view(engine::rhi::present_target_kind_name(PresentTargetKind::offscreen)),
        "offscreen");
}

} // namespace
