# Runtime procedural geometry

`engine_geometry` (ROADMAP R23.1) builds meshes at runtime on the CPU: walls,
buildings, roofs, stones, roads and anything else a game generates instead
of loading. It has no graphics dependency, is part of the SDK's stable API
(`engine/geometry/*.hpp`), and returns `std::expected<…, core::Error>` from
everything that can fail. Degenerate input is refused with a precise error,
never a crash. The design is in
[`design/cozy-builder.md` §4.4](design/cozy-builder.md#44-runtime-procedural-geometry-r23);
the papers are in the [reading list](reading/README.md#procedural-building-curves--geometry).

R23.2 adds the runtime side: the `DynamicMesh` component and the dynamic
mesh store that uploads generated meshes in the background (see
[Dynamic meshes](#dynamic-meshes)), generator specs that scene files, remote
tools, MCP and Lua share, and static mesh colliders.

## Pieces

| Header | What it does |
|---|---|
| `mesh_data.hpp` | `MeshData`: vertices in the GPU layout (`asset::Vertex`), uint32 triangle indices, submeshes per material. `validate`, `compute_bounds`, `mesh_hash`, `append` (with a transform; mirroring keeps faces outward). |
| `mesh_ops.hpp` | `weld`, `compute_normals` (angle-weighted, split at a crease angle), `generate_uvs` (box or planar projection), `compute_tangents` (MikkTSpace), `optimize` (meshoptimizer vertex cache + fetch order). |
| `polygon.hpp` | 2D `Polygon` (outer ring + holes) and `PolygonSet`: `repair`, `offset` (miter / round / square joins), `boolean` (union, intersection, difference, xor), `simplify`, `signed_area`, `contains`. Clipper2 (vendored) on a 2^-16 m integer grid. |
| `triangulate.hpp` | Polygons with holes to triangles (earcut). Checks that the triangles cover the polygon, so self-intersecting input is reported, not silently mis-filled. The result is conforming: every input point is a vertex and no point lies inside another triangle's edge (earcut skips collinear points; they are put back), so walls and caps built from the same ring weld without T-junctions. |
| `straight_skeleton.hpp` | The weighted straight skeleton of a polygon with holes, and `roof_mesh`: hip, gable (weight 0), shed, mixed-pitch and flat-topped roofs. |
| `sweep.hpp` | `path_frames` (rotation-minimising frames along a polyline), `sweep` (a profile along a path, mitred corners, caps), `loft` (between profiles), `extrude` (a plan polygon upward, with an optional taper). |
| `stone.hpp` | `generate_stone`: seeded rounded-box / icosphere stones with noise and chipped facets. |

Conventions:

- **Plan polygons** are 2D `(x, y)`; outer rings counter-clockwise, holes
  clockwise (`repair` returns that). Generators that lift a plan into 3D put
  it in the world XZ plane: plan `(x, y)` at height `h` becomes `(x, h, y)`.
- **Profiles** for sweeps are 2D in the frame: x sideways (the frame
  normal), y up (the binormal). A counter-clockwise closed profile gives
  outward faces.
- **Units** are metres; UVs are metres / `uv_scale`.

## Roofs

```cpp
using namespace engine::geometry;
Polygon footprint{{{0, 0}, {8, 0}, {8, 4}, {4, 4}, {4, 8}, {0, 8}}, {}};
// One weight per edge: 1 = 45 degree slope, 0 = vertical gable,
// cot(pitch) in general (Kelly & Wonka 2011).
auto skeleton = straight_skeleton(footprint, std::vector<double>{1, 0, 1, 1, 0, 1});
RoofOptions roof;
roof.base_height = 3.0;   // eaves
roof.height_scale = 0.8;  // flatter than 45 degrees
roof.gable_material = 1;  // gable walls in their own submesh
auto mesh = roof_mesh(*skeleton, roof);
```

`max_height` cuts the roof flat at that height (a mansard-like top). The cap
is built from the cut faces' own rim (the edges two faces share cancel; the
rest is the cap's boundary), so it meets the slopes and gables exactly: the
roof is watertight above the eaves. The skeleton itself (`nodes`, `arcs`,
`faces`, `max_time`) is available for other uses: ridge lines, the medial
"spine" of a footprint, the largest inset before an outline breaks up.

Near-simultaneous events (for example a rectilinear footprint jittered by
1e-7 m, closer in time than the batching tolerance) can leave tiny arcs with
the same face on both sides; faces drop such zero-area spikes, and
`tests/geometry/straight_skeleton_test.cpp` fuzzes that case, nearly
straight vertices and rings touching at a vertex.

**What is refused.** Self-intersecting rings (run `repair` first), wrong
orientation, weights < 0, a ring with every weight 0, a region that only
weight-0 edges enclose (nothing ever sweeps it), and adjacent parallel
edges with different weights. That last case is ambiguous: the weighted
skeleton has no unique answer there (Biedl et al. 2015). Give parallel edges
that can meet the same weight.

**How it works.** Every edge is a line moving inward at its weight's speed;
wavefront vertices sit on two such lines. Edge events (an edge shrinks to a
point) and split events (a reflex or straight vertex reaches another edge)
are found per vertex and cached, then processed in time order. All events at
one point and time are resolved together as one generalised intersection
event (Kelly & Wonka 2011). This resolves the coincidences that rectilinear
footprints are full of: the four reflex corners of a cross meeting at its
centre, or a strip collapsing onto its ridge. Faces are assembled from the
vertex paths, and the result is checked: the faces of moving edges must tile
the polygon, or the call fails. The fuzz tests run thousands of random stars
(weighted and unweighted), unions of random rectangles (holes, touching
rings) and gable mixes.

## Walls and other sweeps

```cpp
std::vector<glm::dvec3> centre_line = /* sample your curve */;
auto frames = path_frames(centre_line);               // FrameOptions{.closed = true} for loops
std::vector<glm::dvec2> section{{-0.3, 0}, {0.3, 0}, {0.25, 2}, {-0.25, 2}};
SweepOptions sweep_options;
sweep_options.closed_profile = true;
sweep_options.cap_start = sweep_options.cap_end = true;
auto wall = sweep(section, *frames, sweep_options);
```

Corners are mitred, so a wall keeps its thickness through a bend; a corner
sharper than `miter_limit` (default 4x stretch, about 150 degrees) is refused.
Round sharp corners in the path instead. UVs run in metres along the path
(u) and around the profile (v). Paths are polylines for now: G18's
`engine_spline` curves plug in once it lands (TODO in `sweep.hpp`).

## Determinism

Every generator returns bit-identical `MeshData` for the same input on Linux,
Windows and macOS, x86-64 and arm64, so `mesh_hash` can key caches, and
networked or replayed games can regenerate rather than transfer geometry.

- `engine_geometry`, like every engine target, compiles without
  floating-point contraction (`-ffp-contract=off`; `/fp:precise` on MSVC;
  set project-wide on `engine_flags`, #101). Fused multiply-adds round
  once instead of twice, and compilers fuse differently: GCC fuses across
  statements by default, clang only within one, and arm64 always has FMA.
- No libm transcendentals: `sin`, `cos`, `atan2` and `acos` come from
  `src/geometry/det_math.cpp` (fdlibm kernels, only `+ - * /` and `sqrt`),
  because the C runtimes' versions differ in the last bit.
- MikkTSpace (`src/geometry/vendor/mikktspace`, zlib licence) and Clipper2
  (`src/geometry/vendor/clipper2`, Boost licence) are vendored rather than
  taken from vcpkg, so they build under these rules. Their trigonometry goes
  to `det_math`: MikkTSpace's `cos` and `acos`, and the `acos`, `sin`, `cos`
  and `atan2` that size Clipper2's round joins. A prebuilt Clipper2 would
  follow each C library there, and when `ceil(steps * angle)` lands near an
  integer one platform emits one more arc vertex per corner than another,
  which changes every point after it. `VendoredMathRule` (a CPU test)
  scans the vendored sources and fails if an upgrade brings a libm
  transcendental back.
- Random numbers are SplitMix64 (integers only); noise is integer-hashed.
- `tests/geometry/golden_test.cpp` pins hashes of roofs (flat-topped ones
  too), a swept wall, stones, a tapered extrusion, offsets with each join
  type, the four booleans and repair under both fill rules. They were
  computed with clang and libc++ on Linux and also match GCC 13 with
  libstdc++ at `-O3 -march=x86-64-v3`; CI checks MSVC and Apple clang on
  arm64.

## Limits

Work is bounded, so a request from a script or a model cannot stall the
main thread or exhaust memory; past a limit a call is refused with a precise
error.

| Limit | Value | Why |
|---|---|---|
| `kPolygonMaxPoints` | 2^20 points per polygon call | booleans and repair are O((n + k) log n) |
| `kPolygonMaxArcSteps` | 1024 round-join segments per full turn | a fine `arc_tolerance` on a large delta asks for `pi / acos(1 - tol / delta)` segments |
| `kPolygonMaxOffsetPoints` | about 4 M points from a round offset | estimated from the input's corners before any work |
| `kSkeletonMaxVertices` | 4096 vertices | the event simulation is super-quadratic in the worst case |

## Dynamic meshes

`engine/scene/dynamic_mesh.hpp` (ROADMAP R23.2). A game submits `MeshData`
to the `DynamicMeshStore` under a string id. Entities show it with a
`DynamicMesh` component naming the id:

```cpp
auto roof = geometry::roof_mesh(*geometry::straight_skeleton(footprint, weights), {});
store.submit("house_3/roof", std::move(*roof));      // version 1, 2, ... per id
registry.emplace<scene::DynamicMesh>(house, scene::DynamicMesh{.mesh = "house_3/roof"});
```

- **Uploads** go through a staging ring (`rhi::StagingRing`) with a per-frame
  byte budget (8 MiB by default). They are recorded as one transfer pass in
  the frame's render graph, and a mesh larger than the budget takes several
  frames. Nothing on the CPU waits for the GPU.
- **Swaps** happen at a frame boundary, the frame after the last copy was
  recorded. The previous version keeps drawing until then, so edits never
  pop or flicker. Replaced buffers are retired as of the frame being
  prepared (the frame loop starts the store's frame before any request or
  script runs) and freed after the fence wait of a later frame, once no
  frame in flight can read them.
- **Resubmitting** (a wall regenerated every frame while it is dragged): an
  upload that has started is never dropped. It finishes and is drawn while
  the newest version queues behind it (one queued version per id), so what
  is drawn trails the latest submit by a frame or two and never stalls.
- **Region updates**: `update_vertices(id, first, vertices)` changes a range
  of vertices and keeps the topology. Only those bytes are staged; the rest
  of the new version is copied on the GPU from the resident one. The remote
  and Lua forms recompute the normals around the moved vertices when none
  are given (`geometry::update_normals`: compute_normals' rule without
  splitting vertices) and re-orthonormalise tangents, widening the range to
  the vertices that changed.
- **Budgets**: one mesh at most `Config::max_mesh_bytes` (256 MiB), all
  meshes' latest versions together at most `Config::max_total_bytes` (1 GiB);
  a submit past either is refused.
- **Play mode**: the store is snapshotted at Play (sharing the data) and
  restored at Stop, so meshes a session generated, changed or removed are
  back as they were.
- **Motion vectors**: a mesh swapped for a new version, or region-updated,
  has no per-vertex history, so its motion vectors on the swap frame are the
  entity's transform motion only and TAA may show a one-frame ghost on a
  large jump. Per-vertex previous positions (as skinning has) are R23.2.2
  work if a game needs them.
- **Drawing**: a resolved `DynamicMesh` gets an ordinary `MeshRenderer`.
  Batching, shadows, motion vectors, culling, bounds and editor picking work
  as for any mesh. Its material is the flat `Primitive` material (colour,
  metallic, roughness, emissive_nits, material shader), shared between entities
  with equal materials. All submeshes draw with the entity's material: split
  a mesh by material into entities if it needs several.
- **Colliders**: `collider = mesh` builds a static Jolt `MeshShape` from the
  latest CPU version, with the entity's world scale baked in and the entity
  as the body's owner. After a change of mesh or transform the old body stays
  until the new state has held for six physics steps (50 ms), so a mesh
  regenerated every frame costs one BVH build when it settles. Moving
  dynamic bodies need primitive colliders.
- **Editor**: the Inspector's "Dynamic mesh" section edits the mesh id,
  the flat material and the collider; generator specs are edited through
  the geometry tools (remote, MCP, Lua).
- **Generators**: a `DynamicMesh` can carry a generator spec. When the store
  has no mesh under the id, or the spec changes, the spec runs and its
  output is submitted. A scene file therefore stores the recipe, not the
  triangles: `assets/scenes/procedural_village.json` (`QUAT_DEMO=village`)
  builds a walled village this way.

Remote control (`geometry.*`, `mesh.dynamic.*`), MCP (`geometry_generate`,
`geometry_polygon`, `mesh_dynamic_*`) and Lua (`geometry`) share one JSON
surface (`engine/scene/dynamic_mesh_api.hpp`).

## Generator specs

`engine/scene/geometry_spec.hpp`: one JSON object naming a generator. Unknown
fields and out-of-range values are refused, and the error names the field.
Point lists are bounded, so one request cannot stall the main thread: a
footprint's rings hold 2048 points together (at most 64 holes; half the
skeleton's own limit), a path 4096 points, a profile 1024, and path x
profile is checked against the output limit (2^20 vertices) before
generating. The kernel's own limits ("Limits" above) apply too.

| `type` | Fields (defaults) |
|---|---|
| `roof` | `polygon` [[x, z]] counter-clockwise; `holes` [[[x, z]]]; `weights` (one per edge, all 1); `base_height` (0); `height_scale` (1); `max_height` (0: none); `uv_scale` (1) |
| `sweep` | `path` [[x, y, z]]; `profile` [[x, y]]; `closed_path` (false); `closed_profile` (false); `caps` (true, closed profiles on open paths); `miter_limit` (4); `uv_scale` (1); `crease_angle` (40) |
| `extrude` | `polygon`; `holes`; `height` (1); `base_height` (0); `taper` (0); `caps` (true); `uv_scale` (1) |
| `stone` | `seed` (1); `size` [x, y, z] (0.4, 0.25, 0.3); `subdivisions` (3); `roundness` (0.6); `noise` (0.08); `chips` (3); `chip_depth` (0.15); `uv_scale` (0.5) |

## Cost

The straight skeleton caches events, so its cost grows roughly
quadratically: a 100-vertex footprint takes about 1 ms and 1000 vertices
about 70 ms (one core, release build). Sweeps, extrusions and stones are
linear in their output.
