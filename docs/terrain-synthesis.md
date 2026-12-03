# Vista terrain synthesis (ROADMAP R27.1)

How the `vista` terrain synthesis mode builds a kilometre-scale, eroded
mountain range that stays continuous across streamed tiles. The `classic`
mode (R10.2 / R14: FBM + domain warp + per-tile grid erosion) is unchanged
and stays the default, so existing scenes render as before. Select vista
with `"synthesis": "vista"` on the `terrain` component (scene files,
`terrain.set`, MCP `terrain_set`); `assets/scenes/vista.json` is the
showcase (`QUAT_DEMO=vista`, CI rows `vista` and `vista-valley`).

## Pipeline

```
 world pass (coarse, once per world)        per tile (fine, streamed)
 ─────────────────────────────────         ─────────────────────────────────────────
 continental noise + uplift belts           world height + gradient (cubic B-spline)
        │                                          │
 stream-power erosion + uplift              ridged multifractal + domain warp,
 over MFD routing (Jacobi sweeps)           derivative-damped, amplitude from the
        │                                   world's uplift / ridge masks
 normalise, smooth, drainage + ridge               │
        │                                   gully filter (downslope gullies)
        └──────────► WorldMap ──────────►          │  = the pre-erosion field, a pure
                                                   │    function of world coordinates
                                            erosion blocks centred on tile corners:
                                            virtual-pipe hydraulic + thermal talus
                                                   │
                                            tile = partition-of-unity blend of its
                                            4 corner blocks; field maps
```

### World pass — `terrain::WorldMap` (`world_map.hpp`)

A square of `world_size` metres (32–64 km) at `world_resolution` texels,
centred on tile (0, 0). Noise gives a domain-warped continental shape and
ridged uplift belts (long, branching ranges); low continent is the base
level (an outlet, like Cordonnier et al.'s sea mask) so ranges drain into
nearby lowlands. Then `stream_power_steps` steps of

    dh/dt = U − K A^½ S + D ∇²h

- **Model.** Stream power with uplift (Cordonnier et al. 2016), using the
  implicit receiver update of Braun & Willett 2013, written as Jacobi sweeps
  the way Schott et al. 2023 run it on the GPU. Each step does three things:
  - **Routing:** multiple-flow-direction weights, slope² (Freeman 1991;
    Holmgren 1994). D8 draws straight, axis-aligned combs.
  - **Drainage:** two accumulation sweeps.
  - **Heights:** the implicit update against the receivers' previous
    heights.
- **Depressions** fill to their spill point, which leaves flat alluvial
  floors.
- **Finishing:** the result is normalised to `relief`, lightly smoothed
  (binomial filter; it removes one-texel grid channels), and given a
  normalised log-drainage mask and a ridge mask.
- **Where it runs:** on the CPU (`world_map.cpp`), once per world, on a
  worker thread. `terrain::world_map_for` caches it, and GPU tiles
  (`TerrainVistaSynth` uploads the map) and CPU tiles (physics, fallbacks)
  all take that one map. See "Determinism" below for why it is not on the
  GPU.
- **Budget.** The cost is `world_resolution² × stream_power_steps`, capped at
  1025² × 1000 (`max_world_texel_steps`). The codec and `terrain.set`
  reject more, naming both fields and the largest step count that fits. The
  footprint (`terrain_footprint`) counts the map (CPU + GPU) and the solve's
  working state.
- **Cost.** On 4 CPU cores: 513² × 1000 steps (the `vista` scene) takes
  3.7 s, and 1025² × 1000 (the cap) takes 13.7 s. Each step computes the
  routing weights once and reuses them for the drainage sweeps and the
  height update.

### Tile refinement — `vista_synth.cpp` / `lib/terrain_vista_common.slang`

- **World sample.** A cubic B-spline gives the height, its analytic gradient
  and the drainage; uplift and ridge are bilinear. The B-spline is C2;
  Catmull-Rom's curvature jumps shade as bands at 5–10× magnification.
- **Ridged multifractal detail.** Musgrave's, on the domain-warped noise
  position:
  - The 3 coarse octaves are sharpened by `ridge_sharpness` (arêtes).
  - Every octave is damped by the slope accumulated so far: the world's,
    plus the smooth noise's (Quilez's derivative FBM). Ridges stay sharp and
    slopes and valley floors stay smooth. The damping must accumulate the
    smooth noise's gradient, not the ridge's: the ridge derivative flips at
    every crest and would crease the surface along every crest of every
    octave.
  - Amplitude is `detail × relief` × an envelope from altitude, uplift and
    ridge masks, so valley floors stay quiet.
- **Gully filter.** Clay John's eroded-terrain noise, as refined by R. S.
  Johansen 2025:
  - Per octave, jittered cell points carry a cosine whose crests run down
    the local slope.
  - Points are blended with a kernel of one wavelength's radius. Larger
    reaches past the 3×3 cell search and cuts off at cell lines.
  - Each octave's gradient steers the next, so fine gullies branch off
    coarse ones.
  - Strength follows the slope.

### Erosion blocks — `vista_block_layout` (`vista_synth.hpp`)

Grid erosion is not local, so a tile eroded on its own disagrees with its
neighbour at the shared edge. Blending back to the un-eroded field over a
border band does not hide it: thermal relaxation moves hundreds of metres,
and the band shows as a 400 m crease (`VistaTile.NoCliffAcrossTheSeam`).

So tiles erode in shared **blocks** instead:

- **Layout.** Squares centred on the tile **corners**, `resolution +
  2 (overlap + margin)` texels on a side, where overlap = (res − 1) / 8 and
  margin = overlap / 2.
- **Erosion.** Each block erodes with the existing virtual-pipe hydraulic
  model (Mei, Decaudin & Hu 2007; Šťava et al. 2008), plus thermal talus and
  the multigrid talus relaxation (R10.2 / #69).
- **Blend.** A tile texel is the blend of its 4 corner blocks, weighted by
  s(a) and 1 − s(a) per axis (smoothstep). This is a C1 partition of unity,
  changing over the middle quarter of the tile and reaching zero `margin`
  texels inside each block's border, where a finite domain's boundary
  effects are.

Every block is a pure function of world coordinates and is shared by the 4
tiles around its centre. So:

- along a tile edge only that edge's 2 blocks contribute, and neighbours get
  the same bits;
- nothing fades back to un-eroded ground, and channels run across tile
  borders;
- a streamed n×n window erodes (n + 1)² blocks, each once (CPU and GPU block
  caches).

This is the fine level of a coarse-to-fine scheme: the world pass carries
the long rivers, and the blocks add the local channels.

## Maps — `terrain_fields.hpp`

One RGBA16 UNORM texel per height texel: flow / moisture, deposition, wear
and signed curvature, with the scales in the header. They exist as a GPU
image beside the height image (`TerrainPass::tile_fields(coord)`, for R27.3
materials and R27.6 vegetation) and as a CPU copy (`Heightmap::fields`).
Because they come from shared blocks and world functions, they agree across
tile edges too.

## Determinism and accuracy

- **Thread count.** The CPU generator is the reference: physics height
  fields, seams and tests. Every grid pass is a Jacobi update over rows, so
  1 thread and N threads give the same bits (`*OneThreadAndManyThreads*`
  tests). `terrain::set_generator_threads` pins the count.
- **The world: one CPU solve, identical everywhere.** Each world (seed and
  parameters) is solved once, by `world_map.cpp`, and every tile of it, GPU
  or CPU, samples that same map object. No tile builds a private world,
  so a GPU tile and a CPU tile meet at a seam on the same world. A GPU
  stream-power pass was tried and dropped: hundreds of iterated steps let
  one routing tie, resolved differently after a last-bit difference in GPU
  sqrt or division, grow into a different valley (mean 1.4 m, p99 22 m,
  max 90 m on 2600 m of relief, lavapipe vs CPU). That made the world
  per-device, and a CPU fallback tile that built its own world before the
  GPU one arrived would not match its GPU neighbour.

  The solve is also the same bits on every platform:
  - It uses only correctly rounded IEEE operations: + − × ÷ √, min/max and
    frexp. Its log2 is a series built from those, because `std::log2`
    differs between C libraries.
  - It uses an integer hash for the routing jitter.
  - `world_map.cpp` builds without FMA contraction (`-ffp-contract=off`,
    `/fp:precise`).
  - Every sweep reads only the previous state, so the thread count does not
    matter.

  `WorldMapTest.GoldenBitsMatchOnEveryPlatform` pins the bits on the Linux,
  macOS and Windows CI.
- **Tiles: GPU vs CPU.** The GPU mirrors the CPU arithmetic, with every
  constant computed once on the CPU (`VistaShape`, the grid-erosion step).
  The refinement (`vista_height`) gives the same bits on both. GPUs don't
  round sin, cos, pow, sqrt or division correctly, and Vulkan allows sin and
  cos an absolute error of 2⁻¹¹. With them an NVIDIA L4 was 2.2 cm off the
  CPU and lavapipe 0.6 mm (#392). So `src/terrain/det_float.cpp` and its
  mirror `lib/det_float.slang` build those from + − ×, floor and bit casts
  only:
  - sin and cos: Cody–Waite reduction, then Cephes minimax kernels;
  - pow: Cephes logf / expf;
  - reciprocal and inverse square root: a bit-pattern seed plus fixed
    Newton steps.

  Both sides compile without contraction (`-ffp-contract=off`;
  `ShaderLoadOptions::strict_float`). On MoltenVK, NoContraction alone isn't
  enough: a shader is compiled with Metal fast math unless it declares
  `SignedZeroInfNanPreserve`, and with fast math the tiles were up to 170 m
  off. So strict-float shaders also declare that execution mode where the
  device offers it (`spirv_strict_float.hpp`), and CI's macOS job gates on
  these tests. They also declare `RoundingModeRTE` and `DenormPreserve` for
  32-bit floats where offered, pinning what Vulkan otherwise leaves to the
  implementation; the CPU side asserts `FLT_EVAL_METHOD == 0`.
  A driver may still ignore them (MoltenVK with `MVK_CONFIG_FAST_MATH_ENABLED=1`,
  or one without `shaderSignedZeroInfNanPreserveFloat32`), so `GpuTileSource`
  checks at run time too: the first vista request also synthesises one
  un-eroded base tile on the GPU and on a CPU worker, holding vista results
  until the two compare bit for bit. If they differ, the held and in-flight
  tiles are regenerated on the CPU and vista generates on the CPU for the
  rest of the session, logged once (`GpuTerrainVistaGuard`). The verdict
  holds for the shape it probed: a request with another shape (any input
  of `vista_shape` or of its world, e.g. gullies switched on) is probed
  again before its tiles are used. CI's macOS
  runner (MoltenVK 1.4.2 on a paravirtual Metal device) is such a device
  today: its base tile is up to 170 m off, which no rounding difference
  explains (#448), so vista runs on the CPU there. The macOS gate asserts the
  contract (exact GPU tiles, or CPU tiles through the guard); the tests that
  drive `TerrainVistaSynth` past the guard measure and skip on MoltenVK only.
  `GpuDetFloat.MatchesTheCpuBitForBit` compares `det_float.slang` with
  `det_float.cpp` on 65 536 inputs, with a one-ULP negative control.
  `GpuVistaProbe` does the same for the refinement's two stages, the ridged
  detail (`vista_detail`, height and gradient) and the gully filter
  (`vista_gullies`), each on synthetic inputs: the tile tests see only the
  height, which without gullies never depends on the detail's gradient
  (#448). On MoltenVK the detail was exact and the gully filter was not:
  Metal dropped the z lane of a gully point's float2 arithmetic (off by
  about its cell index times the wavelength) in some kernels and not in
  others, with the same MSL expression. The filter is now written in
  scalar lanes on both sides, the same operations per lane, so the bits did
  not change; `GpuVistaProbe` also keeps the former float2 form, alone in
  its kernel, as the reproduction. The same functions also make CPU
  vista tiles identical across platforms, where libm's sin, cos and pow are
  not. `GpuTerrainVista` asserts, on 2600 m of relief:

  | Compared | Asserted | Measured on lavapipe |
  |---|---|---|
  | World | the same map object, the same bits as `build_world_map` | identical |
  | Pre-erosion field | bit for bit | identical (and on the NVIDIA L4) |
  | Eroded tile | mean < 1 mm, max < 5 cm | mean < 0.1 mm, max 1 mm |
  | Seam between a GPU tile and a CPU tile | max < 5 cm | max 0.5 mm |

  Erosion (`terrain_synth.slang`) still uses the built-ins, and its
  erode-versus-deposit branch can flip on a last bit. The 5 cm bound leaves
  room for devices less exact than lavapipe.
- **Seams and slicing.** GPU tiles share bit-identical edges, heights and
  fields alike. Frame-sliced and unsliced runs give the same bits.

## Cost and streaming

- **Scheduling.** The world solve runs on a worker thread; blocks and
  compositions are render-graph compute, sliced across frames by
  `TerrainVistaSynth`'s texel budget (16 × 1025² texel-steps a frame by
  default), so streaming never stalls a frame.
- **Lavapipe** (4 CPU cores): a 257² tile with a 129² world (150 steps, CPU)
  and 4 blocks of 353² at 100 erosion steps takes 1.5 s.
- **Discrete GPUs (estimate).** Simple bandwidth-bound kernels at roughly
  100× lavapipe's throughput put the showcase window (16 blocks of 705² ×
  120 steps) at well under a second of GPU time, spread over the frames the
  budget allows, after the world's 3.7 s on worker threads.
