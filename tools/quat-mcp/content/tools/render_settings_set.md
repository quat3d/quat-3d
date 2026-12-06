Change renderer settings; the next frame renders with them, so follow up with `screenshot`. Give only the groups and fields that change — everything else keeps its value. The engine range-checks every value and rejects the whole call (changing nothing) if any field is wrong; the error names the field and its range. Returns every group's new values.

Examples:
- brighter, fixed exposure: `{"exposure": {"auto": false, "compensation_ev": 0.5}}`
- keep auto exposure but darken one stop: `{"exposure": {"compensation_ev": -1}}`
- softer, wider glow: `{"bloom": {"intensity": 0.12, "radius": 1.5, "threshold": 0.8}}`
- softer shadow edges and no acne: `{"shadows": {"pcf_radius": 2.5, "normal_bias_texels": 1.5}}`
- shadows further out, coarser near the camera: `{"shadows": {"max_distance": 400, "split_lambda": 0.6}}`
- cheaper shadows in dense foliage (small casters stop casting into the coarse far cascades): `{"shadows": {"caster_min_texels": 3}}`; per model, `instanced_mesh.shadow_distance` stops far placements casting at all. `{"shadows": {"gpu_culling": false}}` draws every caster into every cascade (compare with `profile_frame`)
- cheaper dense foliage with mesh levels of detail (models cooked with `--lods`): coarser levels sooner with `{"lod": {"screen_threshold_1": 0.4, "screen_threshold_2": 0.2, "screen_threshold_3": 0.08}}`, coarser shadow casters with `{"shadows": {"lod_bias": 1}}` (shadow levels switch in one frame, without the crossfade, so a positive bias brings that switch closer to the camera), and per model `instanced_mesh.lod_bias`. A visible pop at a level change wants a longer `lod.crossfade_frames`; levels changing back and forth want a wider `lod.hysteresis`. `{"lod": {"enabled": false}}` draws full detail everywhere (compare with `profile_frame`)
- foliage in the wind (needs weather: `weather_set` decides the wind): calmer trees with `{"foliage": {"bend_scale": 0.5}}`, branch motion and leaf flutter (off by default until #584: cards shear) with `{"foliage": {"detail_scale": 1}}`, everything still with `{"foliage": {"wind": false}}`. Per model, `instanced_mesh.wind_scale`; per material, the foliage fields of `material_set` (`wind_bend`, `leaf_flutter`, ...)
- a denser or farther biome than the draw arena holds (`biome_status` shows `dropped` with `arena_used` near `arena_capacity`): `{"biome": {"arena_instances": 1048576}}` (112 bytes of GPU memory each); a smaller arena saves memory and drops the farthest blocks first
- stronger, wider ambient occlusion: `{"ao": {"radius": 1.5, "strength": 3}}`
- dimmer sky light: `{"ibl": {"intensity": 0.6}}`
- sharper, longer reflections on glossy floors: `{"ssr": {"quality": "high", "max_roughness": 0.7}}`
- compare the old single-scattering metals: `{"ibl": {"multiscatter": false}}`
- GI too slow on this machine (an Apple M2 laptop, an integrated GPU): `{"gi": {"quality": "apple"}}` (or `low` / `medium`; `high` is the engine's defaults, `custom` the individual fields): a preset overrides the probe counts, rays, cascades and update period; `render_gi_presets` lists what each costs
- bounced light (colour bleeding, darker interiors) from the probe-volume GI: `{"gi": {"enabled": true}}`; the probe spacing is `"auto"` by default (the engine picks 0.5 to 1.5 m from the room's free height; `render_gi_status` shows what it picked), or set `{"gi": {"probe_spacing": 0.75}}` in metres to override it (keep at least four probe rows between floor and ceiling: a spacing of at most a quarter of the room's height; the engine log warns once when a manual spacing breaks this), a larger lit area with `probes_xz` / `probes_y` (cost grows with probes x `rays_per_probe`; compare with `profile_frame`; `update_period` N updates 1/N of the probes per frame, cheaper at the same response speed but noisier). Light leaking through thin walls wants a larger `normal_bias`; slow-to-follow light changes a lower `hysteresis`
- render at half resolution per axis and upscale (needs TAA on): `{"upscaler": {"mode": "performance"}}`
- render every pixel even on a Retina / scaled Wayland window (the default `auto` renders at 2/3 per axis at pixel density 1.5 or more): `{"upscaler": {"mode": "native_aa"}}`
- filmic highlights: `{"tonemap": {"operator": "agx"}}`
- shallow depth of field (the active camera's lens and focus decide the blur): `{"dof": {"enabled": true}}`
- warm golden-hour grade: `{"grading": {"temperature_k": 5200, "contrast": 1.1, "gain_r": 1.04, "lift_b": 0.02}}`
- a look LUT from the project: `{"grading": {"lut": "assets/luts/teal_orange.cube", "lut_contribution": 0.7}}` (the file must be a valid `.cube` inside the project; `""` removes it)
- lens character: `{"film": {"vignette_natural": 1, "grain_intensity": 0.25}}`
- exposure from the camera (aperture, shutter, ISO on its `camera` component): `{"exposure": {"physical": true}}`

Change one group at a time and compare screenshots; `render_settings_reset` undoes a group.
