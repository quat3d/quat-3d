// AppConfig's fixed frame time (#128): bounded runs (QUAT_MAX_FRAMES) advance
// by a fixed 1/60 s so captures are reproducible; QUAT_FIXED_DT overrides.
// Bounded runs also settle auto exposure (QUAT_SETTLE_EXPOSURE overrides).
// The on-disk pipeline cache (#76): QUAT_PIPELINE_CACHE and an absolute
// QUAT_PIPELINE_CACHE_DIR.

#include <filesystem>
#include <optional>

#include <gtest/gtest.h>

#include "app/app_config.hpp"
#include "engine/renderer/post_settings.hpp"
#include "support/scoped_env.hpp"

namespace {

using quat::app::app_config_from_environment;
using quat::test::ScopedEnv;

TEST(AppConfigFixedDt, UnboundedRunsUseMeasuredFrameTime) {
    const ScopedEnv frames("QUAT_MAX_FRAMES", nullptr);
    const ScopedEnv fixed("QUAT_FIXED_DT", nullptr);
    EXPECT_FALSE(app_config_from_environment().fixed_dt.has_value());
}

TEST(AppConfigFixedDt, BoundedRunsStepBySixtiethsOfASecond) {
    const ScopedEnv frames("QUAT_MAX_FRAMES", "24");
    const ScopedEnv fixed("QUAT_FIXED_DT", nullptr);
    const auto config = app_config_from_environment();
    ASSERT_TRUE(config.fixed_dt.has_value());
    EXPECT_FLOAT_EQ(*config.fixed_dt, 1.0F / 60.0F);
}

TEST(AppConfigFixedDt, ExplicitValueOverridesAndZeroTurnsItOff) {
    const ScopedEnv frames("QUAT_MAX_FRAMES", "24");
    {
        const ScopedEnv fixed("QUAT_FIXED_DT", "0.02");
        const auto config = app_config_from_environment();
        ASSERT_TRUE(config.fixed_dt.has_value());
        EXPECT_FLOAT_EQ(*config.fixed_dt, 0.02F);
    }
    {
        const ScopedEnv fixed("QUAT_FIXED_DT", "0");
        EXPECT_FALSE(app_config_from_environment().fixed_dt.has_value());
    }
}

TEST(AppConfigFixedDt, MalformedValuesAreIgnored) {
    const ScopedEnv frames("QUAT_MAX_FRAMES", nullptr);
    for (const char* bad : {"abc", "0.1x", "-1", "5", "nan"}) {
        const ScopedEnv fixed("QUAT_FIXED_DT", bad);
        EXPECT_FALSE(app_config_from_environment().fixed_dt.has_value()) << bad;
    }
}

TEST(AppConfigSettleExposure, OnlyBoundedRunsSettleByDefault) {
    const ScopedEnv settle("QUAT_SETTLE_EXPOSURE", nullptr);
    {
        const ScopedEnv frames("QUAT_MAX_FRAMES", nullptr);
        EXPECT_FALSE(app_config_from_environment().settle_exposure);
    }
    {
        const ScopedEnv frames("QUAT_MAX_FRAMES", "30");
        EXPECT_TRUE(app_config_from_environment().settle_exposure);
    }
}

TEST(AppConfigSettleExposure, ExplicitValueOverridesAndMalformedIsIgnored) {
    const ScopedEnv frames("QUAT_MAX_FRAMES", "30");
    {
        const ScopedEnv settle("QUAT_SETTLE_EXPOSURE", "0");
        EXPECT_FALSE(app_config_from_environment().settle_exposure);
    }
    {
        const ScopedEnv settle("QUAT_SETTLE_EXPOSURE", "yes");
        EXPECT_TRUE(app_config_from_environment().settle_exposure) << "bounded default kept";
    }
    const ScopedEnv unbounded("QUAT_MAX_FRAMES", nullptr);
    const ScopedEnv settle("QUAT_SETTLE_EXPOSURE", "1");
    EXPECT_TRUE(app_config_from_environment().settle_exposure);
}

TEST(AppConfigPipelineCache, PersistsByDefaultInThePerUserDirectory) {
    const ScopedEnv on("QUAT_PIPELINE_CACHE", nullptr);
    const ScopedEnv dir("QUAT_PIPELINE_CACHE_DIR", nullptr);
    const auto config = app_config_from_environment();
    EXPECT_TRUE(config.pipeline_cache_persist);
    EXPECT_FALSE(config.pipeline_cache_dir.has_value());
}

TEST(AppConfigPipelineCache, ZeroTurnsPersistenceOff) {
    const ScopedEnv dir("QUAT_PIPELINE_CACHE_DIR", nullptr);
    for (const char* off : {"0", "false", "off"}) {
        const ScopedEnv flag("QUAT_PIPELINE_CACHE", off);
        EXPECT_FALSE(app_config_from_environment().pipeline_cache_persist) << off;
    }
    const ScopedEnv flag("QUAT_PIPELINE_CACHE", "1");
    EXPECT_TRUE(app_config_from_environment().pipeline_cache_persist);
}

TEST(AppConfigPipelineCache, AnAbsoluteDirectoryReplacesTheDefault) {
    const ScopedEnv on("QUAT_PIPELINE_CACHE", nullptr);
#if defined(_WIN32)
    const char* absolute = "C:\\ci\\pipeline-cache";
#else
    const char* absolute = "/ci/pipeline-cache";
#endif
    const ScopedEnv dir("QUAT_PIPELINE_CACHE_DIR", absolute);
    const auto config = app_config_from_environment();
    EXPECT_TRUE(config.pipeline_cache_persist);
    ASSERT_TRUE(config.pipeline_cache_dir.has_value());
    EXPECT_EQ(*config.pipeline_cache_dir, std::filesystem::path(absolute));
}

TEST(AppConfigPipelineCache, ARelativeDirectoryIsRefusedAndNothingIsPersisted) {
    const ScopedEnv on("QUAT_PIPELINE_CACHE", nullptr);
    for (const char* relative : {"cache", "./cache", "../pipeline-cache"}) {
        const ScopedEnv dir("QUAT_PIPELINE_CACHE_DIR", relative);
        const auto config = app_config_from_environment();
        EXPECT_FALSE(config.pipeline_cache_persist) << relative;
        EXPECT_FALSE(config.pipeline_cache_dir.has_value()) << relative;
    }
}

} // namespace

TEST(AppConfigTonemap, ParsesOperatorNamesCaseInsensitively) {
    using quat::app::parse_tonemap_override;
    using engine::renderer::TonemapOperator;
    EXPECT_EQ(parse_tonemap_override("aces"), static_cast<int>(TonemapOperator::aces));
    EXPECT_EQ(parse_tonemap_override("AgX"), static_cast<int>(TonemapOperator::agx));
    EXPECT_EQ(parse_tonemap_override("neutral"), static_cast<int>(TonemapOperator::pbr_neutral));
    EXPECT_EQ(parse_tonemap_override("PBR_Neutral"), static_cast<int>(TonemapOperator::pbr_neutral));
    EXPECT_FALSE(parse_tonemap_override("").has_value());
    EXPECT_FALSE(parse_tonemap_override("reinhard").has_value());
    EXPECT_FALSE(parse_tonemap_override(nullptr).has_value());
}

TEST(AppConfigTonemap, EnvironmentSetsTheOverrideAndMalformedIsIgnored) {
    {
        const ScopedEnv tm("QUAT_TONEMAP", nullptr);
        EXPECT_FALSE(app_config_from_environment().tonemap_override.has_value());
    }
    {
        const ScopedEnv tm("QUAT_TONEMAP", "agx");
        EXPECT_EQ(app_config_from_environment().tonemap_override,
                  static_cast<int>(engine::renderer::TonemapOperator::agx));
    }
    {
        const ScopedEnv tm("QUAT_TONEMAP", "bogus");
        EXPECT_FALSE(app_config_from_environment().tonemap_override.has_value());
    }
}

TEST(AppConfigTonemap, WithoutAnOverrideTheSceneOwnOperatorIsUsed) {
    using quat::app::effective_tonemap_op;
    for (const int scene_op : {0, 1, 2}) {
        EXPECT_EQ(effective_tonemap_op(scene_op, std::nullopt), scene_op);
    }
    // An unset or empty variable never produces an override.
    const ScopedEnv unset("QUAT_TONEMAP", nullptr);
    EXPECT_FALSE(app_config_from_environment().tonemap_override.has_value());
    const ScopedEnv empty("QUAT_TONEMAP", "");
    EXPECT_FALSE(app_config_from_environment().tonemap_override.has_value());
    // With one set, it wins over every scene setting.
    for (const int scene_op : {0, 1, 2}) EXPECT_EQ(effective_tonemap_op(scene_op, 1), 1);
}
