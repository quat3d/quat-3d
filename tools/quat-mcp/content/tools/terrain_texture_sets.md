List the texture sets a terrain material layer's `texture` can name.

The result is `{builtin, project}`:

- `builtin` is the engine's CC0 sets (`grass`, `dirt`, `rock`, `cliff`, `forest_floor`, `sand`, `snow`).
- `project` is each texture-set folder in the project: one that holds a `terrain_set.json`, cooked maps, or images named like an albedo and a normal map (a fresh `asset_import`). Each entry is `{name, state, error?}`. The `state` is `cooked`, `stale` (the sources, settings or cook version changed since the cook) or `uncooked`. `error` says what is wrong with the folder's maps.

A project texture set is a folder under `assets/` with an albedo map and a normal map, plus any of ARM, roughness, ambient occlusion and height maps, as PNG or JPEG. Maps are found by their names (`_diff`, `_color`, `_nor_gl`, `_NormalGL`, `_arm`, `_rough`, `_ao`, `_disp`, ...). This is the folder `asset_import` writes for a Poly Haven or ambientCG texture.

An optional `terrain_set.json` in the folder sets:

- `size`: the cooked size, a power of two from 64 to 4096. The default is 1024; every set a material uses must share one size.
- `albedo_luminance`: the mean linear albedo to calibrate to, 0..1. For example 0.22 for weathered rock or 0.8 for snow.
- `max_saturation`: the saturation cap, 0..1.
- `normal`: `"opengl"` or `"directx"`.
- `maps`: file names, keyed by `albedo`, `normal`, `arm`, `roughness`, `ao` and `height`.

To use a folder, pass it to `terrain_set` as a layer's `texture`. That tool cooks the folder first when it needs it. A folder does not have to be listed here to be used.
