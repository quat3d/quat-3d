#pragma once

// Private to render_settings.cpp: the precipitation rows of the descriptor
// table (R13.2), kept here so the table's translation unit stays small.

#include <array>

#include "render_settings_fields.hpp"

namespace engine::renderer::settings_table {

using Precip = PrecipitationSettings;

inline constexpr std::array k_precipitation_fields = {
    RenderSettingDesc{"precipitation", "enabled", "enabled", T::boolean, 0.0F, 1.0F, 1.0F, "",
                      "Draw falling rain and snow, splashes, distant sheets and haze",
                      &field_ref<&S::precipitation, &Precip::enabled>},
    RenderSettingDesc{"precipitation", "intensity", "intensity", T::number, 0.0F, 2.0F, 1.0F, "x",
                      "Multiplier on the weather's precipitation (what falls is the weather's)",
                      &field_ref<&S::precipitation, &Precip::intensity>},
    RenderSettingDesc{"precipitation", "splashes", "splashes", T::number, 0.0F, 2.0F, 1.0F, "x",
                      "Density of rain splashes and snow puffs where drops land (0 = none)",
                      &field_ref<&S::precipitation, &Precip::splashes>},
    RenderSettingDesc{"precipitation", "ripples", "ripples", T::boolean, 0.0F, 1.0F, 1.0F, "",
                      "Rings on puddles where rain lands",
                      &field_ref<&S::precipitation, &Precip::ripples>},
    RenderSettingDesc{"precipitation", "far_layer", "far sheets", T::boolean, 0.0F, 1.0F, 1.0F, "",
                      "Distant rain / snow sheets beyond the particles (the haze stays)",
                      &field_ref<&S::precipitation, &Precip::far_layer>},
    RenderSettingDesc{"precipitation", "lightning", "lightning", T::boolean, 0.0F, 1.0F, 1.0F, "",
                      "Lightning bolts, flashes and thunder when the weather has lightning",
                      &field_ref<&S::precipitation, &Precip::lightning>},
    RenderSettingDesc{"precipitation", "streak_ms", "streak exposure", T::number, 5.0F, 100.0F,
                      33.0F, "ms", "Shutter time rain drops blur over (longer = longer streaks)",
                      &field_ref<&S::precipitation, &Precip::streak_ms>},
};

} // namespace engine::renderer::settings_table
