Find out what the view shows at a point: which entity, where in the world, and which way its surface faces. `x` and `y` are viewport fractions (0, 0 is the top-left corner; 0.5, 0.5 is the centre), the same view `screenshot` captures without a `camera`.

The engine answers from the next rendered frame with a GPU pick pass. It redraws only that pixel with the frame's own geometry, levels of detail and alpha tests. The answer is therefore pixel-exact and matches what a screenshot shows: a click through a leaf's cut-out lands on what is behind it, and a unit standing in a crowd is told apart by its silhouette, not by a bounding box.

Returns `{hit: false}` over the sky or empty space, or `{hit: true, kind, entity, name, point, normal, distance, instance?, biome?}`:
- `kind`: `"mesh"` (an entity's mesh, primitive or model part), `"instance"` (a placement of an `instanced_mesh`; `instance` is its index in the component's `instances`), `"biome"` (a placement the `biome` component placed on the GPU; `entity` is the biome's entity and `biome` is `{recipe, recipe_name, block: [x, z], placement, part}`: which recipe placed it, in which 128 m block, its index among that block's placements, and the model part you hit) or `"terrain"` (`entity` is the terrain entity).
- `point`: the world position under the pixel, in metres.
- `normal`: the surface normal there.
- `distance`: the distance from the camera, in metres.

`entity` is null if the entity was destroyed meanwhile.

Use it to check what the player would click, to find the entity behind a visual bug in a screenshot (look at the screenshot, then pick that spot), or to place something exactly on a surface the camera sees. Grass blades and the ocean are not pickable; the pick goes through them.

The answer comes from the next rendered frame, so the engine must be drawing. If no frame answers within 5 seconds (the window is minimised or hidden, or the renderer is stalled), the call fails and says which; restore the window and pick again. `point` is exact to about a centimetre even far from the world origin.
