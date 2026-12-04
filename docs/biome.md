# Biomes: vegetation placed by terrain rules

A `biome` component on the terrain entity lists **recipes**. Each recipe
places copies of one model wherever the terrain suits it, over every
streamed tile, with no per-tile authoring (ROADMAP R14.4). The component is
`include/engine/scene/biome.hpp`. The CPU reference placement is
`include/engine/scene/biome_place.hpp` / `src/scene/biome_place.cpp`. The GPU
pass that places resident tiles at runtime (R14.4 PR 2) evaluates the same
functions and is tested against it.

## A recipe

| Field | Meaning |
|---|---|
| `gltf_path`, `gltf_node` | The model, as on `instanced_mesh` |
| `density` | Placements per m² where every rule is met (≤ 10) |
| `min_spacing` | Metres between two placements of the recipe (up to its cell size) |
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

## Remote and MCP

`biome.preview` (MCP: `biome_preview`) runs the CPU reference over the
resident tiles. It returns, per recipe:

- `candidates`, `kept`, `suppressed`, `pending` and `per_hectare`;
- an even spread of sample placements.

It can be narrowed to one recipe (index or name) or a world `region`. A
request above about 2^20 candidate and competitor cells is refused. Edit the
recipes with `scene.update` / `scene_update` on the `biome` component. See
[`remote-control.md`](remote-control.md).
