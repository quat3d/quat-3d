Read the terrain's shape: every field of the scene's `terrain` component, i.e. its synthesis mode and parameters.

Returns `{present, entity, regenerating, terrain}`. `present` is false when the scene has no terrain. `terrain.synthesis` is `"classic"` (rolling hills and small mountains) or `"vista"` (a kilometre-scale eroded mountain range). Vista terrains also report `relief`, `ridge_sharpness`, `detail`, `gullies`, `world_seed`, `world_size`, `world_resolution`, `uplift`, `stream_power_steps` and `stream_power_k`.

Use `terrain_status` for generation progress and loaded bounds, and `terrain_set` to change the shape.
