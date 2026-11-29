# Scatter: placement on terrain, along curves, on surfaces, with masks and brushes

Scatter places many copies of one model on a single entity: an
`instanced_mesh` whose `instances` a generator writes. R9.2 added the
terrain area (a rectangle or circle); R9.5 adds curves, surfaces, masks
and painted brush layers. The design is in
[`design/cozy-builder.md` §4.5](design/cozy-builder.md#45-placement-along-curves-on-surfaces-and-brushes-r95);
the code is `src/scene/scatter*.cpp` and
`include/engine/scene/scatter_domains.hpp`.

| Component | What it does |
|---|---|
| `scatter` | The procedural domain: `area` `rect` / `circle` (terrain around the entity), `curve` (along splines) or `surface` (on a mesh), plus the placement style: `scale`, `random_yaw`, `align_to_normal`, `base_offset`, `mirror`, `slope`, `height`, `max_instances`. |
| `scatter_masks` | World-space inclusion / exclusion masks that filter the scatter and the brush. |
| `scatter_brush` | A list of seeded add / erase strokes replayed on top of the scatter. |

`scatter_system` regenerates an entity when anything it reads changes: its
components, its transform, the ground under the area, any spline a curve
domain or mask reads, and the surface mesh. The `ScatterStatus` it leaves on
the entity (Inspector, `scatter.info`) says how many placements came from the
scatter and from the brush, and why nothing was placed when that happens.

## Determinism

The same inputs give the same placements, bit for bit, on Linux, Windows and
macOS for the curve and surface domains, masks and brushes, as engine_spline
does: the code uses only `+ - * /` and `sqrt`, its own polynomial sine and
cosine, integer hashing (PCG32, SplitMix64), and is compiled without
floating-point contraction. `tests/scene/scatter_determinism_test.cpp` pins
the hashes. Each candidate draws its randomness from a hash of (seed,
source, band, index), so a candidate's fate depends only on its own samples:
extending a curve at its end, or streaming terrain in, does not move the
placements that already exist. (The R9.2 rect / circle area uses libm's
`cos` / `sin` in its Poisson-disc sampler; it is deterministic per platform.
A brush layered over a rect / circle scatter inherits that: its erase strokes
pick placements by their position bits, so they are deterministic per
platform too.)

## Along curves (`area: "curve"`)

```json
"scatter": {
  "area": "curve", "seed": 4, "random_yaw": false,
  "curve": {
    "network": 0, "spline": 12,
    "pattern": "regular", "spacing": 0.8, "jitter": 0.3,
    "fit_to_ends": false, "start_margin": 0.5, "end_margin": 0.5,
    "bands": [ { "across": [1.6, 1.6] },
               { "across": [-1, 1], "relative": true, "spacing_scale": 0.5 } ],
    "align": "tangent", "yaw_jitter": 8, "skip_tags": 1
  }
}
```

- **Source.** `network` ≠ 0 reads every spline of that G18.2 curve network,
  split at its nodes (one placement per shared node, so fence posts at a T
  junction are not doubled); `spline` ≠ 0 narrows it to the spline whose
  `id` matches. `network` 0 with `spline` ≠ 0 reads the spline(s) with that
  id. Both 0: the entity's own `spline`.
- **Spacing.** `regular`: every `spacing` metres from `phase`, each moved by
  up to ±`jitter`/2 spacings. `poisson`: gaps drawn uniformly from
  [`min_spacing`, 2 `spacing` − `min_spacing`] (mean `spacing`, never below
  `min_spacing`). `fit_to_ends` stretches the spacing so placements land on
  both ends (and divides a closed loop evenly). Margins keep each curve or
  network edge's ends clear.
- **Bands.** Each band is a row across the curve: `across` is the offset
  range along the curve's right vector (metres, or half widths when
  `relative`: −1 is the left edge, 1 the right edge), with its own
  `spacing_scale` and `phase`. No bands: one row on the centre line.
- **Alignment.** `up`: upright, random yaw when `random_yaw`. `tangent`: +X
  along the curve (on XZ), +Y up — posts, hedges. `frame`: the curve's
  rotation-minimising frame (+X tangent, +Y its up), for rails on slopes and
  ribbons. `yaw_jitter` turns `tangent` / `frame` placements by up to that
  many degrees. `align_to_normal` tilts `up` / `tangent` placements toward the
  ground normal.
- **Tags.** A placement is skipped where the spline segment's `tags` share a
  bit with `skip_tags` (a segment carries the tags of its start point): mark
  the gate in a fence's spline and the posts leave it open.
- **Ground.** Splines that `follow_ground` take each placement's height and
  normal from the terrain (a candidate over unloaded ground waits for it);
  others keep the curve's height. `slope` and `height` filter as for areas.

## On surfaces (`area: "surface"`)

```json
"scatter": { "area": "surface", "align_to_normal": 1,
             "surface": { "mesh": "primitive:cube", "density": 40,
                          "min_spacing": 0.05, "normal": [80, 100] } }
```

The mesh is in the scatter entity's frame: `"primitive:<shape>"` (cube,
sphere, plane, cylinder, cone, capsule: the unit meshes `primitive` uses) or
an id a `ScatterSources::mesh` resolver knows (R23.2's `DynamicMesh` store
plugs in there). Triangles are chosen by area and points are uniform inside
them (Osada et al. 2002), so `density` holds per square metre of the faces
that pass the `normal` filter (angle from world up: [0, 30] upward faces
such as moss, [80, 100] walls such as ivy roots). `min_spacing` is 3D.

## Masks (`scatter_masks`)

```json
"scatter_masks": { "masks": [
  { "kind": "curve", "mode": "exclude", "network": 1, "distance": 0.3, "width_factor": 1 },
  { "kind": "box", "mode": "exclude", "centre": [4, 1, 9], "half_extents": [3, 2, 4], "yaw": 30 },
  { "kind": "paint", "mode": "include", "channel": "soil", "range": [0.5, 1] }
] }
```

A placement is kept when it is inside no `exclude` mask and, if any
`include` mask exists, inside at least one. Kinds: `curve` (XZ distance to
the referenced splines ≤ `distance` + `width_factor` × half the local width:
`width_factor` 1 keeps things off a path of the spline's width), `polygon`
(a world XZ ring, outset by `distance`), `box` (world centre, half extents,
yaw about +Y), `sphere`, and `paint` (a G19 terrain paint channel — dirt,
gravel, soil, grass — whose weight is within `range`; until terrain edits
provide the channels, every point reads 0, so `[0, 0.1]` means "unpainted").

## Brush layers (`scatter_brush`)

```json
"scatter_brush": { "min_spacing": 0.6, "scale": [0.8, 1.1],
                   "strokes": [ { "op": "add", "centre": [2, -1], "radius": 3, "density": 1.5, "seed": 7 },
                                { "op": "erase", "centre": [2, 0], "radius": 1, "strength": 1, "seed": 8 } ] }
```

Strokes replay in order on top of the entity's scatter (if it has one). An
`add` throws darts in its circle and keeps those at least `min_spacing`
(XZ) from every placement, so painting a spot again fills gaps instead of
piling up; it samples the ground and honours the masks and the brush's
`slope` / `height`. An `erase` removes each placement inside with
probability `strength`. `centre` is an XZ offset from the entity, so the
layer moves with it. Because the replay is exact, undo is removing the last
stroke (remote `scatter.undo`, Lua `scatter.undo`, the Inspector's *Undo
stroke*).

Removing a generator: removing the `scatter` or the `scatter_brush` of an
entity that has only that one keeps its placements (baked). When the entity
has both, removing one regenerates the other without it — the brush strokes
replay on nothing, or the scatter places without the strokes. Remove both to
bake the combined layer.

## APIs

- Remote: `scatter.stroke`, `scatter.undo`, `scatter.info`
  ([`remote-control.md`](remote-control.md)); the components through
  `scene.update`.
- MCP: `scatter_stroke`, `scatter_undo`, `scatter_info`, and the components
  through `scene_update`.
- Lua: `scatter.stroke`, `scatter.undo`, `scatter.info`
  ([`scripting.md`](scripting.md)).
- Scene change events (A11.2): a stroke or an undo that changes a brush,
  from the remote API or Lua, reports a `component_changed` for its
  `scatter_brush` (the Inspector's edits are reported like any component's);
  regenerating the placements is not reported separately.
- Inspector: the Scatter section shows the curve / surface settings; Scatter
  masks and Scatter brush have their own sections.

## Performance

Generation runs on the CPU when inputs change, never per frame: curve
placement is O(placements), surface sampling O(triangles + placements ×
log triangles), masks add a closest-point query per curve mask per
candidate, and a brush replays all its strokes on each change. The output is
an ordinary `InstancedMesh`, so GPU culling and LOD (R9.4) apply unchanged.
