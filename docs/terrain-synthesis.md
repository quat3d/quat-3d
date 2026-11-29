# Vista terrain synthesis (ROADMAP R26.1)

How the `vista` terrain synthesis mode builds a kilometre-scale, eroded
mountain range that stays continuous across streamed tiles. The `classic`
mode (R10.2 / R14: FBM + domain warp + per-tile grid erosion) is unchanged
and stays the default, so existing scenes render as before.

## Pipeline

```
 world pass (once per world seed, coarse)          per tile (fine, streamed)
 ───────────────────────────────────────          ─────────────────────────────────────────
 continental shape + uplift mask (noise)          world height + gradient (bicubic sample)
        │                                                 │
 stream-power erosion + uplift                    ridged multifractal + domain warp,
 (Braun & Willett 2013 implicit update,           derivative-damped (IQ), amplitude from the
  Jacobi-parallel as Schott et al. 2023;          world uplift / ridge masks
  Cordonnier et al. 2016 uplift model)                    │
        │                                         gully erosion filter (Clay John;
 drainage area, ridge mask                        R. S. Johansen 2025): downslope-aligned
        │                                         gullies from the analytic gradient
        └──────────► WorldMap ──────────────►             │
                                                  hydraulic erosion, virtual pipes (Mei,
                                                  Decaudin & Hu 2007; Šťava et al. 2008)
                                                  + thermal talus, on the tile plus a halo
                                                          │
                                                  crop, seam band, maps (flow, deposition,
                                                  wear, curvature)
```

* **World pass.** `terrain::WorldMap` covers `world_size` metres (32–64
  km) at `world_resolution` texels (513 by default: ~94 m at 48 km),
  centred on tile (0, 0). Its noise shapes continents and an uplift mask;
  stream-power erosion with uplift (`dh/dt = U − K A^m |∇h|`) then carves a
  dendritic drainage network and sharp ridge lines between basins. Every
  update reads only the previous state (receivers, drainage accumulation
  and heights are Jacobi sweeps), so the result does not depend on the
  thread count, and the GPU runs the same sweeps. Large features (ranges,
  main valleys) come from here, so they continue across every tile.
* **Tile refinement.** A tile samples the world height and its analytic
  gradient, then adds ridged multifractal detail (Musgrave) whose octaves
  are damped by the accumulated slope (IQ's derivative FBM: ridges sharp,
  valleys smooth) and scaled by the uplift mask, so valley floors stay
  smooth while ranges reach `relief` (up to ~3 km). The gully filter then
  cuts downslope-aligned gullies whose strength follows the slope.
* **Tile erosion with a halo.** Hydraulic + thermal erosion runs on the
  tile plus a halo of `(resolution − 1) / 8` texels on each side, generated
  from the same deterministic field, so channels near the border see the
  terrain beyond it and continue into the neighbour. After the crop, a
  narrow border band blends back to the pre-erosion field, which is a pure
  function of world coordinates: neighbouring tiles share bit-identical
  edges. The coarse level (world stream power) carries the long channels;
  the tile level adds the fine ones, so this band only hides small
  differences between the neighbours' halo simulations.

## Determinism

The CPU generator is the reference (physics height fields, seams, tests).
Every grid pass is a Jacobi update over rows, so 1 thread and N threads give
the same bits. The GPU passes mirror the CPU arithmetic; they agree within
the tolerance stated in `generator.hpp` (transcendentals such as `pow` are
not correctly rounded on GPUs). Tiles from one backend share bit-identical
edges.

## Maps (consumed by R26.3 materials and R26.6 vegetation)

Defined in `include/engine/terrain/terrain_fields.hpp`: one RGBA16 UNORM
texel per height texel, as a GPU image next to the height image and as a
CPU copy on the `Heightmap`.
