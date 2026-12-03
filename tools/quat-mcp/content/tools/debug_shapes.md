The debug overlay geometry as data: world-space line segments for collider wireframes, the navmesh, skeleton bones and patrol routes, whatever the `debug_overlays` toggles say. Use it to check numbers a picture can't settle: where a collider's corners are, whether the navmesh reaches a doorway, where a hand joint is.

Returns `{segments: [{a, b, kind, color, entity?}], count, truncated}`. `a` and `b` are world positions in metres, `kind` is `collider`, `navmesh`, `joint` or `route`, `color` is the overlay colour as `#RRGGBBAA`, and `entity` is the owner's id (navmesh edges have none).

- `entity` (id or name) limits the shapes to one entity; the navmesh is then left out.
- `kinds` picks which shapes, e.g. `["colliders"]` (default: all four).
- `max` (default 1000, at most 20000) caps the segments; `truncated` is true when more existed. A box collider is 12 segments, a sphere 72, a capsule 148.
