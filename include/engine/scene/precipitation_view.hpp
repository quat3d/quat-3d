#pragma once

// Per-camera precipitation (ROADMAP R13.2). On a Camera entity, scales what
// the render settings' "precipitation" group draws for the views through it:
// an interior or cockpit camera turns it off, a cinematic camera thins it.
// The weather (WeatherState) still decides what falls.

#include <cstdint>
#include <optional>

#include <glm/glm.hpp>

namespace engine::scene {

struct PrecipitationView {
    bool  enabled = true;
    float intensity = 1.0F; // x the settings' intensity (0..2)
    float splashes = 1.0F;  // x the settings' splash density (0..2)
};

// A lightning strike requested by the remote API or a script (weather.strike):
// queued by request_lightning (weather_api.hpp) in the registry's context, not
// on an entity, and consumed by the renderer on its next frame. Runtime only,
// never saved.
struct LightningRequest {
    std::uint32_t            seed = 1;
    std::optional<glm::vec2> bearing; // world XZ direction from the camera; none = random
    float                    distance_m = 0.0F; // 0 = random within the strike ring
};

} // namespace engine::scene
