Change the terrain's shape. Fields go under `fields`; any field you omit keeps its value. The engine validates every field and rejects the whole call, changing nothing, with an error that names the field.

Changing a shape field regenerates the terrain. The GPU builds it over a few frames; poll `terrain_status` until `generating` is false. `snowline` only affects shading and applies at once.

To get a real mountain range, set `"synthesis": "vista"`. That mode runs a whole-world erosion pass, then sharp ridges, gullies and hydraulic erosion on each tile. The vista fields:

- `relief`: the highest peak in metres, 1 to 6000. 2000 to 3000 reads as alpine.
- `ridge_sharpness`: 0 gives rounded crests, 1 gives knife-edge arêtes.
- `detail`: the secondary ridges and spurs, as a fraction of `relief` (0.05 to 0.2).
- `gullies`: the downslope gully texture (0 to 2).
- `world_seed`: picks a different arrangement of ranges and valleys.
- `uplift`: strength of the uplift belts; 0 gives a plain.
- `stream_power_k`: higher values cut denser, deeper valley networks.
- `world_size` / `world_resolution`: the area and texel count of the world pass.

Erosion fields (both modes):

- `erosion_steps`: number of hydraulic steps.
- `erosion_rate`: how strongly erosion cuts.
- `erosion_capacity`: how much sediment flowing water can carry.
- `erosion_talus`: the steepest slope that survives; 1 is 45°.
- `erosion_relax`: number of thermal relaxation cycles.

Big changes (`resolution`, `world_resolution`, `stream_power_steps`) cost generation time. `world_resolution² × stream_power_steps` is capped at 1025² × 1000; the error gives the largest step count that fits.

`material` changes the ground's look and applies at once; nothing regenerates. Give a preset name, or an object of material fields and `layers` (the `terrain` component's `material`, see the components resource). A layer's `texture` is a built-in set or a project texture-set folder, for example `"assets/imported/ambientcg/rock023"`. `terrain_texture_sets` lists both. A folder whose maps are new or changed is cooked with quat-cook before the call, and the result lists it under `cooked_texture_sets`. A missing folder or a missing map fails the call and names the set and the map.

To use an imported texture as the cliffs: `{"fields": {"material": {"preset": "alpine", "layers": [{}, {}, {}, {"texture": "assets/imported/ambientcg/rock023"}]}}}`. Read the current layers with `terrain_get` first to find the right index.

Example: `{"fields": {"synthesis": "vista", "relief": 2500, "ridge_sharpness": 0.7, "world_seed": 42}}`.
