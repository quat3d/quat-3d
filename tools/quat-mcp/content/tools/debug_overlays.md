Turn the debug overlays the engine draws over the frame on or off, and see which are on. They appear in the editor viewport, in a game without the editor and in every `screenshot` (unless the shot passes its own `overlays`).

- `colliders`: collider wireframes, coloured by body: static green, dynamic or kinematic blue, sensors (trigger volumes) yellow. `static_bodies`, `dynamic_bodies` and `sensors` filter which colliders are drawn.
- `navmesh`: the baked navmesh's polygon edges (cyan). Bake one with `nav_bake` first.
- `joints`: the skeleton of every skinned mesh: amber bones with a small white cross at each joint.
- `routes`: patrol routes (magenta) with a cross at each point.

Lines behind geometry are drawn faintly, so a collider inside a mesh stays readable while its visible edges stand out.

Pass only the toggles to change, e.g. `{"colliders": true, "sensors": false}`; with no arguments it just reports them. Returns every toggle. For one look with different overlays, pass `overlays` to `screenshot` instead. For the geometry as numbers, use `debug_shapes`.
