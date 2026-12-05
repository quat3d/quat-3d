# Biomes: vegetation placed by terrain rules

A `biome` component on the terrain entity lists **recipes**. Each recipe
places copies of one model wherever the terrain suits it, over every
streamed tile, with no per-tile authoring (ROADMAP R14.4). The component is
`include/engine/scene/biome.hpp`. The CPU reference placement is
`include/engine/scene/biome_place.hpp` / `src/scene/biome_place.cpp`. The GPU
pass that places around the camera at runtime evaluates the same functions
(`assets/shaders/lib/biome_common.slang`) and matches it bit for bit.

## A recipe

| Field | Meaning |
|---|---|
| `gltf_path`, `gltf_node` | The model, as on `instanced_mesh` |
| `density` | Placements per m² where every rule is met (≤ 10) |
| `min_spacing` | Metres between two placements of the recipe (up to its cell size) |
| `range` | Placed within this distance of the camera at runtime (default 300 m; below) |
| `priority`, `clearance` | Competition between recipes (below) |
| `height`, `slope` | `[min, max]` or `[min, max, soft]`: full weight inside, falling smoothly to 0 over `soft` beyond either end. Slope bounds and `soft` are in degrees, but the fade is smooth in the slope's **cosine**: between cos(min) and cos(min − soft) at the shallow end, and between cos(max) and cos(max + soft) at the steep end. The rule never takes an arccosine, which keeps it deterministic. The fade is therefore slightly asymmetric in degrees: faster near flat ground, close to linear on steep slopes |
| `aspect` | Preferred downhill compass direction (`facing`, 0 = +Z, 90 = +X), `min_alignment` (cosine), `soft`, and `flat` (slopes gentler than this ignore aspect) |
| `tree_line` | Density fades to 0 over `falloff` below `altitude`, which rises by `aspect_shift` on steep slopes facing `warm` (and drops by as much facing away) |
| `flow`, `deposition`, `wear`, `curvature` | Range rules over the vista tiles' erosion fields (R27.1), each 0..1; ignored on classic tiles |
| `cluster` | `{scale, strength}`: a smooth value noise of `scale` metres scales the weight by `1 - strength + strength × noise` |
| `scale`, `random_yaw`, `align_to_normal`, `base_offset` | How each placement looks |
| `wind_scale`, `lod_bias`, `shadow_distance`, `cast_shadows` | As on `instanced_mesh` |

A rule given as `null` is off. In JSON, recipes patch by index: fields a
recipe does not mention keep their values. Recipe names must be unique: a
name keys the recipe's random stream. An unnamed recipe is keyed by its
index instead, so moving it moves its placements.

## How a candidate is placed

1. **Lattice.** A recipe's candidates sit on a world-space grid of square
   cells, one per cell, with cell = 1/√density. Each candidate is jittered
   inside its cell, staying `min_spacing / 2` clear of the cell's edges. This
   is jittered stratified sampling (Cook 1986).
2. **Hash.** All of a candidate's randomness comes from one pcg4d (Jarzynski
   & Olano 2020) of (seed, recipe key, cell x, cell z). The recipe key is a
   hash of the recipe's name, so reordering recipes keeps their placements,
   but renaming a recipe moves its placements.
3. **Rules.** The candidate's weight is the product of its rules over the
   ground under it, times the clustering noise. It is kept when a uniform
   draw falls below that weight (density-driven placement, van Muijden 2017).
4. **Competition.** A kept candidate is still rejected when a candidate of a
   **higher-priority** recipe stands within that recipe's `clearance` and
   passes its own rules. Recipes of equal priority do not compete.

A candidate belongs to the tile whose half-open square `[origin, origin +
size)` holds it. Everything above depends only on the candidate's cell and
the ground under it, so tiles meet without seams and streaming never moves a
placement. Only fixed-result arithmetic is used: `+ - * /`, `sqrt`, integer
hashing and the deterministic sine and cosine of scatter, compiled without
floating-point contraction. Placements are therefore bit-identical on every
platform; `tests/scene/biome_place_test.cpp` pins the bits.

## Competition, and its two trade-offs

`clearance` is a recipe's canopy radius: no lower-priority recipe places
inside it. A tree recipe with `priority` 1 and `clearance` 4 keeps a 4 m
disc clear of the shrubs (`priority` 0) under it.

**The test is non-transitive.** A competitor counts when it passes its *own*
rules. Whether a recipe of higher priority still suppressed it does not
matter. The cost is slight over-suppression: with three priority levels, a
shrub can be cleared by a sapling that a tree had itself cleared, so that
spot stays empty. The benefit is that a test reaches exactly one clearance
radius from the candidate. A transitive rule would chain through every
priority level, up to 32 clearances. The bound is what lets each tile
resolve competition exactly and on its own, on the GPU and on the CPU.

**Clearance is bounded.** A clearance reaches at most 3 of its own recipe's
cells (3/√density metres), so one test reads at most 7 × 7 = 49 competitor
cells. The codec refuses a larger clearance with a message that names the
limit at the recipe's density; the inspector notes the cap. Dense recipes
with a large clearance would cost thousands of cells per candidate. Give
the clearance to the sparse recipe (the trees), not the dense one.

**The rim strip.** A competitor near a tile edge may stand on the
neighbouring tile. Its ground (height, slope and erosion fields) is always
read from the tile that owns it (half-open squares), never from the tile
that asks, so the verdict cannot depend on which tile asks. The design does
not rely on neighbouring tiles agreeing about their shared edge texels.
They do for vista tiles, whose erosion blocks are shared, and the
2×2-tiles-vs-one-tile tests check it on their ground, but a normal near an
edge is still taken one-sided from its owner's texels. A candidate whose competitor's tile
is not resident is **pending**. It is neither placed nor rejected until that
tile streams in, so nothing is ever placed and then removed, and the final
set does not depend on the order tiles load in
(`BiomePlace.PlacementsDoNotDependOnTileLoadOrder`). At the edge of the
streamed window, this leaves a strip one clearance wide without the
lower-priority recipes. It lies far beyond vegetation draw distance.

## At runtime: blocks around the camera

Terrain tiles are kilometres wide. Placing a dense recipe over whole tiles
would mean millions of instances, so the GPU pass
(`renderer/biome_place_pass.hpp`, shader `biome_place.slang`) places
**128 m blocks** within each recipe's **`range`** of the camera
(`scene/biome_blocks.hpp`). This is how Horizon Zero Dawn places each layer
within a distance of the camera (van Muijden, GDC 2017). Blocks partition
the world like tiles do: a block's placements are exactly the CPU
reference's placements over its square. GPU and CPU agree bit for bit,
because every division and square root on both sides goes through
det_float's `rcp` / `rsqrt`, which the tests check exactly.

**Residency and the camera's path.** A block joins when it comes within
`range` and leaves beyond `range + 64 m`, so a camera at the edge of the
range does not churn blocks. As a result, the set of resident blocks depends
on how the camera got where it is, not only on where it is: blocks in the
64 m band are resident only if the camera came from their side. The
placements inside a block never depend on the path. The set of in-range
blocks that get placed doesn't either, because admission orders every
in-range job before every band job. Two camera paths that reach the same
pose therefore settle to the same in-range placements
(`BiomeBlocks.TwoCameraPathsSettleToTheSameInRangeSet`), which is what a
capture needs.

**Latency.** A job is counted on the GPU into a host-visible buffer of the
frame's ring slot. The CPU reads that buffer when the ring returns to the
same slot, three frames later. The ring is longer than the two frames in
flight, so that frame has finished and nothing waits. The CPU then admits
the job and records the write dispatch. A block therefore appears about
three frames after it is first counted. Work is also spread over frames: at
most 2^22 lattice cells per frame, each weighted by the competitor cells it
reads, and always at least one job.

**Memory and the budget.** Instances live in one pool of 2,048 chunks of
1,024 instances, 32 bytes each (64 MiB), allocated once. Each placed block
holds whole chunks. Jobs are admitted in order:
1. in range;
2. nearer;
3. higher priority;
4. then recipe, z and x.

When the next job doesn't fit, it and every later job are dropped, so the
farthest blocks and the lowest priorities go first, and a warning prints
once. Chunks a block frees wait three frames before reuse, so no frame still
in flight reads a chunk that is being rewritten. `biome.status` /
`biome_status` report the jobs, the placed blocks, what was dropped and the
pool use. A large `dropped` count asks for shorter ranges or lower
densities.

**Tiles.** The pass reads the nearest 32 resident tiles (heights, and the
fields of vista tiles). A block re-runs when a tile under it or within
competition reach arrives, leaves or changes, so candidates that were
pending on a missing tile are placed once it streams in.

## Drawing the placements

Each recipe's `model` (and `node`) resolves like an `instanced_mesh`'s:
the glTF is loaded under the project root and its static meshes become the
recipe's **parts** (`scene/biome_models.hpp`; a `BiomeModels` component the
engine keeps beside the `biome`). A recipe with no model places nothing
visible; one whose model fails to load is counted in `biome.status`'s
`unresolved`. Alpha-blended and transmissive parts are not drawn (they need
sorting, a follow-up); opaque and alpha-tested ones, foliage cards
included, are.

The draw passes read one 112-byte record per instance (model matrix,
normal matrix, level-of-detail history key), while a placement is 32 bytes
in the pool. The **draw arena** (`renderer/biome_arena.hpp`, shader
`biome_expand.slang`) holds one record per placement and part, on the GPU
only. A block is **expanded once, when it is placed** (by a compute pass
before the frame's culling), not every frame. The arena's draws feed the
same instanced pipeline as every other model: one draw per (recipe, part)
over every block of the recipe, reading the arena directly. The GPU culler
then culls each placement per view, picks its level of detail, and fades
far shadow casters (the recipe's `shadow_distance`, `lod_bias` and
`cast_shadows`). The draw's records may sit in scattered arena chunks: each
cull chunk names the run it reads.

**Levels of detail.** Every block and part keeps a range of history slots
while it is placed, so a placement keeps its level and crossfade as blocks
around it come and go. A block is expanded again only when its model
changes or its slots do.

**Velocity.** Placements are static: the velocity target sees only the
camera's motion over them.

**Memory.** The arena holds `render.settings` `biome.arena_instances`
records (default 524,288, 56 MiB, allocated once and re-allocated when the
setting changes; clamped to what the device allows in one allocation and
one storage-buffer range, `arena_limit`; if the allocation fails the arena
draws nothing, `biome.status` says why in `arena_error`, and it is retried).
Admission charges each block its pool chunks and, in the
arena, its chunks times its recipe's part count: a two-part tree costs two
records per placement. When either budget runs out, the farthest blocks and
lowest priorities are dropped, with a warning naming the setting. Freed
arena chunks wait three frames before reuse, like the pool's.

**Wind.** A recipe whose model has foliage materials bends like an
`instanced_mesh` of it (its `wind_scale` scales the bend). Once a frame, a
compute pass evaluates the wind field at every bending record's root, in runs
of 64 arena records (`foliage_wind_sample.slang` `range_main`), into a
per-record array that the GBuffer and every shadow cascade read. Every record
of a bending part is evaluated, culled or not (two field samples each, at most
2^20 records a frame).

**Picking.** `render.pick` / `render_pick` reports a placement as
`kind: "biome"`, with its recipe, block, index among the block's placements
(their lattice order: the placement pass writes a block's placements in that
order and the expansion keeps it), and the model part under the pixel.

Not yet: the placements are not in the diffuse GI's voxel scene, and do not
shelter the ground from rain (#638).

## Remote and MCP

`biome.preview` (MCP: `biome_preview`) runs the CPU reference over the
resident tiles. It returns, per recipe:

- `candidates`, `kept`, `suppressed`, `pending` and `per_hectare`;
- an even spread of sample placements.

It can be narrowed to one recipe (index or name) or a world `region`. A
request above about 2^20 candidate and competitor cells is refused.
`biome.status` (MCP: `biome_status`) reports what the GPU pass holds around
the camera, the draw arena's use (`arena_used` of `arena_capacity`, its
size the render setting `biome.arena_instances`, `render_settings_set`), and
the recipes whose model did not resolve (`unresolved`). Edit the recipes with `scene.update` / `scene_update` on the
`biome` component. See [`remote-control.md`](remote-control.md).
