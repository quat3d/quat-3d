#pragma once

// Ocean render settings (ROADMAP R16.1, render_settings group "ocean"): how
// the scene's Ocean is drawn. The sea state and the water's look are the
// Ocean component's (engine/scene/ocean.hpp).

namespace engine::renderer {

struct OceanSettings {
    bool  enabled = true;            // draw the scene's ocean
    bool  reflections = true;        // screen-space reflections of the scene on the water
    float view_distance_m = 30000.0F; // the farthest water drawn
    float grid_m = 0.25F;            // finest vertex spacing (smaller = sharper near crests, costlier)
};

} // namespace engine::renderer
