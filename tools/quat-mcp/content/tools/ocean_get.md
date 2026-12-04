The scene's FFT ocean: `{in_scene, entity, enabled, sea_level, time_s, wind_from_weather, wind_speed, wind_dir_deg, fetch_km, depth_m, peak_enhancement, swell, amplitude, choppiness, seed, resolution, cascade_m, absorption, scattering, subsurface, foam, foam_decay_s, wake_foam, roughness, density_kg_m3, physics_cascades, effective_wind_speed, effective_wind_dir_deg, significant_height_m, peak_period_s}`.

- The waves follow a JONSWAP spectrum driven by the wind (from the scene's weather while `wind_from_weather`), the fetch (open water the wind has blown over) and the depth; `effective_wind_*` is the wind actually used.
- `significant_height_m` is the mean height of the highest third of the waves (4 standard deviations of the surface); `peak_period_s` the period of the most energetic waves.
- `sea_level` is the calm surface's world height; `time_s` the wave clock (it repeats every 256 s).
- Three cascades of `cascade_m` metres tile the waves from swell to ripples at `resolution` texels each.

Without an ocean (`in_scene: false`) the values describe the defaults that `ocean_set` would create.
