// render.gi.presets (#670) and the gi.quality setting through
// render.settings.*, against a RenderSettings standing in for the renderer's.

#include <string>

#include <gtest/gtest.h>

#include "engine/renderer/render_settings.hpp"
#include "remote/world_fixture.hpp"

namespace {

using quat::test::Json;
namespace code = engine::remote::rpc_code;
namespace r = engine::renderer;

bool contains(const std::string& haystack, const std::string& needle) {
    return haystack.find(needle) != std::string::npos;
}

class WorldGiPresets : public quat::test::WorldCommands {
protected:
    r::RenderSettings settings;
    void SetUp() override {
        services.render_settings = &settings;
        register_commands();
    }
};

TEST_F(WorldGiPresets, ListsEveryPresetWithItsCostRelativeToHigh) {
    const Json p = ok("render.gi.presets");
    EXPECT_EQ(p["current"], "custom");
    ASSERT_EQ(p["presets"].size(), 4U);
    EXPECT_EQ(p["presets"][0]["name"], "low");
    EXPECT_EQ(p["presets"][3]["name"], "apple");
    EXPECT_EQ(p["presets"][3]["probes_xz"], 12);
    EXPECT_EQ(p["presets"][3]["rays_per_frame"], 18432);
    EXPECT_NEAR(p["presets"][2]["relative_cost"].get<double>(), 1.0, 1e-9); // high
    EXPECT_NEAR(p["presets"][3]["relative_cost"].get<double>(), 0.09375, 1e-9);
    // `custom` with the defaults costs what high costs.
    EXPECT_NEAR(p["current_relative_cost"].get<double>(), 1.0, 1e-9);
}

TEST_F(WorldGiPresets, ChoosingAPresetThroughSettingsIsReflectedAndCosts) {
    const Json all = ok("render.settings.set", {{"gi", {{"quality", "apple"}}}});
    EXPECT_EQ(all["gi"]["quality"], "apple");
    EXPECT_EQ(settings.gi.quality, static_cast<int>(r::GiQuality::apple));
    const Json p = ok("render.gi.presets");
    EXPECT_EQ(p["current"], "apple");
    EXPECT_NEAR(p["current_relative_cost"].get<double>(), 0.09375, 1e-9);
}

TEST_F(WorldGiPresets, AWrongNameIsRefusedWithTheChoicesAndChangesNothing) {
    const std::string e =
        err("render.settings.set", {{"gi", {{"quality", "ultra"}, {"enabled", true}}}},
            code::invalid_params);
    EXPECT_TRUE(contains(e, "quality")) << e;
    EXPECT_TRUE(contains(e, "apple")) << e;
    EXPECT_EQ(settings.gi.quality, static_cast<int>(r::GiQuality::custom));
    EXPECT_FALSE(settings.gi.enabled);
}

TEST_F(WorldGiPresets, RefusesParametersAndNeedsTheRenderer) {
    (void)err("render.gi.presets", Json{{"x", 1}}, code::invalid_params);
    services.render_settings = nullptr;
    register_commands();
    (void)err("render.gi.presets", Json::object(), code::unavailable);
}

} // namespace
