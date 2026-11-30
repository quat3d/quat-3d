#pragma once

// Private to render_settings.cpp: the R27.4 `atmosphere` rows of the
// descriptor table (AtmosphereSettings, atmosphere_settings.hpp). Ranges
// keep the medium physical and the LUT integrators in their accurate range:
// a scale height of a few hundred metres to 20 km, up to 10x (Rayleigh) or
// 40x (aerosols: a dense haze or smog) Earth's coefficients.

#include <array>

#include "render_settings_fields.hpp"

namespace engine::renderer::settings_table {

using Atmos = AtmosphereSettings;

inline constexpr std::array k_atmosphere_fields = {
    RenderSettingDesc{"atmosphere", "aerial_perspective", "aerial perspective", T::boolean, 0.0F,
                      1.0F, 1.0F, "", "Distant surfaces recede into the atmosphere's haze",
                      &field_ref<&S::atmosphere, &Atmos::aerial_perspective>},
    RenderSettingDesc{"atmosphere", "rayleigh_density", "air density", T::number, 0.0F, 10.0F,
                      Atmos{}.rayleigh_density, "x",
                      "Molecular (Rayleigh) scattering relative to Earth: the blue of the sky "
                      "and of distant hills",
                      &field_ref<&S::atmosphere, &Atmos::rayleigh_density>},
    RenderSettingDesc{"atmosphere", "rayleigh_scale_height_km", "air scale height", T::number,
                      1.0F, 20.0F, Atmos{}.rayleigh_scale_height_km, "km",
                      "Height over which the air thins by e",
                      &field_ref<&S::atmosphere, &Atmos::rayleigh_scale_height_km>},
    RenderSettingDesc{"atmosphere", "mie_density", "haze density", T::number, 0.0F, 40.0F,
                      Atmos{}.mie_density, "x",
                      "Aerosol (Mie) scattering and absorption relative to Earth: turbidity",
                      &field_ref<&S::atmosphere, &Atmos::mie_density>},
    RenderSettingDesc{"atmosphere", "mie_scale_height_km", "haze scale height", T::number, 0.2F,
                      10.0F, Atmos{}.mie_scale_height_km, "km",
                      "Height over which the aerosols thin by e",
                      &field_ref<&S::atmosphere, &Atmos::mie_scale_height_km>},
    RenderSettingDesc{"atmosphere", "mie_anisotropy", "haze anisotropy", T::number, 0.0F, 0.95F,
                      Atmos{}.mie_anisotropy, "", "Forward scattering of the aerosols: the glow "
                      "around the sun",
                      &field_ref<&S::atmosphere, &Atmos::mie_anisotropy>},
    RenderSettingDesc{"atmosphere", "ozone_density", "ozone", T::number, 0.0F, 5.0F,
                      Atmos{}.ozone_density, "x", "Ozone absorption relative to Earth: the "
                      "twilight blue",
                      &field_ref<&S::atmosphere, &Atmos::ozone_density>},
    RenderSettingDesc{"atmosphere", "ground_albedo_r", "ground albedo R", T::number, 0.0F, 1.0F,
                      Atmos{}.ground_albedo_r, "",
                      "Planet surface albedo (red): the land past the terrain and the sky's "
                      "ground bounce",
                      &field_ref<&S::atmosphere, &Atmos::ground_albedo_r>},
    RenderSettingDesc{"atmosphere", "ground_albedo_g", "ground albedo G", T::number, 0.0F, 1.0F,
                      Atmos{}.ground_albedo_g, "", "Planet surface albedo (green)",
                      &field_ref<&S::atmosphere, &Atmos::ground_albedo_g>},
    RenderSettingDesc{"atmosphere", "ground_albedo_b", "ground albedo B", T::number, 0.0F, 1.0F,
                      Atmos{}.ground_albedo_b, "", "Planet surface albedo (blue)",
                      &field_ref<&S::atmosphere, &Atmos::ground_albedo_b>},
    RenderSettingDesc{"atmosphere", "world_origin_altitude_m", "origin altitude", T::number,
                      0.0F, 20000.0F, Atmos{}.world_origin_altitude_m, "m",
                      "Altitude of world height 0 above the planet's surface",
                      &field_ref<&S::atmosphere, &Atmos::world_origin_altitude_m>},
};

} // namespace engine::renderer::settings_table
