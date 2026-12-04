#pragma once

// Private to render_settings.cpp: the foliage rows of the descriptor table
// (R14.2), kept here so the table's translation unit stays small.

#include <array>

#include "render_settings_fields.hpp"

namespace engine::renderer::settings_table {

using FoliageS = FoliageWindTuning;

inline constexpr std::array k_foliage_fields = {
    RenderSettingDesc{"foliage", "wind", "wind", T::boolean, 0.0F, 1.0F, 1.0F, "",
                      "Bend trees and plants with foliage materials in the weather's wind",
                      &field_ref<&S::foliage, &FoliageS::enabled>},
    RenderSettingDesc{"foliage", "bend_scale", "bend", T::number, 0.0F, FoliageS::k_max_scale,
                      1.0F, "", "Scale on every model's main bend and sway",
                      &field_ref<&S::foliage, &FoliageS::bend_scale>},
    RenderSettingDesc{"foliage", "detail_scale", "detail", T::number, 0.0F,
                      FoliageS::k_max_scale, FoliageS{}.detail_scale, "",
                      "Scale on branch motion and leaf flutter (off by default: cards shear, #584)",
                      &field_ref<&S::foliage, &FoliageS::detail_scale>},
};

} // namespace engine::renderer::settings_table
