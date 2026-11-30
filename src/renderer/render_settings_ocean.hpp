#pragma once

// Private to render_settings.cpp: the ocean rows of the descriptor table
// (R16.1), kept here so the table's translation unit stays small.

#include <array>

#include "render_settings_fields.hpp"

namespace engine::renderer::settings_table {

using OceanS = OceanSettings;

inline constexpr std::array k_ocean_fields = {
    RenderSettingDesc{"ocean", "enabled", "enabled", T::boolean, 0.0F, 1.0F, 1.0F, "",
                      "Draw the scene's ocean (its sea state is the ocean component's)",
                      &field_ref<&S::ocean, &OceanS::enabled>},
    RenderSettingDesc{"ocean", "reflections", "reflections", T::boolean, 0.0F, 1.0F, 1.0F, "",
                      "Screen-space reflections of the scene on the water (else sky only)",
                      &field_ref<&S::ocean, &OceanS::reflections>},
    RenderSettingDesc{"ocean", "view_distance_m", "view distance", T::number, 500.0F, 100000.0F,
                      30000.0F, "m", "The farthest water drawn",
                      &field_ref<&S::ocean, &OceanS::view_distance_m>},
    RenderSettingDesc{"ocean", "grid_m", "grid", T::number, 0.05F, 4.0F, 0.25F, "m",
                      "Finest vertex spacing near the camera: smaller follows sharp crests closer",
                      &field_ref<&S::ocean, &OceanS::grid_m>},
};

} // namespace engine::renderer::settings_table
