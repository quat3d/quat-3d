# Far-field terrain LOD (R27.2) — design

Status: in progress on `feat/r26-2-terrain-cdlod`. Scope of record: ROADMAP R27.2.

## Goal

Draw the terrain to a 30+ km horizon with stable near detail, replacing the
per-tile chunked geomipmaps (`TerrainPass::collect_chunks`, CPU LOD + skirts)
with Continuous Distance-Dependent LOD:

> F. Strugar, "Continuous Distance-Dependent Level of Detail for Rendering
> Heightmaps", *Journal of Graphics, GPU, and Game Tools* 14(4), 2009.

## Height field: one continuous function over a page pyramid

All terrain heights come from **height pages**, bound together as one
sampled-image array (`descriptor indexing`, non-uniform index):

- **near pages** — the streamed tiles (`TerrainStreamer`, full resolution, the
  same images physics, nav, grass and edits use; an edit that replaces a tile
  image replaces its page, nothing is copied);
- **far pages** — a few camera-centred levels of a coarse far-field heightmap
  (default 8 / 32 / 128 km at 1025², snapped to their texel lattice), produced
  by a `terrain::FarFieldSource`. Until R27.1's whole-world pass lands, the
  source is `GeneratorFarField`: the existing noise generator evaluated on a
  coarse lattice (no erosion).

The rendered height is **one function H(x, z)** of world position, evaluated
identically by every node, every pass and the CPU reference
(`terrain::HeightComposite`):

```
F(p) = far levels blended coarse -> fine, each faded out near its footprint edge
w(p) = min over the 3x3 tiles around p of max(presence_t, ramp(dist(p, tile_t)))
H(p) = lerp(F(p), N(p), w(p))        N = the near tile containing p
```

`presence_t` fades a tile in after it streams in (and out before it is
dropped), so near detail never pops; the spatial ramp blends the loaded window
into the far field over a band inside the window's outer tiles. Because H does
not depend on which node draws a point, CDLOD's morph invariant (a level-l
vertex at morph 1 lies on the level-(l+1) grid) makes the surface crack-free
across levels **and** across sources, without skirts or stitching.

## Quadtree selection (GPU, compute)

A world-aligned implicit quadtree: leaf nodes are 32x32 quads at the near
tile's texel spacing; tiles are nodes at level T; far-field roots are larger
nodes around the camera. Strugar's `LODSelect` runs breadth-first in one
compute dispatch (`terrain_lod_select.slang`): node boxes come from per-page
min/max pyramids (built in compute when a page arrives), LOD by 3D distance
against per-level ranges, frustum culling, and Hi-Z occlusion against the
previous frame's pyramid where R12 provides it. Selected nodes (and Strugar's
partially-subdivided quadrants) are emitted as 16x16-quad **patches** into
per-bucket instance ranges and indirect draw commands: one bucket per loaded
tile (so the tile's material descriptors — paint, attributes — keep working)
plus one far bucket. Every bucket draws the same instanced patch mesh with
`vkCmdDrawIndexedIndirect`.

`terrain::CdlodSettings` / `select_nodes()` is the deterministic CPU reference
the GPU selection is tested against.

## Vertex stage, shared by every pass

`lib/terrain_cdlod.slang`: patch instance -> grid vertex -> H at the grid
point -> 3D distance -> morph factor -> morphed xz -> H again. The GBuffer
(`terrain.slang`, with velocity), the shadow cascades (`terrain_shadow.slang`,
same selection run against the caster volume, same camera LOD) and any depth
pass import it, so all of them draw identical geometry.

## Precision

Positions are **camera-relative**: node corners are integer leaf-quad indices,
the CPU folds the camera position into a small per-frame offset, and the view
matrix the terrain uses has no translation. Depth stays the engine's standard
Z (D32F, `view_clip.hpp`); the far plane covers the far field.

## Physics, nav, grass

Unchanged: they read near tiles only. Far pages are render-only.

## Tests

CPU: deterministic selection, morph continuity (no T-junctions between
levels or sources, sampled over many cameras incl. altitude), far-field ring
placement / streaming window updates. GPU (shared fixture): GPU selection
equals the CPU reference; H on the GPU matches `HeightComposite`.
