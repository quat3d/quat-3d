#pragma once

// Precipitation render settings (ROADMAP R13.2): the per-scene defaults of
// what PrecipitationPass draws (render_settings group "precipitation"). A
// camera's PrecipitationView (scene/precipitation_view.hpp) scales them per
// view; the weather (WeatherState) decides what falls.

namespace engine::renderer {

struct PrecipitationSettings {
    bool  enabled = true;      // falling rain / snow, splashes, sheets and haze
    float intensity = 1.0F;    // multiplier on the weather's precipitation
    float splashes = 1.0F;     // splash and snow-puff density (0 = none)
    bool  ripples = true;      // rain rings on puddles
    bool  far_layer = true;    // distant sheets (haze stays)
    bool  lightning = true;    // bolts, flashes and thunder
    float streak_ms = 33.0F;   // rain streak exposure (the motion-blur shutter)
};

} // namespace engine::renderer
