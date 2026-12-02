Place a deferred decal — paint, dirt, cracks, signs, footprints, scorch marks, posters — on whatever opaque surface lies under it, and return its report (`decal_query`'s shape, with the new `entity`).

- Placement is like sticking a sticker: `position` is the decal's centre on the surface (a `render_pick` hit is ideal), `normal` the surface's normal there (default up, a floor), `size` [width, height] in metres, `depth` how far the box reaches either side of the surface (raise it on bumpy ground), `rotation_deg` a turn about the normal. With no turn the texture's top edge faces -Z on floors and up on walls.
- It writes the GBuffer before lighting, so it is lit, shadowed, wet and reflected like the surface it lands on. It covers every opaque surface inside its box (terrain, meshes, grass ground) — keep boxes thin where other objects pass through.
- Look: `albedo` texture (its alpha is the decal's shape), `normal_map`, `orm` (glTF packing: G roughness, B metallic), all project-relative `.png` / `.jpg` / `.ktx2` files (`asset_import` brings textures in). `color` tints the albedo (alone, it paints a solid colour), `opacity`, `roughness` and `metallic` (factors on the orm texture, or the values without one), `normal_strength`.
- `channels` picks what it writes: `albedo`, `normal`, `roughness`, `metallic` (default the first three: a wet patch is `["roughness"]` with roughness 0.05; a dent is `["normal"]` with a normal map).
- `angle_fade` [start, end] degrees keeps it off surfaces tilted away from the projector (default [60, 80]); `edge_fade` softens where the box ends; `sort_order` (higher on top); `fade_distance` / `fade_length` stop drawing it far from the camera.

Fields are checked all or nothing; an error names the field.
