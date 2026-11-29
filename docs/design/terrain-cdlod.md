# Far-field terrain LOD (R27.2) — design

Status: R27.2.1 on `feat/r26-2-terrain-cdlod` (#183); R27.2.2 (Hi-Z) and
R27.2.3 (reversed-Z) open. Scope of record: ROADMAP R27.2.

## Goal

Draw the terrain to the geometric horizon with stable near detail, replacing
the per-tile chunked geomipmaps (CPU LOD + skirts) with Continuous
Distance-Dependent LOD:

> F. Strugar, "Continuous Distance-Dependent Level of Detail for Rendering
> Heightmaps", *Journal of Graphics, GPU, and Game Tools* 14(4), 2009.

## Height field: one continuous function over a page pyramid

All terrain heights come from **height pages** (R32F images), bound together
as one sampled-image array of 128 (`g_cdlod_pages`, non-uniform index):

- **near pages** — the streamed tiles (`TerrainStreamer`, full resolution, the
  same images physics, nav, grass and edits use; an edit that replaces a tile
  image replaces its page, nothing is copied);
- **far pages** — four camera-centred levels of a coarse far-field heightmap
  at 1025², each 4× wider than the last (4 / 16 / 64 / 256 tiles: 8 / 32 /
  128 / 512 km with 2 km tiles), snapped to their texel lattice and recentred
  as the camera moves (geometry clipmaps, Losasso & Hoppe 2004). They come
  from a `terrain::FarFieldSource`; until R27.1's whole-world pass lands, the
  source is `GeneratorFarField`, the noise generator evaluated on a coarse
  lattice (no erosion).

The rendered height is **one function H(x, z)** of world position, evaluated
identically by every node, every pass and the CPU reference
(`terrain::HeightComposite`):

```
F(p) = far levels blended coarse -> fine, each faded out near its footprint edge
w(p) = min over the 3x3 tiles around p of max(presence_t, ramp(dist(p, tile_t)))
H(p) = lerp(F(p), N(p), w(p))        N = the near tile containing p
```

`presence_t` fades a tile in over `terrain_fade_seconds` (0.4 s) after it
streams in, and out before it is dropped, so near detail never pops; the
spatial ramp blends the loaded window into the far field over a band inside
the window's outer tiles. Because H does not depend on which node draws a
point, CDLOD's morph invariant (a level-l vertex at morph 1 lies on the
level-(l+1) grid) keeps the surface crack-free across levels **and** across
sources, without skirts or stitching.

**Replacing a page** (an edited tile, a recentred far level) never drops
terrain: the old page keeps drawing until the new page's min/max pyramid is
built (`TerrainCdlod::page_ready`), then is released.

## Quadtree selection (GPU, compute)

A world-aligned implicit quadtree on the near tiles' texel lattice: leaf nodes
are 32×32 quads, tiles are nodes at level T, far-field roots are larger nodes
around the camera. Strugar's `LODSelect` runs breadth-first in compute
(`terrain_lod_select.slang`, one workgroup per view: camera, shadow casters).
Node boxes come from per-page min/max pyramids (`terrain_bounds.slang`: 64×64
cells over 64 workgroups, then a one-workgroup reduction; at most four pages
per frame). LOD is by 3D distance against per-level ranges, with frustum
culling; Hi-Z occlusion is R27.2.2. Selected nodes (and Strugar's
partially-subdivided quadrants) become 16×16-quad **patches** in per-bucket
instance ranges with one indirect draw each: a bucket per loaded tile (so the
tile's material descriptors keep working) plus one far bucket. Every bucket
draws the same instanced patch mesh with one plain indexed indirect draw.
Lavapipe (Mesa 25.2) applies the count buffer of an earlier
`vkCmdDraw*IndirectCount` in the command buffer to later plain indirect
draws: before #167 gated `drawIndirectCount` off there
(`rhi::indirect_count_state_is_per_draw`), a mesh caster the GPU culler
emptied (count 0) made the terrain casters after it draw nothing, and the
`mountain-forest` meadow lost its hill shadow
(`GpuTerrainShadow.RidgeStillShadowsAfterAnEmptiedCasterDraw` guards it).
The shadow cascades declare the selection's outputs as graph reads
(`ShadowCaster::reads`), so they are ordered after, and synchronised with,
`terrain_lod_select`. The rain-occlusion map (R13.2) draws the same casters
and declares the same reads. They are the sun-shadow selection, culled
against the cascades' caster volume, which holds the on-screen part of the
96 m map; terrain off screen is not in it
(`GpuPrecipitation.NothingFallsUnderATerrainRoof`).

`terrain::cdlod_roots` / `cdlod_select` is the deterministic CPU reference the
GPU selection is tested against (`GpuTerrainCdlod.SelectionMatchesTheCpuReference`).

## Vertex stage, shared by every pass

`lib/terrain_cdlod.slang` `cdlod_vertex`: patch instance → grid vertex → H at
the grid point → 3D distance → morph factor → morphed xz → H again, minus the
planetary curvature drop. The GBuffer (`terrain.slang`, with velocity) and
the shadow cascades (`terrain_shadow.slang`, selection run against the caster
volume at the camera's LOD) call it, so they draw identical geometry.
`terrain_cdlod_probe.slang` runs it in compute for the test that compares it
with the CPU `cdlod_vertex` and checks shared edges on the GPU
(`GpuTerrainCdlod.VertexFunctionMatchesTheCpuReference`).

## View distance and curvature

The distance drawn is the smallest of the `view_distance` cap (default
150 km), the far field's coverage (3/8 of the coarsest level's extent: the eye
is at most 1/8 off its centre) and the **geometric horizon** from the eye's
altitude, `cdlod_horizon_distance`:

```
sqrt(2Ra + a²) + sqrt(2Rb + b²)     a = eye - lowest terrain, b = highest - lowest
```

the tangent distance from the eye plus the farthest a peak still shows above
the horizon (R = 6360 km, the atmosphere's ground radius; a test pins the
two together).

The far field is drawn on that sphere: every vertex is lowered by
`R - sqrt(R² - d²)` (written `d² / (R + sqrt(R² - d²))`, which does not
cancel in float), with d the horizontal distance from the eye, faded in
between 1 and 4 km. The same function runs in the vertex stage and in the
selection's node boxes, so culling and morphing see the drawn surface.

**Physics is not curved.** Near tiles inside 1 km of the eye are flat, like
the physics and nav meshes built from them. Beyond 1 km the drawn surface
sinks below the physics surface: 0.5 m at 3 km, 1.3 m at 4 km. That is the
streamed window's outer ring (a 2 km tile × radius 2), where nothing physical
is in view at a scale that shows it. Objects standing on far terrain
(instances, impostors) are not lowered yet (ROADMAP R27.2.4).

## Precision

Positions are **camera-relative**: node corners are integer lattice indices
relative to a per-frame tile-aligned origin, the CPU forms the view-projection
with the camera folded in (in double, `TerrainCdlod::relative`), and vertices
are computed relative to the eye. At 190 km the lattice offset is about 10⁵
units, so a float position is good to about 1.5 cm.

Depth stays the engine's standard Z (D32F, `view_clip.hpp`): the far plane
follows the horizon (clamped to 200 km) and the near plane is far / 50000,
clamped to [0.1, 2] m. A streamed world therefore has a 2 m near plane, from
altitude and on the ground alike (the peak term alone is about 160 km for
2 km of relief), and depth resolution at distance z is about z² · 2⁻²⁴ / near (300 m at
100 km). Back-face culling hides most of what that could fight over. Reversed
Z with an infinite far plane (R27.2.3) removes both limits.

## Device requirements

The height-page array needs `shaderSampledImageArrayNonUniformIndexing`
(Vulkan 1.2 core feature). Every desktop driver has it: NVIDIA, AMD, Intel,
Mesa (incl. lavapipe) and MoltenVK (the CI macOS job runs the GPU tests on
its paravirtual device; a run on M-series hardware is still to be
reported). Without it the terrain pass reports an error and no terrain is
drawn. A uniform-index fallback (a page atlas, or one draw
per page) is ROADMAP R27.2.5.

**Metal.** Without argument buffers (tier 1, older Intel Macs, or MoltenVK
with `MVK_CONFIG_USE_METAL_ARGUMENT_BUFFERS=0`) a stage binds at most 128
textures, and set 1 alone is `max_pages = 128` sampled images: with the tile
material textures of set 0 (#150) the terrain fragment stage exceeds it. Apple
silicon has tier-2 argument buffers, which MoltenVK uses for this feature.
A native Metal backend (P2/P5) will use argument buffers too, or the page
atlas from R27.2.5.

## Cost

Per pixel, the fragment normal differences each source once with the blend
weights held over the stencil: 4 bilinear samples × 4 texel loads = 16 loads
per source. The far blend starts at the finest level that fully covers the
point (the coarser ones would be overwritten by a lerp of 1, so they are not
sampled), so a pixel reads 16 loads inside a tile or one far level, 32 in a
far-level blend band, and at most 48 where the near window blends into a
far-level band (summing every covering level instead would be up to 80). The composite itself
(vertex stage) is the same per vertex, twice (before and after the morph). A
normal / derivative page per height page (two-channel, built with the bounds)
would cut the fragment cost to one bilinear sample per source; that is
ROADMAP R27.2.6, waiting on a discrete-GPU measurement.

## Physics, nav, grass

Unchanged: they read the near tiles only, flat (see above). Far pages are
render-only.

## Tests

CPU (`tests/terrain`): deterministic selection, gap- and overlap-free cover,
crack-free morph (no T-junctions between levels or sources, many cameras,
from altitude, on a curved world), curvature drop, horizon distance, planet
radius = atmosphere ground radius, far-field placement and streaming window
updates. GPU (`tests/render/terrain_cdlod_gpu_test.cpp`): GPU selection
equals the CPU reference (camera and shadow views); the shared vertex
function on the GPU equals the CPU `cdlod_vertex` (lattice within 1e-3
units, height within 1e-3 m, far field and full curvature, eye 4.7 km from
the near window) and shared edges coincide; replaced pages keep drawing
until rebuilt and are then released. CI screenshot: `horizon`.
