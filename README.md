# quat-3d

[![CI](https://github.com/quat3d/quat-3d/actions/workflows/ci.yml/badge.svg)](https://github.com/quat3d/quat-3d/actions/workflows/ci.yml)

quat-3d is a game engine and editor written in modern C++ (C++23). It renders
with Vulkan, loads standard glTF 2.0 models, simulates physics with Jolt, and
ships with an editor for building scenes. The long-term goal is an engine you
can ship real games with — including on Steam — and that AI assistants can
drive directly to build and debug worlds from a prompt.

> **Project status:** v0.4.0 is the latest release. The core engine
> (rendering, animation, physics, terrain, NPCs, basic multiplayer, audio,
> Lua scripting, editor) works on Linux, Windows and macOS, AI assistants can
> drive it over the Model Context Protocol, and games made with it can be
> packaged. v0.4.0 adds diffuse global illumination, an FFT ocean with floating hulls, decals, wind-bent foliage and biome placement, parallax relief, RTS building blocks and a much larger MCP. See [Roadmap](#roadmap) and [`docs/STATUS.md`](docs/STATUS.md)
> for what is in progress right now.

## Screenshots

Real engine output, rendered headless on a software Vulkan driver (lavapipe) by
the CI screenshot pipeline. Every CI scene is also checked against its look
target (`tests/looks/`: exposure, colours, named regions and a FLIP budget
against a blessed reference), so a drifting look fails CI.

![mountain forest](docs/screenshots/mountain-forest.png)

*Mountain forest (`QUAT_DEMO=mountain`): GPU-synthesised, eroded terrain,
~10k GPU-instanced trees, rocks and bushes scattered by slope and height
(procedurally generated models), GPU grass, golden-hour sun.*

| Showcase (PBR materials, glass) | Terrain (GPU synthesis + GPU grass) | Physics |
|---|---|---|
| ![showcase](docs/screenshots/showcase.png) | ![terrain](docs/screenshots/terrain.png) | ![physics](docs/screenshots/physics.png) |

The editor (dark theme; a light theme is one click away in View > Theme):

![editor](docs/screenshots/editor/after-inspector.png)

## What it can do today

**Rendering**
- Deferred physically based shading with clustered point lights (GPU light
  culling into view-space froxels, up to 4096 lights per frame)
- Sun shadows from four cascades fitted on the GPU to what the camera sees,
  stable under camera motion, with soft PCF / PCSS edges and screen-space
  contact shadows for small detail; meshes, instanced objects and terrain cast
- Ambient occlusion (GTAO) with bent normals that also darkens reflections in
  crevices; every shadow / AO setting is tunable in the editor's Renderer panel
- Glass and transparency (refraction, absorption, IOR), clearcoat car paint;
  glass and see-through materials cast soft, coloured shadows instead of
  black ones
- Alpha-cut materials (glTF `MASK`: leaves, grass cards, fences) cut holes in
  the surface and in its shadow, and keep their shape at a distance
  (coverage-preserving mipmaps); double-sided leaves are lit on both sides
- Parallax occlusion mapping: a material with a height map (brick walls,
  cobblestones) draws real-looking relief: recessed parts are hidden behind
  the raised ones, shade themselves toward the sun, and meet other objects,
  shadows and motion blur at their apparent depth. Authored in the glTF
  material's `extras` (`quat_parallax`) and tuned per object
  (`height_scale`, `height_reference`) in the scene file, the editor or MCP;
  the `parallax.enabled` render setting turns it off everywhere (low-end GPUs,
  A/B comparisons)
- Physically based sky with a moving sun and volumetric clouds (Horizon Zero
  Dawn-style: cumulus, stratocumulus, stratus and cirrus driven by the
  weather, lit by the sun and the moon, rendered at quarter resolution and
  accumulated over frames), aerial perspective that layers distant ranges
  into blue haze from any camera altitude (also on glass, smoke and other
  transparents), an adjustable atmosphere (air and haze density, scale
  heights; the `atmosphere` render settings), and volumetric fog: height fog
  and fog volumes lit by the sun, its shadows and local lights — see
  [`docs/volumetrics.md`](docs/volumetrics.md)
- Deferred decals: paint, cracks, stains, grates and moss projected onto
  any opaque surface inside a box and written into the GBuffer before
  lighting (albedo, normal, roughness, metallic and emissive light per
  channel, with angle and distance fades and a sort order), culled and binned
  per screen tile on the GPU; a material's `decal_receiver` field (or the
  material flag `no_decals`) keeps decals off characters and foliage; placed from scene files, the editor, Lua (`decals`) and MCP
  (`decal_place` / `decal_edit` / `decal_remove` / `decal_query`)
- Weather: wind, cloud cover, rain or snow, wet ground and snow cover, set
  in the editor's Renderer panel, saved with the scene, and scriptable over
  MCP. Wet surfaces darken and turn glossy, with puddles on flat ground (on
  terrain they collect in hollows and drainage lines, and grass gives way to
  them) that mirror the bank, the trees and the hills around them through
  the screen-space reflections; snow settles on upward-facing surfaces and lowers the terrain's snowline; the
  clouds cast moving shadows (a cloud shadow map computed on the GPU). With
  accumulation on, rain soaks the ground, snow settles in the cold and melts
  in the warm, and the ground slowly dries.
- Time of day from real astronomy: a world clock (date, time, latitude /
  longitude, speed) puts the Sun where it really is — sunrise in the
  north-east at midsummer, polar day, the equation of time — and tracks the
  Moon's position and phase (Meeus' algorithms, tested against the USNO
  almanac to within half a minute). Edit it in the editor's Time of Day section or
  over MCP (`time_set`) or from Lua (`time.set_clock`)
- A starry night sky: the Yale Bright Star Catalogue's 9000 stars in their
  real positions for the clock's date and place, with true colours,
  brightness and twinkling, dimmed by air mass and clouds; the ground below
  the horizon is lit by the sun, moon and sky. Auto exposure follows the
  light from a moonless night to noon in physical units, so stars fade out
  at dawn on their own (the Moon disc, Milky Way and airglow are next:
  ROADMAP R22.2)
- Image-based lighting that keeps up with the sky in real time
- HDRI environments: light and backdrop a scene with a Radiance `.hdr`
  panorama (rotation, intensity). Its sun becomes a shadow-casting sun light,
  taking over from the world clock's sun while it is on.
- Energy-conserving specular: rough metals keep their brightness
  (multiple-scattering GGX), and normal-mapped surfaces stop reflecting the
  sky below their horizon
- Screen-space reflections traced through the depth pyramid, accumulated over
  frames, falling back to the environment where they miss
- Global illumination (tier 0, runs on every GPU including Macs): a probe
  volume that follows the camera, traced through a voxel copy of the scene in
  compute, bounces sunlight and sky light — colour bleeding, darker interiors.
  Glass, water, rain, fog and lit particles take the same indirect light, so
  fog in a closed room is lit by the room and not by the sky outside. The
  probes around glass, water and precipitation stay on even in open air; the
  ocean's surface and the rain volume are large, so over open water or in rain
  most probes trace rays (a ray cost, not a visual one), and at most 128
  blended boxes are kept, the nearest the camera first.
  The probe spacing is picked from the room's free height (0.5 to 1.5 m, a 4 m room
  gets 0.75 m) unless a scene sets `gi.probe_spacing_m`; the pick is held to 6400
  probes per cascade (about 0.6 million rays a frame at the defaults, 3x the 1.5 m
  lattice), so a closet that wants 0.5 m gets 0.75 m. `render.gi.status` shows the
  pick, what limited it and its cost.
  `gi.quality` picks a preset for slower machines: `low`, `medium`, `high` (the
  defaults) or `apple` (about a tenth of high's rays per frame, aimed at Apple
  silicon laptops); `render.gi.presets` / MCP `render_gi_presets` list them.
  Off by default; turn it on with the `gi` render settings group
- Temporal anti-aliasing and upscaling (TAAU) with per-object motion vectors for
  moving, skinned, instanced and wind-animated geometry; render scale modes
  (auto, native, quality, balanced, performance), set like every other render
  setting from the Renderer panel, `render.settings.*` / MCP or a scene file.
  The default `auto` renders at the quality scale (2/3 per axis) on high
  pixel density windows (Retina, scaled Wayland) and natively elsewhere,
  including Windows at any display scaling
- HiDPI: the window gets every physical pixel on Retina Macs and scaled
  Wayland / Windows displays; the scene, the editor viewport and the UI render
  at the framebuffer's pixel size (the viewport's stats overlay shows the
  render and output resolutions). Moving the window to another display
  (another density, a DisplayLink screen, a lost Metal surface) rebuilds the
  surface and swapchain; the log's `[rhi]` lines name the display and scale
- Cinematic camera and post: a physical lens on every camera (aperture,
  shutter, ISO, focal length, focus distance) driving exposure (EV100),
  bokeh depth of field and motion blur (both off by default); Khronos PBR Neutral
  (the default), ACES and AgX tonemapping; colour grading (white balance, contrast,
  lift / gamma / gain) with `.cube` look LUTs; lens vignetting, film grain
  and chromatic aberration
- Bloom and auto-exposure
- Automatic instancing: objects sharing a mesh and material (trees, rocks,
  crates) are drawn together in one instanced draw, culled per instance on
  the GPU for the camera and for each shadow cascade (tiny casters skip the
  coarse far cascades; a per-model shadow distance stops far foliage casting)
- Mesh levels of detail: models cooked with `quat-cook --lods` switch to
  coarser levels as they shrink on screen (shadow casters by the texels they
  cover), on the GPU, with a hysteresis band so nothing flickers between two
  levels and a dithered crossfade instead of a pop; tunable live
  (`lod.*`, `shadows.lod_bias`, per model `instanced_mesh.lod_bias`)
- Import settings per asset: each asset's `.meta` holds overrides of per-kind
  defaults (a model's `scale`, `up_axis`, `lods`, `simplify`; a texture's
  `color_space`, `max_size`; ...), read by `quat-cook --project` and
  `quat-pack`, changed with `asset.set_import` (remote, MCP `asset_set_import`,
  Lua `assets.set_import`); `quat-cook --check --project <dir>` reports cooks
  gone stale
- GPU particles for sparks, fire, smoke and dust: simulated in compute
  shaders (collisions with what the camera sees), soft edges, flipbook
  animation, lit by the sun and point lights, order-independent transparency
  for smoke; emitters are plain components, so AI tools can author them
- GPU-compressed textures: KTX2 / Basis Universal textures (glTF
  `KHR_texture_basisu` or loose `.ktx2`) are transcoded at load to BC7 / BC5 /
  BC4 on desktop GPUs, ASTC on Apple GPUs, or plain RGBA8 elsewhere
- Compressed meshes: glTF `EXT_meshopt_compression` and `KHR_mesh_quantization`

**Animation**
- Skeletal animation from glTF files, skinned on the GPU, for any joint
  hierarchy (scaled or rotated armatures, several root joints, nodes between
  joints) as the glTF spec defines it
- Node animation: one animator per model plays its clips on skins, rigid
  parts and animated nodes alike, so props parented under a bone follow it;
  LINEAR, STEP and CUBICSPLINE keys
- Morph targets (blend shapes): faces, wing folds and other shape keys are
  blended on the GPU before skinning, from clips' weights channels or set by
  hand (`morph_weights` in the editor, Lua, the remote API and MCP)
- Blending between clips, additive layers, and a state machine
- Inertialized transitions (Gears of War style): switching clips evaluates
  only the new clip while the old pose's offset decays smoothly; crossfades
  remain available
- Foot IK: feet plant on uneven ground and slopes (physics raycasts or the
  terrain height) with the pelvis lowered to the lower foot
- Clips are compressed on load with ACL (the codec Unreal uses), within
  0.1 mm of the source animation

**World**
- Layered terrain material: up to eight photo-scanned CC0 PBR layers
  (grass, dirt, rock, cliff, forest floor, sand, snow) placed by slope,
  altitude, curvature, water flow and painted weights, height-blended, with
  triplanar cliffs, hex-tiled stochastic texturing and distance colour;
  presets `temperate_meadow` (default), `alpine`, `desert`, `forest_floor`.
  Fetch the textures with `python3 scripts/fetch-polyhaven.py
  assets/terrain/layers.json --cook-with build/release/quat-cook`. A layer
  can also use the game's own textures: a folder of PBR maps under `assets/`,
  cooked with `quat-cook --terrain-set <folder>` (docs/DEVELOPMENT.md).
- Foliage: hashed alpha testing on coverage-preserving mips, resolved by TAA
  (no single-pixel leaf speckle), with matching shadow coverage. Trees and
  bushes bend and sway in the weather's wind (the same in shadows and motion
  vectors; branch motion and leaf flutter exist but ship off, render setting
  `foliage.detail_scale`, until per-card phases land, #584), and a two-sided foliage
  shading model lets backlit leaves glow, whole crowns included (the sun
  crosses a crown dimmed by its thickness). Set per material in glTF extras
  (`quat_foliage`), tunable from the editor, Lua scenes and MCP.
- Procedural terrain: seeded generation with erosion, level of detail, and
  seamless streaming for kilometre-scale worlds; tiles (noise + hydraulic /
  thermal erosion, with steep faces relaxed to the talus angle by a multigrid
  solver) are synthesised on the GPU in milliseconds, with the deterministic
  CPU generator as fallback and reference; one memory budget bounds the
  resolution x streaming radius of a world;
  CDLOD rendering (GPU quadtree selection, distance morphing, one instanced
  patch mesh drawn indirectly) with a far field of coarse levels that takes
  streamed worlds out to the geometric horizon on a curved planet (hundreds
  of kilometres from altitude)
- Terrain edit layers: an ordered list of stamps (circle, capsule along a
  curve, polygon; flatten to a height or plane, raise, lower, smooth, paint
  dirt / gravel / soil and a grass mask) applied per tile on the CPU or the
  GPU; an edit recomputes only the regions it touches and refreshes the
  terrain, Jolt height fields, scatters, grass and the navmesh
  ([docs/terrain-edits.md](docs/terrain-edits.md))
- Vista terrain (`"synthesis": "vista"`): mountain ranges with up to ~3 km of
  relief, built from a whole-world stream-power erosion pass (dendritic
  valleys, sharp divides), refined per tile with derivative-damped ridged
  noise and a gully filter, then eroded on the GPU in blocks shared between
  neighbouring tiles so channels cross tile borders; exports flow,
  deposition, wear and curvature maps for materials and vegetation
  ([docs/terrain-synthesis.md](docs/terrain-synthesis.md))
- Dense grass generated on the GPU every frame around the camera (slope /
  height limits, distance level of detail, no popping); with weather it bends
  in a global wind field computed on the GPU: gust fronts sweep across the
  field and eddies swirl through it
- Weather you can see from a third-person camera: rain streaks, tumbling
  snowflakes and sleet falling around the camera (simulated on the GPU,
  blown by the wind), splashes and snow puffs where they land, rippling
  puddles, distant rain sheets and haze, and thunderstorms with branching
  lightning, flashes that light the scene and thunder; a rain-occlusion map
  keeps everything under roofs and trees dry; weather changes can ease in
  over time (`weather.set` with `transition_s`, Lua `weather.set`)
- An open ocean: FFT waves from a JONSWAP sea state (wind from the weather,
  fetch, depth, swell) simulated on the GPU in three cascades, with
  whitecaps, sun glitter, sky and screen-space reflections, the colour of
  the water column over what lies beneath, and light through thin crests;
  boats and crates float on it (`buoyancy` component): their hulls are
  clipped at the waves of a deterministic CPU model of the same sea and
  feel hydrostatic pressure, drag through the waves' moving water, slamming
  on water entry and added mass per triangle, and churn up foam that trails
  behind them on the GPU (`ocean.set`, `ocean.velocity`,
  `ocean.buoyancy`, Lua `ocean`, MCP `ocean_set` / `ocean_velocity` /
  `ocean_buoyancy`)
- Jolt physics: rigid bodies, character controllers that collide with each
  other, triggers, terrain collision, joints (fixed, point, hinge, slider,
  distance) with limits and motors, contact and trigger events, and gravity
  saved with the scene
- Runtime procedural geometry (`engine_geometry`): polygon offsets and
  booleans, triangulation with holes, weighted straight-skeleton roofs (hip,
  gable, shed, flat-topped), wall sweeps along paths with mitred corners,
  lofts, tapered extrusions and seeded stones, with crease normals, UVs and
  MikkTSpace tangents. Output is bit-identical on every OS, so a hash can key
  caches — see [`docs/geometry.md`](docs/geometry.md); dynamic meshes stream to the GPU in
  the background (per-frame budget, no pops), with static mesh colliders and
  generator specs saved in scene files (`QUAT_DEMO=village`)

**Audio**
- miniaudio-based mixer with music / sfx / ui / ambience buses, 3D positional
  sound with distance falloff, streamed music (wav, flac, mp3)

**Gameplay**
- Lua 5.4 gameplay scripting: per-entity scripts with start / update /
  trigger / destroy callbacks, an API for entities, components, physics,
  input (keyboard, mouse, gamepad), audio and navigation, sandboxed with
  per-call time and memory limits, hot-reloaded on save — see
  [`docs/scripting.md`](docs/scripting.md)
- Input actions: JSON action maps over keyboard, mouse and gamepad (chords,
  composites, triggers such as tap / hold / drag, dead zones, contexts),
  rebinding saved per player — see [`docs/input.md`](docs/input.md)
- Deterministic simulation core for RTS-style games (G21.0): a fixed-point
  (Q16.16) world ticking at a fixed rate (20 Hz by default) with render
  interpolation, units created and changed only through commands, a
  per-tick state hash that matches on Linux, Windows and macOS, and
  record / verified replay that reports the first diverging tick. Add a
  `sim_world` component and Play; drive it with `units.spawn` /
  `units.query` / `sim.*` from Lua, the remote API or MCP — see
  [`docs/design/rts.md`](docs/design/rts.md) and
  [`docs/remote-control.md`](docs/remote-control.md#simulation-roadmap-g210).
  The simulation reads a baked `*.rtsmap` (movement grid with size classes,
  costs and heights, sectors and portals; `rts.map.bake` / `rts.map.status`
  and the `rts_map_bake` MCP tool, with a stale check; `async` bakes
  run without blocking the frame, and the Simulation section has Bake / Check
  buttons with a progress bar)
- Orbit / strategy camera rig: springs, pitch eased with zoom, grab-the-world
  drag, zoom to the cursor, ground following, bounds — see
  [`docs/camera-rig.md`](docs/camera-rig.md)
- Third-person follow rig: shoulder and over-the-head framing, springs,
  look-ahead, sphere-cast wall collision, a Lua `on_camera` hook, and the
  game camera chosen from Lua, the editor or MCP — see
  [`docs/follow-rig.md`](docs/follow-rig.md)
- Splines and curve networks: centripetal Catmull-Rom / Bézier / polyline
  curves with per-point width, height and tags, arc-length sampling,
  rotation-minimising frames, closest point, crossings, offsets, junction
  graphs with stable ids, and freehand stroke capture (Schneider fit) —
  see [`docs/splines.md`](docs/splines.md)
- Scatter placement beyond terrain areas: along splines and curve networks
  (spacing with jitter or 1D Poisson, bands across the curve, tangent /
  frame alignment, gates skipped by spline tags), on mesh surfaces (by area,
  with a face-normal filter), inclusion / exclusion masks, and painted brush
  layers whose seeded strokes replay exactly (undo = pop a stroke); placements
  are bit-identical on every platform — see [`docs/scatter.md`](docs/scatter.md)
- Biome recipes on the terrain (`biome` component, in progress): vegetation
  placed by height, slope, aspect, an aspect-shifted tree line, the erosion
  fields and a clustering noise, recipes clearing ground for higher-priority
  ones (canopy clearance), on a world-space hashed lattice so streamed
  tiles meet without seams; preview the counts with `biome.preview` /
  the `biome_preview` MCP tool; placed on the GPU in 128 m blocks within each
  recipe's `range` of the camera under a 64 MiB instance budget, and drawn
  through the GPU-culled instanced pipeline (levels of detail, shadows) from a
  draw arena sized by the render setting `biome.arena_instances` (`biome_status`;
  they bend in the weather's wind and `render.pick` names the recipe and
  placement) — see [`docs/biome.md`](docs/biome.md)
- NPC navigation (Recast/Detour navmesh), path following, patrol routes
- Data-driven behaviour trees (JSON)
- Multiplayer foundations: client/server transport, state replication,
  client-side prediction

**Profiling**
- Built-in frame profiler: CPU and GPU time of every render pass and scene
  system (GPU timestamps per pass), with average / p95 / max over the last
  240 frames, shown in the editor's Profiler panel and queryable by AI tools
- [Tracy](https://github.com/wolfpld/tracy) integration in profiling builds:
  CPU zones on every thread, GPU zones, plots for draws, triangles and VRAM —
  see [`docs/profiling.md`](docs/profiling.md)

**Editor**
- Docked editor: viewport, hierarchy, inspector, asset browser, console,
  animation preview, behaviour-tree graph editor, physics, stats and profiler
  panels; the layout and preferences persist per project
- Dark and light themes (WCAG AA contrast), Inter + JetBrains Mono with Lucide
  icons, scaling with the display's DPI (fonts rasterised at the pixel density)
- A command palette (Ctrl+P) over every action, one shortcut table (F1), a
  toolbar with play / pause / step / stop, move / rotate / scale gizmos in
  world or local space with snapping, and a status bar with frame timing,
  selection and the AI-tool (MCP) connection
- Inspector property grid with reset-to-default, coloured X/Y/Z fields and a
  searchable Add Component list; hierarchy search, type icons, rename,
  duplicate and drag-to-re-parent
- Save and load scenes as JSON; click-to-walk and patrol authoring for NPCs
- *File → Build & Export…* (Ctrl+B) packages the open game project with
  `quat-pack`, with live progress — see
  [Make a game and ship it](#make-a-game-and-ship-it)

## Platforms

Every push to `master` and every pull request is built and tested on all
three platforms (see [`.github/workflows/ci.yml`](.github/workflows/ci.yml));
pull requests run a faster subset (CPU tests everywhere, a GPU smoke suite on
Linux) and the merge queue runs everything below before a PR lands
([what runs when](docs/DEVELOPMENT.md#what-runs-when)):

| Platform | Status | CI |
|---|---|---|
| Linux | Supported (primary development platform) | clang + libc++, CPU and GPU tests on Mesa lavapipe |
| Windows | Supported | MSVC 2022, CPU and GPU tests on Mesa lavapipe |
| macOS (Apple Silicon) | Runs through MoltenVK (Vulkan on Metal) with the descriptor-set compatibility path; native Metal is on the roadmap | Apple clang, CPU tests; GPU tests on MoltenVK (informational) |

A Vulkan 1.3 GPU is required; the terrain also needs non-uniform indexing of
sampled-image arrays, which every current desktop driver and MoltenVK provide
(details in [`docs/DEVELOPMENT.md`](docs/DEVELOPMENT.md#gpu-requirements)).
Streamed worlds draw their terrain to the geometric horizon (up to about
190 km from altitude) with standard depth, so the near clip plane grows with
the far one: about 0.8 m with a 40 km far plane and up to 2 m beyond 100 km.
That includes cameras standing on the ground, since distant peaks stay
visible from a valley floor (about 160 km for 2 km of relief). Very close
objects then clip; reversed-Z (ROADMAP R27.2.3) removes that.

## Download a build

Ready-to-run builds are attached to each
[GitHub Release](../../releases) (built and smoke-tested by
[`.github/workflows/release.yml`](.github/workflows/release.yml) for every
`v*` tag), with release notes listing what changed (also in
[`CHANGELOG.md`](CHANGELOG.md)). Every engine archive contains a
`README-RUN.txt` with the launch options and troubleshooting, `quat-mcp` (the
MCP server for AI assistants; see [Use it with Claude Code](#use-it-with-claude-code)),
and `LICENSE` and `THIRD_PARTY_NOTICES.md` (see [License](#license)); game
packages carry the last two as well. The tools (`quat-cook`, `quat-pack`,
`quat-player`) are in the engine SDK, `quat3d-sdk-<version>-<os>`, which each
release also carries (see
[Building a game against the SDK](#building-a-game-against-the-sdk)), next to
the sample game, `coin-collector-<version>-<os>`, packaged with `quat-pack`
(see [Make a game and ship it](#make-a-game-and-ship-it)).

| Download | Run |
|---|---|
| `quat-3d-<version>-linux-x64.tar.gz` | `tar xzf quat-3d-*-linux-x64.tar.gz && ./quat-3d-*/game`. Needs the system Vulkan loader and a Vulkan 1.3 driver (Mesa or NVIDIA; `sudo apt install libvulkan1 mesa-vulkan-drivers`); the C++ runtime ships in `lib/`. Built on Ubuntu 24.04: needs glibc 2.39+ (Ubuntu 24.04, Debian 13, Fedora 40 or newer). |
| `quat-3d-<version>-windows-x64.zip` | Unzip, run `game.exe`. Needs a current GPU driver (it provides `vulkan-1.dll`); the libraries and MSVC runtime are in the folder. The build is not code-signed: SmartScreen → *More info* → *Run anyway*. |
| `quat-3d-<version>-macos-arm64.zip` | Unzip and double-click `quat-3d.app`. The app is ad-hoc signed but not notarized (signing is ROADMAP P7), so Gatekeeper blocks the first launch: dismiss the dialog, then **System Settings → Privacy & Security → *Open Anyway*** (macOS 15+; on macOS 14 right-click → Open also works) — or run `xattr -dr com.apple.quarantine quat-3d.app` once. MoltenVK and the Vulkan loader are inside the app. Apple Silicon, macOS 15 or later today (the bundled Vulkan libraries come from Homebrew; the engine itself targets macOS 14). |

Every build carries the quat-3d icon (one source,
[`assets/branding/quat-3d.svg`](assets/branding/quat-3d.svg)): the macOS app
has it in the Dock, Finder and Launchpad, the Windows executables in
Explorer, the taskbar and Alt-Tab, and the window shows it at runtime. On
Linux, `./install-desktop-entry.sh` in the unpacked folder adds quat-3d with
its icon to your application menu.

Environment variables (see [Running](#running)) work with the packaged game
too; on macOS launch `quat-3d.app/Contents/MacOS/game` from Terminal to set
them. The game looks for its data (`assets/`, `cooked/shaders/`) next to the
executable — or in `QUAT_ASSET_ROOT` — so keep the unpacked folder together.

## Building

You need CMake 3.22+, Ninja, a C++23 compiler, `slangc` and
[vcpkg](https://github.com/microsoft/vcpkg). `slangc` is the
[Slang](https://github.com/shader-slang/slang/releases) shader compiler,
2025.12 or newer (CI uses 2025.12; the [Vulkan SDK](https://vulkan.lunarg.com/)
also ships one). Older releases emit SPIR-V that the Vulkan validation layer
rejects. vcpkg downloads and builds every C++ library the engine uses the first
time you configure — expect that first configure to take a while (roughly
15–30 minutes); later ones are fast.

Set up vcpkg once (the build expects it at `~/vcpkg`, or `%USERPROFILE%\vcpkg`
on Windows; CI pins it to the manifest's `builtin-baseline`):

```sh
git clone https://github.com/microsoft/vcpkg.git ~/vcpkg
~/vcpkg/bootstrap-vcpkg.sh -disableMetrics      # bootstrap-vcpkg.bat on Windows
```

Every preset builds the engine, the `game` executable and the `engine_tests`
suite; run the tests with `ctest --test-dir build/<preset> --output-on-failure`
(see [`docs/DEVELOPMENT.md`](docs/DEVELOPMENT.md#testing)).

CMake options:

| Option | Default | Effect |
|---|---|---|
| `ENGINE_EDITOR` | `ON` | Build the editor layer |
| `ENGINE_VALIDATE_SHADERS` | `OFF` (CI: `ON`) | Run `spirv-val --target-env vulkan1.3` on every cooked shader and fail the build on invalid SPIR-V; spirv-val comes from vcpkg (manifest feature `shader-validation`) |
| `ENGINE_PROFILE` | `ON` for Debug / RelWithDebInfo and the `release` preset, else `OFF` | Compile in the [Tracy](https://github.com/wolfpld/tracy) profiler client (on demand: no cost until a viewer connects) — see [Profiling](#profiling) |
| `ENGINE_PACKAGE_BUILD` | `OFF` | Release archives: no source-tree paths compiled in |
| `ENGINE_WERROR` | `OFF` (CI: `ON`) | Treat compiler warnings in the engine's own code as errors |

`cmake --install build/<preset> --prefix <dir> --component desktop` installs
an editor build as a desktop application (a plain `cmake --install`, which
makes an SDK prefix, leaves it out):
`quat-3d.app` with its icon on macOS, `bin/quat-3d` plus
`share/applications/quat-3d.desktop` and hicolor icons on Linux,
`bin/quat-3d.exe` on Windows. The icon PNGs and `.ico` are generated from the
SVG with `python3 -I scripts/gen-branding-icons.py` (needs `rsvg-convert`);
the `branding_icons` test fails when they no longer match it.

### Linux

```sh
sudo apt install clang libc++-dev libc++abi-dev cmake ninja-build pkg-config \
     libx11-dev libxext-dev libxft-dev libxcursor-dev libxrandr-dev libxi-dev \
     libxss-dev libxtst-dev libxfixes-dev libxkbcommon-dev \
     libwayland-dev wayland-protocols libegl-dev libdecor-0-dev \
     libvulkan-dev autoconf automake libtool                     # SDL3 X11/Wayland, ports
# put `slangc` on PATH (Vulkan SDK or a Slang release)

cmake --preset release
cmake --build --preset release
./build/release/game
```

### Windows

Install Visual Studio 2022 (Desktop C++ workload — it includes CMake and
Ninja) and the [Vulkan SDK](https://vulkan.lunarg.com/) (headers, loader and
`slangc`; CI uses 1.4.321.1), then from a plain shell run:

```bat
scripts\build-windows-release.bat
```

or, from a Visual Studio x64 developer prompt (MSVC must be the active
compiler — the preset pins `cl`):

```bat
cmake --preset windows-release
cmake --build --preset windows-release
build\windows-release\game.exe
```

vcpkg's `x64-windows` triplet builds the dependencies as DLLs; the build copies
them next to `game.exe` and `engine_tests.exe`.

### macOS (Apple Silicon)

Install the Xcode command-line tools and, with Homebrew, the build tools and
Vulkan-on-Metal (the Vulkan loader plus the MoltenVK driver). Get `slangc` from
a [Slang release](https://github.com/shader-slang/slang/releases)
(`slang-<version>-macos-aarch64.tar.gz`) or the macOS Vulkan SDK:

```sh
brew install cmake ninja pkgconf molten-vk vulkan-loader vulkan-headers vulkan-tools
export VULKAN_SDK=$(brew --prefix)      # lets CMake find the Vulkan headers/loader
export PATH="$HOME/slang/bin:$PATH"     # wherever slangc lives

cmake --preset macos-release
cmake --build --preset macos-release
./build/macos-release/game
```

MoltenVK lacks `VK_EXT_descriptor_buffer`, so the `macos-release` preset turns
on `ENGINE_DESCRIPTOR_SETS_FALLBACK` (classic descriptor sets + portability
enumeration). It also pins macOS 14 as the minimum for the engine and every
vcpkg port (the `arm64-osx-14` overlay triplet in `triplets/` — Apple clang
already uses libc++, so nothing else differs from vcpkg's stock triplet).
With the LunarG macOS Vulkan SDK
instead of Homebrew, set `VULKAN_SDK=$HOME/VulkanSDK/<version>/macOS`.

### Graphics driver requirements

A Vulkan 1.3 driver with dynamic rendering, synchronization2 and buffer device
addresses, plus `VK_EXT_descriptor_buffer` (any recent NVIDIA, AMD or Intel
driver, or Mesa) — or a build with `ENGINE_DESCRIPTOR_SETS_FALLBACK=ON`.
In such a build `QUAT_FORCE_DESCRIPTOR_SETS=1` takes the classic-sets path on
any device, so Linux runs (lavapipe included) reproduce what macOS runs do.

## Running

`./build/release/game` opens the editor with a showcase scene. Hold the right
mouse button in the viewport and use WASD to fly; W/E/R switch the gizmo
between move, rotate and scale, X toggles world/local space and Y snapping.
F5 plays, F6 pauses, F10 steps one frame, Shift+F5 stops. Ctrl+P opens the
command palette and F1 lists every shortcut. The layout and editor
preferences are saved to `.quat/editor.ini` in the project root (View >
Reset Layout restores the default).

Environment variables switch on extra modes. On/off switches read `1`,
`true`, `yes`, `on` as on and `0`, `false`, `no`, `off` (or empty) as off:

| Variable | Effect |
|---|---|
| `QUAT_DEMO=mountain` | Open the mountain-forest showcase (`assets/scenes/mountain_forest.json`) instead of the material showcase |
| `QUAT_DEMO=vista` | Open the vista-terrain showcase (`assets/scenes/vista.json`): a streamed, eroded mountain range ([docs/terrain-synthesis.md](docs/terrain-synthesis.md)) |
| `QUAT_DEMO=village` | Open the procedural village (`assets/scenes/procedural_village.json`): walls, roofs and stones generated at load time |
| `QUAT_CAMERA=<name>` | With `QUAT_SCENE` / `QUAT_DEMO`: look through the scene's Camera entity with that name |
| `QUAT_SCENE=<file>` | Load a scene file (project-relative) instead of the showcase scene |
| `QUAT_INPUT_USER_FILE=<path>` | The player's input rebinding file (default `input.json` in the per-user preferences directory; empty = none) — see [`docs/input.md`](docs/input.md) |
| `QUAT_HDRI=<file>` | Light the scene with a Radiance `.hdr` panorama (project-relative). `scripts/fetch-hdri.sh <id>` downloads a CC0 one from Poly Haven into `hdri-cache/` |
| `QUAT_GAME=<dir>` | Open a game project (a folder with a `game.json`, e.g. `games/coin-collector`): scene files, scripts and the asset browser use it — see [Make a game and ship it](#make-a-game-and-ship-it) |
| `QUAT_PLAY=1` | Enter Play mode on the first frame (a non-editor build also plays a `QUAT_SCENE` game) |
| `QUAT_GAME_CAMERA=1` | Editor builds: Play looks through the scene's active camera from the start ("Game camera"), e.g. for a scene's hero shot or a follow camera. Over MCP, `camera_active_set {"view": true}` does the same at runtime |
| `QUAT_FREE_CAMERA=1` | Builds without the editor (`quat-player`): fly the engine's free camera (right-drag, WASD / arrows) over a game that has its own camera, for debugging; the game's camera keeps running. Off by default — a game owns its camera, and a camera with a script, a camera rig or a parent is never moved by the free camera. Same as `"debug_free_camera": true` in `game.json`; shipping packages ignore both |
| `QUAT_SCRIPT_HOT_RELOAD=0` / `=1` | Turn script hot reload off (editor) / on (non-editor builds) |
| `QUAT_GLTF=<file>` | Load a glTF/GLB model instead of the showcase scene |
| `QUAT_TERRAIN=1` | Add a procedural terrain tile (with a grass field) |
| `QUAT_SEASON=<season or phase>` | Hold a season (`spring` … `winter`, or a year phase 0..1) that sets the world clock's date and drives the weather from the climate; `QUAT_SEASON_SEED=<n>` picks the weather sequence. Five simulated minutes of weather are run first so wet ground and snow show |
| `QUAT_TIME=<ISO-8601>` | Start with a world clock at this date and time (e.g. `2026-06-21T21:30+02:00`) driving the sun; `QUAT_LATLON=<lat>,<lon>` sets the place (default Paris), `QUAT_TIME_SCALE=<n>` the clock speed (default 1, 0 = frozen) |
| `QUAT_WEATHER=<preset>` | Start with a weather preset: `clear`, `cumulus`, `overcast`, `rain` or `valley_fog` (adds the volumetric height fog) — the cloud and fog screenshot rows use it |
| `QUAT_STRIKE=<frame>[:<seed>]` | Strike lightning ahead of the camera on that frame (captures that must show a flash; needs weather) |
| `QUAT_PHYSICS=1` / `QUAT_CHARACTER=1` | Physics (with sparks and smoke) / character-controller demo scenes |
| `QUAT_HOST=<port>` / `QUAT_JOIN=<ip:port>` | Host or join a networked session (host listens on 127.0.0.1 only unless `QUAT_NET_BIND` says otherwise) — see [Networking](#networking) |
| `QUAT_NET_BIND=<ipv4>` | Host: interface to listen on (default `127.0.0.1`; `0.0.0.0` = every interface, for LAN/internet play) |
| `QUAT_NET_MAX_CLIENTS=<n>` | Host: connections held at once (default 8, max 1024); more are refused as "server full" |
| `QUAT_NET_MAX_PER_ADDRESS=<n>` | Host: connections from one IPv4 address (default 4, max 1024); raise it for players sharing one NAT |
| `QUAT_NET_MAX_PENDING=<n>` | Host: connections that have not sent their hello yet, at most (default: half of `QUAT_NET_MAX_CLIENTS`, at least 1, max 1024); a newcomer over it replaces the oldest silent one past its 2 s grace, else is refused as "server full" |
| `QUAT_NET_RETRY_BACKOFF=<seconds>` | Host: how long an address is refused after one of its clients failed or quit before authenticating (default 2, 0-60). `0` turns the backoff off, and with it the defence against reconnect churn |
| `QUAT_NET_AUTH_TIMEOUT=<seconds>` | Host: how long a new connection has to present its join token before it is dropped (default 30, 0.1-300). Raise it when clients run on very slow machines |
| `QUAT_NET_LIMIT_LOOPBACK=1` | Host (`1`/`true`/`yes`/`on`): apply the per-address limits to 127.0.0.1 too (needed behind a local relay or tunnel, where every remote player arrives as 127.0.0.1) |
| `QUAT_NET_TOKEN=<secret>` | Host: join token every client must present; client: the token it presents |
| `QUAT_NET_OWNER_TOKEN=<secret>` | Host: only a client presenting this token (as its `QUAT_NET_TOKEN`) controls the player character |
| `QUAT_REMOTE=<port>` | Open the remote-control endpoint for AI tools (`1` = port 7878). It always requires a session token: a random one per run, written to a file only you can read, where quat-mcp finds it — see [`docs/remote-control.md`](docs/remote-control.md#session-token) |
| `QUAT_REMOTE_TOKEN=<secret>` / `QUAT_REMOTE_TOKEN_FILE=<path>` | With `QUAT_REMOTE`: use this token instead of a generated one / publish the token at this path instead of the per-user default |
| `QUAT_LOG_CAPTURE=0` | Do not tee stderr into the engine log that the editor Console and the AI debugging tools (`debug.log`) read |
| `QUAT_SHADER_HOT_RELOAD=0` / `=1` | Turn shader hot reload off (on by default in editor builds) or on (in non-editor builds): saving a `.slang` file under `assets/shaders/` recompiles it and swaps the pipelines in — see [`docs/DEVELOPMENT.md`](docs/DEVELOPMENT.md#shader-hot-reload) |
| `QUAT_SLANGC=<path>` | The `slangc` hot reload compiles with (default: the one the build used, else `PATH`) |
| `QUAT_NO_UI=1` | Run without the editor UI |
| `QUAT_EDITOR_THEME=light` | Start the editor in the light theme |
| `QUAT_EDITOR_LAYOUT=default` | Start from the default layout and do not save it (captures, tests) |
| `QUAT_EDITOR_CAPTURE=1` | Deterministic editor captures: fixed fps / frame-time text, and the Assets panel lists `tests/fixtures/editor-capture` instead of the live tree (CI editor rows) |
| `QUAT_EDITOR_SELECT=<name>` / `QUAT_EDITOR_FOCUS=<panel>[,<panel>]` | Select an entity / bring panels forward at startup, one per dock group (`scripts/editor-screenshots.sh`) |
| `QUAT_EDITOR_STATE=<token>[,<token>]` | More startup state for captures: `palette[=<query>]`, `build` (Build & Export dialog), `gizmo=rotate\|scale`, `log` (seeded Console lines) |
| `QUAT_EDITOR_ASSET=<path>` / `QUAT_EDITOR_ASSET_TAB=references` | Select an asset in the Assets panel / show its References tab at startup |
| `QUAT_WINDOW_SIZE=<w>x<h>` | Initial window size (default 1280x720); in headless mode, the render resolution |
| `QUAT_HEADLESS=1` | Headless present mode: render with no window surface and no display server, into offscreen images on any Vulkan GPU (for GPUs that cannot present, such as NVIDIA on Modal, and CI without Xvfb). Screenshots (`QUAT_SCREENSHOT`), `QUAT_MAX_FRAMES` and remote control work as usual, and frames are byte-identical to windowed ones — see [`docs/DEVELOPMENT.md`](docs/DEVELOPMENT.md#headless-present-mode) |
| `QUAT_NO_VSYNC=1` | Disable vsync |
| `QUAT_NO_MUTABLE_SWAPCHAIN=1` | Act as a driver without `VK_KHR_swapchain_mutable_format`: the editor UI composites through a scratch image and a copy instead of a UNORM view of the swapchain (same pixels; for checking that fallback, which MoltenVK older than 1.4.3 always uses) |
| `QUAT_NO_AUDIO=1` | Mute: run audio without opening a playback device |
| `QUAT_CRASH_DIR=<dir>` | Write crash reports here instead of `<project>/logs/crashes/` (quat-mcp's `debug_last_crash` reads them) |
| `QUAT_NO_CRASH_HANDLER=1` | Install no crash handler (leave crashes to a debugger) |
| `QUAT_NON_FINITE_CHECK=1` | Count NaN/Inf values the bloom / TAA guards replace and log them per frame (always on in debug builds) |
| `QUAT_MAX_FRAMES=<n>` + `QUAT_SCREENSHOT=<file.ppm>` | Render n frames, save the last one, exit (headless checks). Frames then advance by a fixed 1/60 s, so the capture is the same on every machine |
| `QUAT_SCREENSHOT_SEQUENCE=<first>:<last>` + `QUAT_SCREENSHOT=<dir>/frame_%05d.ppm` | Save every frame from `first` to `last` (inclusive frame indices, at most 3600 frames) as numbered PPMs, then exit; the file name holds one `%0<N>d` (N = 1..9). Frame k is the frame `QUAT_MAX_FRAMES=k+1` captures alone, so a video of a run is `ffmpeg -framerate 60 -i frame_%05d.ppm out.mp4`. `QUAT_MAX_FRAMES` is optional (it must be `last+1`); a malformed range or pattern stops the run with the reason. Works with `QUAT_HEADLESS=1` (no window); the directory must exist, and the run exits 1 if a frame cannot be written |
| `QUAT_FIXED_DT=<seconds>` | Advance every frame by this fixed time instead of the measured one (`0`: measured, also in `QUAT_MAX_FRAMES` runs). CI's captures use 1/15 s |
| `QUAT_SETTLE_TIMEOUT_S=<s>` | Longest wall-clock wait, in a `QUAT_MAX_FRAMES` + `QUAT_SCREENSHOT` run, for asynchronous work (terrain tiles, vista, texture sets, flipbooks) before the captured frame; the world is frozen while it waits (default 120, 0: no wait; writes `<screenshot>.settle.tsv`) |
| `QUAT_SETTLE_EXPOSURE=0\|1` | Auto exposure takes each frame's metered value at once instead of adapting over time (default: on in `QUAT_MAX_FRAMES` runs, so a short capture shows the settled exposure) |
| `QUAT_TONEMAP=aces\|agx\|neutral` | Forces the tonemap operator for the whole run, over the scene's own `render_settings.tonemap.operator`; without it a scene that sets none gets `pbr_neutral`, the default (#367) |
| `QUAT_GPU_TIMEOUT_MS=<ms>` | How long a frame may run on the GPU before it counts as a GPU hang (default 10000, range 100 to 3600000) |
| `QUAT_PIPELINE_CACHE=0` | Don't keep compiled pipelines between runs. By default the driver's pipeline cache is saved per GPU and driver (`$XDG_CACHE_HOME/quat-3d/pipeline-cache/`, by default `~/.cache/quat-3d/pipeline-cache/`, on Linux, `~/Library/Caches/quat-3d/pipeline-cache/` on macOS, `%LOCALAPPDATA%\quat-3d\pipeline-cache\` on Windows) at exit and every minute while new pipelines appear, so later launches start faster. A file from another GPU, driver or build, or a damaged one (its contents are checksummed), is ignored rather than handed to the driver |
| `QUAT_PIPELINE_CACHE_DIR=<dir>` | Keep the pipeline cache in this directory instead (an absolute path; a relative one is refused and the cache is not kept that run) |
| `QUAT_ASSET_ROOT=<dir>` | Data directory holding `assets/` and `cooked/shaders/` (default: next to the executable — inside a macOS app, `Contents/Resources` — then, in development builds, the source tree) |
| `TRACY_PORT=<port>` | `ENGINE_PROFILE` builds: the port the Tracy client listens on (default 8086, loopback only) |
| `TRACY_NO_SYS_TRACE=1` | `ENGINE_PROFILE` builds run as root / administrator: do not start Tracy's kernel sampling and context-switch tracing |

### When the GPU fails

If the GPU is lost (`VK_ERROR_DEVICE_LOST`), a frame hangs for longer than `QUAT_GPU_TIMEOUT_MS`, or a submit or present fails, the engine stops rendering. It does not freeze. It then:

- logs a `[fatal] GPU device lost` line (or "GPU hang" / "GPU submit failed"), the last pipeline created or hot-reloaded, and the driver's `VK_EXT_device_fault` report when the driver offers one;
- writes a recovery save of the scene to `recovery/` in the project. While playing, it writes two files: the edit scene as `<stem>.scene.json` and the play state as `<stem>.play.scene.json`;
- exits with status 3.

Open the recovery file with **File > Open Scene...** in the editor, or with `scene.load` over remote control. A material shader that loops forever is the usual cause, so remote-authored materials are checked before they compile (see [material shaders](docs/DEVELOPMENT.md#material-shaders)).

### Networking

One machine hosts, others join it with the same scene; the host simulates and
replicates, and the joined player's character is predicted locally.

```sh
# Same machine (the host only listens on 127.0.0.1 by default)
QUAT_HOST=27015 ./build/release/game
QUAT_JOIN=127.0.0.1:27015 ./build/release/game

# Over a LAN / the internet: opt in to every interface and set a token
QUAT_HOST=27015 QUAT_NET_BIND=0.0.0.0 QUAT_NET_TOKEN=letmein ./build/release/game
QUAT_JOIN=192.168.1.20:27015 QUAT_NET_TOKEN=letmein ./build/release/game
```

What the host enforces:

- **Bind address:** loopback unless `QUAT_NET_BIND` names another IPv4
  interface. A host bound beyond loopback without a token logs a warning.
- **Connection cap:** at most `QUAT_NET_MAX_CLIENTS` connections (default 8),
  counting ones still handshaking. When it is full, a newcomer takes the slot
  of the oldest client that has not sent its hello for 2 s of host time:
  the 2 s count only up to the last full host frame, so a host stall never
  costs a client whose hello is waiting to be read. With no such client the
  newcomer is refused as "server full".
  Authenticated clients are never pushed out.
- **Pending cap:** at most `QUAT_NET_MAX_PENDING` connections that have not
  sent their hello (default: half of `QUAT_NET_MAX_CLIENTS`, at least 1), so
  idle half-open peers cannot take every slot while authenticated players
  still need room. A newcomer over it replaces the oldest silent client past
  its grace, else is refused as "server full". A client has 30 s of host
  time to send its hello.
- **Per-address limits** (non-loopback addresses only, unless
  `QUAT_NET_LIMIT_LOOPBACK=1`): at most `QUAT_NET_MAX_PER_ADDRESS`
  connections from one IPv4 address (default 4), and an address whose client
  failed the hello, timed out or hung up before sending it is refused for
  `QUAT_NET_RETRY_BACKOFF` seconds (default 2). That backoff is also what
  stops a squatter from reconnecting to stay younger than a newcomer: the
  host remembers how long the address has been connecting (8 backoffs, 16 s
  by default), and a connection it opens after the backoff is evicted as old
  as that, not as new. A squatter that rotates between groups of addresses
  wins one round (a client slower than 2 s to authenticate can be evicted)
  but then needs fresh addresses every round. `QUAT_NET_RETRY_BACKOFF=0`
  turns that defence off. A host bound beyond loopback
  notes at startup that 127.0.0.1 is exempt.
- **IPv4 only:** a peer with any other address is refused ("only IPv4 peers
  are accepted").
- **Join handshake:** a client's first message is a hello carrying the
  protocol version and `QUAT_NET_TOKEN`. Until it arrives the client gets no
  snapshots and cannot control anything. A wrong token, a version mismatch or
  any other first message disconnects it, and so does staying silent for 30 s (`QUAT_NET_AUTH_TIMEOUT`).
- **Player control:** the player character goes to the first client to
  authenticate (not to whoever sends input first). With
  `QUAT_NET_OWNER_TOKEN` set, only a client presenting that token gets it;
  others watch. When the controlling client leaves, the next eligible client
  that authenticated takes over.
- **Rate limits:** each client may send 1000 messages and 64 KiB per second
  (2 s of burst); a client above either is disconnected. Clients send one
  input per frame, so this also caps a joined client's useful frame rate.

A refused or dropped client logs the reason (`server full`, `authentication
failed`, `authentication timed out`, `rate limited`). With `QUAT_REMOTE`, `net.status` (and quat-mcp's `net_status`) reports the
session: the role, a host's authenticated peers and who controls the player,
a client's state and why its connection ended. The test
`net_two_process_e2e` runs a host and a client `game` over loopback this way. The limits are fields of
`engine::net::HostConfig` (`include/engine/net/session_config.hpp`,
`host_access.hpp`) for code that hosts through `NetSession::host`.

### Audio

Give an entity an **Audio Source** (Inspector → Add component) and set its
`clip` to a `.wav`, `.flac` or `.mp3` path relative to the project root (e.g.
`assets/audio/fire.wav`). Pick a bus (`music` and `ambience` stream from disk;
`sfx` and `ui` load into memory), then volume, pitch and looping. A **3D**
source plays from the entity's position: full volume within `min distance`,
fading with distance (`rolloff`) until `max distance`. Sources with
`play on start` begin when you press Play; the inspector's Play / Pause / Stop
buttons audition a clip without entering Play mode. Sound is heard from the
camera, or from the entity carrying an active **Audio Listener** (e.g. the
player). From scripts and AI tools, set `audio_source.command` to `play`,
`stop`, `pause` or `resume`.

### Scripting

Gameplay is written in Lua: put a script under `assets/scripts/`, give an
entity a **Script** component (Inspector → Add component) and pick the file;
it runs when you press Play and reloads whenever you save it. The inspector
lists the script's declared properties so each entity can tune them, and
*Stats → Scripts* shows errors with their line. Try the bundled demo:

```sh
QUAT_SCENE=assets/scenes/coin_collector.json QUAT_PLAY=1 ./build/release/game
```

The language reference, callbacks and the whole engine API are in
[`docs/scripting.md`](docs/scripting.md). AI assistants can write and debug
scripts through MCP (`script_*` tools and the `write-gameplay-script` skill).

### Cinematic showcase (CC0 Poly Haven assets)

`assets/scenes/cinematic_forest.json` is a pine-forest clearing at golden
hour built from real downloaded CC0 models, textures and an HDRI from
[Poly Haven](https://polyhaven.com). The assets are not committed; fetch
and cook them first (about 560 MB, checksums verified), then run it:

```sh
python3 scripts/fetch-polyhaven.py assets/showcase/cinematic/assets.json \
  --cook-with build/release/quat-cook
QUAT_SCENE=assets/scenes/cinematic_forest.json QUAT_PLAY=1 QUAT_GAME_CAMERA=1 ./build/release/game
```

![cinematic forest clearing](docs/screenshots/cinematic-hero.jpg)

The assets, credits, stills and the MCP recipe for building scenes like it
are in [`docs/cinematic-showcase.md`](docs/cinematic-showcase.md).

If you open the scene (or `parallax_courtyard`, whose textures come from
`assets/showcase/parallax/assets.json`) before fetching, the engine does not
stay silent: the log has one warning per missing asset, and the editor shows
a banner naming the manifest and its fetch command (with a button that copies
it). MCP clients read the same list with `asset_missing`.

### Sample models

Put glTF models under `sample-assets/` (not committed) and they show up in the
editor's asset browser — double-click one, or drag it into the viewport. The
[Khronos glTF sample models](https://github.com/KhronosGroup/glTF-Sample-Assets)
work well, e.g. `DamagedHelmet`, `CarConcept`, and the animated `Fox`:

```sh
git clone --filter=blob:none --sparse --depth 1 \
  https://github.com/KhronosGroup/glTF-Sample-Assets.git /tmp/gltf-samples
cd /tmp/gltf-samples && git sparse-checkout set Models/Fox Models/ToyCar
cp -R Models/Fox/glTF ~/quat-3d/sample-assets/Fox
```

### Cooking assets for shipping

`quat-cook` (built with the engine) rewrites a glTF for release: textures
become KTX2 / Basis Universal with mip chains, meshes are reordered for the
GPU caches, quantised and compressed with meshoptimizer. A cooked model loads
faster and needs about a quarter of the texture memory:

```sh
./build/release/quat-cook sample-assets/DamagedHelmet.glb sample-assets/DamagedHelmet.cooked.glb
```

Cooked files are meant for the engine: normal maps are stored in a two-channel
layout other glTF viewers do not expect (`--normal-layout rgb` avoids that).
`--lods 4` also stores up to three coarser levels of detail in the same file
(simplified rocks and trunks, thinned foliage that keeps its coverage); other
viewers ignore them and show the full mesh.
Options (codecs, quality) are listed in
[`docs/DEVELOPMENT.md`](docs/DEVELOPMENT.md#cooking-assets).

### Profiling

The editor's **View → Profiler** panel shows where each frame's time goes:
frame, CPU, GPU and wait times, a frame-time graph, and a sortable table of
render passes and scene systems with CPU and GPU average / p95 / max.

For a full timeline, build with `ENGINE_PROFILE=ON` (the default for Debug /
RelWithDebInfo and the `release` preset), start the game, and connect the
[Tracy 0.13.1 viewer](https://github.com/wolfpld/tracy/releases/tag/v0.13.1)
to `127.0.0.1` (the game listens on the loopback interface only; forward
port 8086 over SSH to profile another machine). Details, including what is
instrumented and how GPU timing works, are in
[`docs/profiling.md`](docs/profiling.md).

## AI tools (MCP)

[`tools/quat-mcp`](tools/quat-mcp/README.md) is an MCP server that lets AI
assistants such as Claude Code and Claude Desktop build and inspect worlds in
the running engine — create entities, set the sky and camera, take
screenshots, spawn models — and debug it: read the engine log and Vulkan
validation messages, frame statistics, pause / single-step / slow down the
simulation, watch entities, cast physics rays and query navmesh paths — and
tune the look: exposure, bloom, anti-aliasing, shadows, sky light, clouds and
per-entity materials, place decals, with the same values the editor's Renderer panel and
Material inspector show — set the weather (wind, clouds, falling rain,
snow or sleet, lightning, wetness, snow cover, eased transitions) — author NPC behaviour trees: build, inspect and
edit the same graph the editor's Behaviour panel shows, with per-node
validation errors, and see what each node did on the last tick — write
material shaders: Slang modules the engine compiles (returning the compiler
errors with line numbers), assigns to entities and hot-swaps while it runs —
and profile it: the costliest passes and systems on the CPU and GPU, frame
captures with spikes and their causes, draw / triangle / memory counters —
set the time of day (`time_set` / `time_skip`) — and package the open game
(`project_build`).
For world building it reports entity bounds, sets models down on terrain or
colliders (`world_place_on_ground`), takes screenshots from any camera without
moving yours, and searches and downloads CC0 models from Poly Haven
(`asset_search` / `asset_fetch`, into the gitignored `assets/meshes/polyhaven/`).
`asset_import` imports models, textures, HDRIs and audio from Poly Haven,
ambientCG, Kenney, Quaternius, Poly Pizza, Sketchfab, OpenGameArt, any https
link or a local file (such as a KayKit zip from itch.io). It checks the
licence, validates the files, and records provenance and credits
(`tools/quat-mcp/README.md`, "Importing assets").
FBX packs are converted to GLB on import by `quat-cook --fbx` (units, axes,
skins, clips and PBR materials; every approximation is reported), and a pack
you bought can be imported under a declared commercial licence. Its files are
then never committed; in a game package its models and their textures ship
cooked, loose images and audio in their runtime format, and sources never
([docs/asset-import.md](docs/asset-import.md)).
Physics in a running game: read and set body velocities, push
bodies with impulses and forces, change the scene's gravity, query every hit
along a ray, overlaps and shape casts, follow a feed of contact and trigger
events, author joints (hinges, sliders, distance ropes …) and walk character
controllers.

It also ships **workflow skills** — step-by-step guides with verification
steps and pitfalls for building a level, tuning the look, authoring
materials, writing gameplay scripts, designing NPC behaviour, debugging
physics glitches, playtesting, setting the weather and finding performance
problems. They are
[Agent Skills](https://agentskills.io) served over the MCP skills extension,
and the same guides are MCP prompts for clients without skills support.

It speaks MCP 2026-07-28 (and 2025-11-25 for older clients): every tool is
annotated (read-only, destructive, idempotent) and has an icon, stable tools
return structured output, entities / scripts / shaders are resources with
completion, and clearing or loading the scene and deleting scripts or
shaders ask the user first through elicitation — see
[Protocol](tools/quat-mcp/README.md#protocol).

Start the engine with `QUAT_REMOTE=7878` and install the server:

- **Claude Code** — the quat-3d plugin from this repository's marketplace
  registers quat-mcp and installs the skills. Build and install the server,
  then add the plugin:

  ```sh
  cargo install --path tools/quat-mcp
  ```

  ```
  /plugin marketplace add quat3d/quat-3d
  /plugin install quat-3d@quat-3d
  ```

  The skills appear as `/quat-3d:build-level`, `/quat-3d:tune-look` and so
  on, and Claude picks them up by itself when a task matches.
- **Any other MCP client** — build the server with `cargo build --release`
  in `tools/quat-mcp` and register the binary; for example, without the
  plugin in Claude Code:

  ```sh
  claude mcp add quat-3d --env QUAT_REMOTE_PORT=7878 -- "$PWD/tools/quat-mcp/target/release/quat-mcp"
  ```

  Clients with skills support load the workflows as skills; the others list
  them as prompts (`build-level`, `tune-look`, ...).

No token setup is needed: the engine writes a fresh session token for each run
to a file only your user can read, and quat-mcp reads it from there. The
endpoint listens on `127.0.0.1` only and refuses connections without the
token, so other users on the machine and web pages in your browser cannot
drive the engine. See [`tools/quat-mcp/README.md`](tools/quat-mcp/README.md)
for Claude Desktop setup, explicit tokens, the full tool list and the workflows.

### Use it with Claude Code

Every [release archive](#download-a-build) ships `quat-mcp`, so a download is
enough to drive the engine from Claude Code; no Rust toolchain is needed.

1. Unpack the archive. `quat-mcp` is next to the game on Linux
   (`quat-mcp`) and Windows (`quat-mcp.exe`). On macOS it is inside the app,
   at `quat-3d.app/Contents/MacOS/quat-mcp`; run
   `xattr -dr com.apple.quarantine quat-3d.app` once so it may start.
2. Start the game with the remote-control endpoint on port 7878:

   | OS | Command |
   |---|---|
   | Linux | `QUAT_REMOTE=1 ./game` |
   | Windows (PowerShell) | `$env:QUAT_REMOTE=1; .\game.exe` |
   | macOS | `QUAT_REMOTE=1 ./quat-3d.app/Contents/MacOS/game` |

3. Connect Claude Code to the bundled server, in one of two ways:

   - **The quat-3d plugin (recommended).** It registers quat-mcp and
     installs the workflow skills. In Claude Code:

     ```
     /plugin marketplace add quat3d/quat-3d
     /plugin install quat-3d@quat-3d
     ```

     When the plugin is enabled, Claude Code asks for its options:
     - `quat_mcp_command`: the absolute path of the bundled `quat-mcp`;
     - `engine_port`: `7878`;
     - `project_root`: the game's data folder. That is the unpacked folder,
       or `quat-3d.app/Contents/Resources` on macOS. `asset_fetch` saves the
       models it downloads there, so the game can load them.

     The skills appear as `/quat-3d:build-level`, `/quat-3d:tune-look` and
     so on.
   - **`claude mcp add`**: register only the server, by its absolute path:

     ```sh
     claude mcp add quat-3d -- /path/to/quat-3d-<version>-linux-x64/quat-mcp \
       --project-root /path/to/quat-3d-<version>-linux-x64
     ```

     The workflows are then served by quat-mcp itself, as skills or, in
     clients without skills support, as prompts such as
     `/mcp__quat-3d__build-level`.

   Neither way needs a port or token option: quat-mcp reads the session
   token from the file the game writes.
4. In Claude Code, ask for something like *"add a sphere above the ground and
   take a screenshot"*. `/mcp` shows the server and its tools.

## Make a game and ship it

A game is a folder with a `game.json` next to its scenes, Lua scripts and
assets — [`games/coin-collector`](games/coin-collector) is a complete
example:

```json
{
  "format": 1,
  "name": "Coin Collector",
  "id": "dev.quat3d.coin-collector",
  "version": "0.1.0",
  "start_scene": "assets/scenes/coin_collector.json",
  "window": { "title": "Coin Collector", "width": 1280, "height": 720 },
  "icon": "assets/icons/coin-collector.png"
}
```

1. **Build it in the editor (or over MCP).** `QUAT_GAME=games/coin-collector
   ./build/release/game` opens the project: scenes save and load inside it,
   and an assistant connected through quat-mcp can build the world and write
   the scripts.
2. **Play it as players will.** `QUAT_GAME=games/coin-collector
   ./build/release/quat-player` runs the game without the editor: its start
   scene, its window and icon, no developer tools.
3. **Package it.** *File → Build & Export…* in the editor, the
   `project_build` MCP tool, or the command line:

   ```sh
   ./build/release/quat-pack games/coin-collector \
       --player ./build/release/quat-player --out dist --smoke-test
   ```

   This writes `dist/coin-collector-<version>-linux-x64.tar.gz` (a `.zip` with
   `Coin Collector.app` on macOS, with `coin-collector.exe` on Windows):
   only the files the game uses, cooked, with a manifest, the C++ runtime
   or Vulkan-on-Metal inside, and a `README-RUN.txt` — unzip and
   double-click. Packages are built on the OS they are for; the
   [Release workflow](.github/workflows/release.yml) packages the sample game
   for all three and offers them as downloads.

The details — project format, what ships, versioning, signing — are in
[`docs/game-packaging.md`](docs/game-packaging.md).

## Building a game against the SDK

Games in their own repositories link an installed engine SDK instead of the
engine sources. Each release attaches `quat3d-sdk-<version>-<os>` archives,
or you can install one from a build with
`cmake --install build/release --prefix <sdk>`. Then:

```cmake
find_package(quat3d 0.4 CONFIG REQUIRED)
quat_add_game(my_game SOURCES src/main.cpp ASSETS assets)
```

```sh
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=<sdk>/lib/cmake/quat3d/quat3d-toolchain.cmake
```

[`docs/sdk.md`](docs/sdk.md) covers the layout, which headers are stable,
the toolchain rules and the versioning policy.
[`examples/sdk-consumer/`](examples/sdk-consumer) is a working example, and
CI builds it on every PR.

## Testing

Tests use [GoogleTest](https://github.com/google/googletest) and run without
a window through `engine_tests`:

```sh
ctest --test-dir build/release --output-on-failure      # everything
./build/release/engine_tests --gtest_filter='-Gpu*'     # only tests that need no GPU
./build/release/engine_tests --gtest_filter='Physics.*' # one suite
./build/release/engine_tests --gtest_list_tests         # list all tests
```

GPU tests run on any Vulkan device; without a GPU, Mesa's software driver
(lavapipe) works — that is what CI uses. Every push is built and tested on
Linux by [GitHub Actions](.github/workflows/ci.yml), which also renders a few
scenes headlessly and publishes the screenshots on the run page and on the
[`ci-screenshots`](https://github.com/quat3d/quat-3d/blob/ci-screenshots/index.md)
branch. `scripts/ci-screenshots.sh build/release/game` renders the same set
locally (needs `xvfb`).

## Roadmap

The plan lives in [`ROADMAP.md`](ROADMAP.md), grouped into tracks:

1. **Stability** *(now)* — bug audit, hardened file/network input, automated tests, CI on all platforms
2. **AI tooling** — a Rust [MCP](https://modelcontextprotocol.io) server so AI
   assistants can build worlds, write shaders, author behaviours and debug the
   running engine
3. **Rendering & performance** — async loading, hot reload, GPU-driven rendering, profiling
4. **Platforms & shipping** — macOS, a path to a native Metal backend, Steamworks, game packaging
5. **Gameplay** — audio (miniaudio), visual node editors for behaviour and shaders, more networking
6. **Editor** — undo/redo, prefabs, project and asset management

## Documentation

| Document | What it covers |
|---|---|
| [`docs/STATUS.md`](docs/STATUS.md) | What is in progress, what is blocked, what comes next |
| [`docs/DEVELOPMENT.md`](docs/DEVELOPMENT.md) | Building, testing, CI, and conventions for contributors |
| [`docs/RELEASING.md`](docs/RELEASING.md) | Cutting a release: versions, tags, the release-notes file, the checklist |
| [`CHANGELOG.md`](CHANGELOG.md) | Every release, newest first, linking its notes in `docs/releases/` |
| [`docs/sdk.md`](docs/sdk.md) | The engine SDK: building a game in its own repository against an installed, versioned `quat3d` CMake package |
| [`docs/scripting.md`](docs/scripting.md) | Lua gameplay scripting: callbacks, the engine API, limits, hot reload |
| [`docs/input.md`](docs/input.md) | Input actions: action-map format, triggers, modifiers, contexts, rebinding |
| [`docs/camera-rig.md`](docs/camera-rig.md) | The orbit / strategy camera rig and its input |
| [`docs/follow-rig.md`](docs/follow-rig.md) | The third-person follow rig, its collision, the Lua hook and the game camera |
| [`docs/geometry.md`](docs/geometry.md) | Runtime procedural geometry: polygons, straight-skeleton roofs, sweeps, stones, determinism |
| [`docs/splines.md`](docs/splines.md) | Splines, curve networks and stroke capture (library, component, editor, remote, Lua) |
| [`docs/scatter.md`](docs/scatter.md) | Scatter: terrain areas, curves, surfaces, masks and brush layers (components, determinism, remote, MCP, Lua) |
| [`docs/biome.md`](docs/biome.md) | Biomes: vegetation recipes placed by terrain rules, competition by priority and clearance, determinism, the streaming rim strip, remote and MCP |
| [`docs/cinematic-showcase.md`](docs/cinematic-showcase.md) | The CC0 cinematic forest scene: assets and credits, fetching, renders, the MCP recipe |
| [`docs/reading/README.md`](docs/reading/README.md) | Reading list: the papers and talks behind the engine's techniques, with where each lives in the code |
| [`docs/remote-control.md`](docs/remote-control.md) | The remote-control protocol AI tools use to drive the engine |
| [`docs/game-packaging.md`](docs/game-packaging.md) | Game projects, the runtime player and `quat-pack` packaging |
| [`docs/profiling.md`](docs/profiling.md) | Profiling with Tracy, the editor's Profiler panel and the MCP profiling tools |
| [`docs/editor-ux.md`](docs/editor-ux.md) | The editor's design system: principles, tokens, widget kit, layout, shortcuts |
| [`docs/CYCLE.md`](docs/CYCLE.md) | How development runs: the repeating plan → parallel agents → merge → CI → audit → learn cycle |
| [`docs/LEARNINGS.md`](docs/LEARNINGS.md) | Lessons recorded by past cycles |
| [`ROADMAP.md`](ROADMAP.md) | The full plan, with completed history |
| [`CLAUDE.md`](CLAUDE.md) | Architecture rules and coding conventions |

## Repository layout

```
assets/shaders/     Slang shader sources (compiled into cooked/shaders/ during the build);
                    materials/ holds material shaders, templates/ the starter module
assets/scripts/     Lua gameplay scripts; assets/scenes/ holds scene files (the Coin Collector demo)
include/engine/     Public headers, one folder per module
src/                Implementation, mirroring include/ (rhi, renderer, scene, physics, ...)
src/editor/         The editor (only in builds with ENGINE_EDITOR=ON, the default)
src/remote/         Remote-control endpoint used by AI tooling
src/app/            Application layer shared by `game` (editor build) and `quat-player`
src/project/, src/pack/  Game projects (game.json) and packaging (quat-pack)
games/              Games made with the engine (game.json + their assets)
packaging/          Per-OS packaging templates (README-RUN, Info.plist)
tools/quat-mcp/     MCP server for AI assistants (Rust, standalone Cargo crate),
                    its workflow skills and the Claude Code plugin
tools/quat-pack/    Game packager entry point
tools/quat-cook/    Offline asset cooker CLI (src/cook/ holds the cooking library)
tools/asset-gen/    quat-asset-gen: procedural nature models -> assets/meshes/nature/
assets/scenes/      Showcase scene files (scene JSON v2)
tests/              GoogleTest suite (engine_tests): tests/<module>/, shared helpers in tests/support/
examples/sdk-consumer/  A tiny game built only against the installed SDK (CI guard; docs/sdk.md)
docs/               Project documentation
ports/, triplets/   vcpkg customisations
```

## Tech stack

Vulkan 1.3 · Slang · SDL3 · Jolt Physics · EnTT · fastgltf · glm · Dear ImGui +
ImGuizmo · Vulkan Memory Allocator · Recast/Detour · GameNetworkingSockets ·
Lua 5.4 + sol2 · KTX-Software (Basis Universal) · meshoptimizer · Clipper2 · earcut.hpp · MikkTSpace ·
nlohmann/json · CMake + vcpkg

## License

quat-3d is released under the [MIT License](LICENSE). It builds on
third-party libraries, fonts and code, each under its own licence; they are
listed in [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md). Every release
archive carries `LICENSE` and a `THIRD_PARTY_NOTICES.md` with the full
licence text of each component.
