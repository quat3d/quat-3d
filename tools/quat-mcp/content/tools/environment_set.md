Change the sun, the clouds, the atmosphere, the height fog and the sky source. Every field is optional, and omitted fields keep their values. Returns the new environment, in the same form as `environment_get`.

Examples:
- sunset: `{"sun": {"elevation_deg": 6, "azimuth_deg": 200}}`
- overcast: `{"clouds": {"enabled": true, "coverage": 0.85, "density": 40}}`
- clear sky: `{"clouds": {"enabled": false}}`
- hazy summer air, ranges fading to pale blue: `{"atmosphere": {"mie_density": 4}}`
- crisp, deep-blue alpine air: `{"atmosphere": {"mie_density": 0.4, "rayleigh_density": 1.2}}`
- a camera flying 3 km over a world whose ground is at sea level: `{"atmosphere": {"world_origin_altitude_m": 0}}`
- mist lying in the valleys below 300 m: `{"fog": {"density": 0.002, "base_height_m": 300, "height_falloff": 0.01}}`
- light the scene with a panorama: `{"sky": "hdri", "hdri": {"path": "assets/hdri/meadow_2k.hdr"}}`
- turn the panorama so its sun rakes the scene, a bit darker: `{"hdri": {"rotation_deg": 120, "intensity": 0.8}}`
- back to the procedural sky: `{"sky": "procedural"}`

An HDRI (`hdri.path`) is a Radiance `.hdr` equirectangular panorama inside the project (for example a CC0 Poly Haven download under `assets/hdri/`). It replaces the sky for the background, the ambient light and the reflections. With `hdri.sun` on (the default), the panorama's sun becomes the shadow-casting sun light. It is removed from the panorama so its light is not counted twice. While the panorama's sun lights the scene (`environment_get` `sun.source` is `"hdri"`), `sun` edits are refused: rotate the panorama (`hdri.rotation_deg`), scale it (`hdri.intensity`), or set `hdri.sun` to false to light with the scene's own sun or the world clock's. A file that fails to load is reported in the error, and `environment_get` shows it under `hdri.error`.

`atmosphere` and `fog` are the render settings' groups of those names, with the same fields and ranges. A value out of range or an unknown field is refused with an error that names it, and nothing in the request is applied. Changing the atmosphere recomputes the sky's lookup tables on the next frame.
