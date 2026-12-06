#pragma once

// Private to render_settings.cpp: the global-illumination rows of the
// descriptor table (R15.1, gi_settings.hpp), kept here so the table's
// translation unit stays small.

#include <array>

#include "render_settings_fields.hpp"

namespace engine::renderer::settings_table {

using Gi = GiSettings;

inline constexpr std::array k_gi_fields = {
    RenderSettingDesc{"gi", "enabled", "enabled", T::boolean, 0.0F, 1.0F, 0.0F, "",
                      "Bounced diffuse light from a probe volume that follows the camera",
                      &field_ref<&S::gi, &Gi::enabled>},
    RenderSettingDesc{"gi", "quality", "quality", T::choice, 0.0F,
                      static_cast<float>(gi_quality_names.size() - 1), 0.0F, "",
                      "Preset for the probe counts, rays, cascades and update period: low, "
                      "medium, high (the defaults) or apple (Apple silicon laptops); custom "
                      "uses the rows below as set, a preset overrides them",
                      &field_ref<&S::gi, &Gi::quality>, gi_quality_names},
    RenderSettingDesc{"gi", "probe_spacing_m", "probe spacing", T::number, 0.0F,
                      Gi::k_spacing_m.max, Gi{}.probe_spacing_m, "m",
                      "Distance between probes; 0 = auto, picked from the room's free height "
                      "(smaller = finer light, smaller volume; manual: 0.25 to 8)",
                      &field_ref<&S::gi, &Gi::probe_spacing_m>},
    RenderSettingDesc{"gi", "probes_xz", "probes across", T::integer,
                      static_cast<float>(Gi::k_probes_xz.min),
                      static_cast<float>(Gi::k_probes_xz.max), static_cast<float>(Gi{}.probes_xz),
                      "", "Probes along x and z around the camera",
                      &field_ref<&S::gi, &Gi::probes_xz>},
    RenderSettingDesc{"gi", "probes_y", "probes up", T::integer,
                      static_cast<float>(Gi::k_probes_y.min), static_cast<float>(Gi::k_probes_y.max),
                      static_cast<float>(Gi{}.probes_y), "", "Probes along y around the camera",
                      &field_ref<&S::gi, &Gi::probes_y>},
    RenderSettingDesc{"gi", "rays_per_probe", "rays per probe", T::integer,
                      static_cast<float>(Gi::k_rays.min), static_cast<float>(Gi::k_rays.max),
                      static_cast<float>(Gi{}.rays_per_probe), "",
                      "Rays traced from each probe every frame (more = less noise, more cost)",
                      &field_ref<&S::gi, &Gi::rays_per_probe>},
    RenderSettingDesc{"gi", "cascades", "cascades", T::integer,
                      static_cast<float>(Gi::k_cascades.min), static_cast<float>(Gi::k_cascades.max),
                      static_cast<float>(Gi{}.cascades), "",
                      "Probe volumes around the camera, each twice the size of the last",
                      &field_ref<&S::gi, &Gi::cascades>},
    RenderSettingDesc{"gi", "hysteresis", "hysteresis", T::number, Gi::k_hysteresis.min,
                      Gi::k_hysteresis.max, Gi{}.hysteresis, "",
                      "Share of the previous light kept each frame (higher = smoother, slower)",
                      &field_ref<&S::gi, &Gi::hysteresis>},
    RenderSettingDesc{"gi", "update_period", "update period", T::integer,
                      static_cast<float>(Gi::k_update_period.min),
                      static_cast<float>(Gi::k_update_period.max),
                      static_cast<float>(Gi{}.update_period), "frames",
                      "Probes update every N frames, 1/N of them per frame (higher = cheaper)",
                      &field_ref<&S::gi, &Gi::update_period>},
    RenderSettingDesc{"gi", "intensity", "intensity", T::number, Gi::k_intensity.min,
                      Gi::k_intensity.max, Gi{}.intensity, "x",
                      "Multiplier on the indirect diffuse light",
                      &field_ref<&S::gi, &Gi::intensity>},
    RenderSettingDesc{"gi", "normal_bias", "normal bias", T::number, Gi::k_bias.min,
                      Gi::k_bias.max, Gi{}.normal_bias, "spacing",
                      "Lookup offset along the surface normal (less leaking, less contact)",
                      &field_ref<&S::gi, &Gi::normal_bias>},
    RenderSettingDesc{"gi", "view_bias", "view bias", T::number, Gi::k_bias.min, Gi::k_bias.max,
                      Gi{}.view_bias, "spacing", "Lookup offset toward the viewer",
                      &field_ref<&S::gi, &Gi::view_bias>},
    RenderSettingDesc{"gi", "relocation", "probe relocation", T::boolean, 0.0F, 1.0F, 1.0F, "",
                      "Move probes out of walls and away from nearby surfaces",
                      &field_ref<&S::gi, &Gi::relocation>},
    RenderSettingDesc{"gi", "classification", "probe classification", T::boolean, 0.0F, 1.0F,
                      1.0F, "", "Switch off probes inside geometry or with nothing to light",
                      &field_ref<&S::gi, &Gi::classification>},
};

} // namespace engine::renderer::settings_table
