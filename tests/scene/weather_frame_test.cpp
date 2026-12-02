// The weather a frame renders with (R13.1): scene weather vs defaults, the
// clouds' wind, and what the lighting pass and cloud layer receive.

#include <cmath>

#include <entt/entity/registry.hpp>
#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/renderer/cloud_reference.hpp"
#include "engine/renderer/cloud_settings.hpp"
#include "engine/renderer/weather_surfaces.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/weather_frame.hpp"
#include "engine/weather/weather_state.hpp"
#include "engine/weather/wind_field.hpp"

namespace {

namespace s = engine::scene;
namespace w = engine::weather;
namespace r = engine::renderer;

TEST(WeatherFrame, SceneWeatherWins) {
    entt::registry reg;
    reg.emplace<s::Grass>(reg.create()).settings.wind_direction = {0.0F, 1.0F};
    w::WeatherState& state = reg.emplace<w::WeatherState>(reg.create());
    state.wind_dir_deg = -45.0F;
    state.wind_speed = 99.0F; // sanitized
    w::WeatherState out;
    EXPECT_TRUE(s::frame_weather(reg, out));
    EXPECT_FLOAT_EQ(out.wind_dir_deg, -45.0F);
    EXPECT_FLOAT_EQ(out.wind_speed, 60.0F);
}

TEST(WeatherFrame, WithoutWeatherTheGrassKeepsItsWindHeading) {
    entt::registry reg;
    w::WeatherState out;
    EXPECT_FALSE(s::frame_weather(reg, out));
    EXPECT_FLOAT_EQ(out.wind_dir_deg, w::WeatherState{}.wind_dir_deg);
    reg.emplace<s::Grass>(reg.create()).settings.wind_direction = {0.0F, 1.0F};
    EXPECT_FALSE(s::frame_weather(reg, out));
    EXPECT_NEAR(out.wind_dir_deg, 90.0F, 1e-4F);
    EXPECT_FLOAT_EQ(out.wetness, 0.0F); // dry
}

TEST(WeatherFrame, CloudsDriftWithTheMeanWindAloft) {
    w::WeatherState state;
    state.wind_dir_deg = 0.0F;
    state.wind_speed = 5.0F;
    state.gustiness = 1.0F; // gusts do not move the clouds
    const r::CloudSettings clouds;
    const glm::vec2 v = s::cloud_wind(state, clouds);
    EXPECT_NEAR(v.y, 0.0F, 1e-5F);
    EXPECT_NEAR(v.x, 5.0F * w::k_geostrophic_factor, 1e-4F); // free atmosphere
    EXPECT_GT(v.x, 5.0F); // faster aloft
}

TEST(WeatherSurfaces, PuddlesStartOnceSoaked) {
    r::WeatherSurfaces ws;
    ws.wetness = 0.5F;
    EXPECT_EQ(ws.puddle_level(), 0.0F);
    ws.wetness = 1.0F;
    EXPECT_NEAR(ws.puddle_level(), 0.45F, 1e-6F);
    ws.wetness = 0.8F;
    EXPECT_GT(ws.puddle_level(), 0.0F);
    EXPECT_LT(ws.puddle_level(), 0.45F);
    ws.wetness = std::nanf("");
    ws.snow = 3.0F;
    const r::WeatherSurfaces clean = ws.sanitized();
    EXPECT_EQ(clean.wetness, 0.0F);
    EXPECT_EQ(clean.snow, 1.0F);
}

// With weather, offset_km anchors the cloud field to the world: the layer
// the cloud passes read moves with it, and nothing else does.
TEST(CloudSettings, OffsetAnchorsTheFieldToTheWorld) {
    r::CloudSettings c;
    c.time_s = 0.0F;
    const glm::vec3 camera(0.0F);
    const r::CloudLayerGpu base = r::make_cloud_layer(c, true, camera, r::CloudLights{});
    c.offset_km = {1.5F, -2.0F};
    const r::CloudLayerGpu moved = r::make_cloud_layer(c, true, camera, r::CloudLights{});
    EXPECT_FLOAT_EQ(moved.offset.x - base.offset.x, 1.5F);
    EXPECT_FLOAT_EQ(moved.offset.y - base.offset.y, -2.0F);
    EXPECT_EQ(moved.scale, base.scale);
    EXPECT_EQ(moved.shell, base.shell);
}

// Scenes without weather render as before R13.1: the clouds the frame packs
// are exactly master's (settings + time-driven drift, camera-relative), and
// the cloud shadow map is not built (frame_graph gates it on weather).
TEST(WeatherFrame, WithoutWeatherTheCloudsAreUnchanged) {
    r::CloudSettings settings;
    settings.coverage = 0.63F;
    settings.wind_speed = 17.0F;
    settings.wind_dir_deg = -48.0F;
    const float time_s = 1234.5F;
    const r::CloudSettings c = s::frame_clouds(settings, time_s, nullptr, {7.0F, -3.0F},
                                               glm::vec3(4000.0F, 12.0F, -2500.0F));
    EXPECT_EQ(c.offset_km, glm::vec2(0.0F)) << "camera-relative, no weather drift";
    EXPECT_EQ(c.time_s, time_s);
    // The settings pass through, and the field drifts with the wind alone:
    // the layer is anchored at the camera minus the wind's drift.
    EXPECT_EQ(c.coverage, settings.coverage);
    EXPECT_EQ(c.density, settings.density);
    EXPECT_EQ(c.bottom_km, settings.bottom_km);
    EXPECT_EQ(c.thickness_km, settings.thickness_km);
    EXPECT_EQ(c.size_km, settings.size_km);
    EXPECT_EQ(c.detail, settings.detail);
    const float heading = glm::radians(settings.wind_dir_deg);
    const float drift_km = settings.wind_speed * time_s * 0.001F;
    const glm::vec3 camera(4000.0F, 12.0F, -2500.0F);
    const r::CloudLayerGpu l = r::make_cloud_layer(c, false, camera, r::CloudLights{});
    EXPECT_NEAR(l.offset.x, camera.x * 0.001F - drift_km * std::cos(heading), 1e-4F);
    EXPECT_NEAR(l.offset.y, camera.z * 0.001F - drift_km * std::sin(heading), 1e-4F);
}

TEST(WeatherFrame, WithWeatherTheCloudsFollowItAndStayAnchored) {
    r::CloudSettings settings;
    w::WeatherState state;
    state.cloud_cover = 0.9F;
    // Light rain: its cover floor (#246) stays under the weather's cover, so
    // the cover passes through (PrecipitationClosesTheSky covers the floor).
    state.precipitation = 0.1F;
    ASSERT_LT(w::precipitation_cover_floor(state.precipitation), state.cloud_cover);
    const glm::vec3 camera(4000.0F, 12.0F, -2500.0F);
    const r::CloudSettings c = s::frame_clouds(settings, 99.0F, &state, {7.0F, -3.0F}, camera);
    EXPECT_FLOAT_EQ(c.coverage, 0.9F);
    EXPECT_FLOAT_EQ(c.density, settings.density) << "rain thickens the clouds in the shader";
    EXPECT_FLOAT_EQ(c.precipitation, 0.1F);
    EXPECT_EQ(c.time_s, 0.0F) << "drift comes from the integrated weather wind";
    // Field coordinate = world - drift: features move downwind (R13.4 fixed
    // the sign; they used to drift upwind).
    EXPECT_FLOAT_EQ(c.offset_km.x, 4.0F - 7.0F);
    EXPECT_FLOAT_EQ(c.offset_km.y, -2.5F + 3.0F);
}

} // namespace

namespace {

// #246: a frame's clouds take the larger of the weather's cover and the
// cover its precipitation falls from, so rain never falls from a clear sky;
// dry weather keeps its own cover.
TEST(WeatherFrame, PrecipitationClosesTheSky) {
    r::CloudSettings settings;
    w::WeatherState rain;
    rain.cloud_cover = 0.0F;
    rain.precipitation = 0.7F;
    const r::CloudSettings wet = s::frame_clouds(settings, 0.0F, &rain, {}, glm::vec3(0.0F));
    EXPECT_FLOAT_EQ(wet.coverage, 1.0F);
    EXPECT_FLOAT_EQ(wet.precipitation, 0.7F);
    w::WeatherState dry;
    dry.cloud_cover = 0.3F;
    dry.precipitation = 0.0F;
    EXPECT_FLOAT_EQ(s::frame_clouds(settings, 0.0F, &dry, {}, glm::vec3(0.0F)).coverage, 0.3F);
    w::WeatherState showers = dry;
    showers.cloud_cover = 0.9F;
    showers.precipitation = 0.1F;
    EXPECT_FLOAT_EQ(s::frame_clouds(settings, 0.0F, &showers, {}, glm::vec3(0.0F)).coverage, 0.9F)
        << "a cover above the floor is kept";
}

} // namespace
