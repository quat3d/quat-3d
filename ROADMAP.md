# quat-3d Roadmap

The source of truth for what gets built next. It replaces the original
`PHASES.md` (still in git history), whose phases 1–14 are summarised under
[History](#history-phases-114).

## How work is organised

Work is grouped into **tracks** that can advance in parallel. Each item has an
ID (`S3`, `A2`, …) and ends in one or more commits titled `[<ID>] <description>`
(a multi-commit item uses `[<ID>.<n>]`). Rules:

- Finish (build warning-free, tests green, item ticked here) before starting
  an item's dependent work. Independent items in other tracks may interleave.
- Every item that adds behaviour adds a test the headless runner executes
  (see S3), or explains in its entry why it cannot.
- Tick the checkbox in the same commit that completes the item.
- If an item turns out to be wrongly scoped, edit this file first (in its own
  commit) rather than silently drifting.

Research basis for R11–R17 and G8–G10: [`docs/research/reports/Real time rendering tech radar.md`](docs/research/reports/Real%20time%20rendering%20tech%20radar.md).

**Current priority order:** S1 audit fixes (incl. the navmesh / NPC bugs) →
S3 GoogleTest → S7/S8 (thin `main.cpp`, split oversized files) → R9
instancing → rest of S → A (AI tooling / MCP) → P1/P2 (Mac) → G1 (audio) →
the rest by need.

**Owner's target game: [Cozy Builder](#games-built-on-the-engine-not-part-of-it)
(G16), in its own repository.** The owner decided this by default on
2026-11-28. Nothing above is reordered. **After the v0.1.0 release**, the
generic engine items G16 depends on take priority over the remaining
G/R/E work, in the order of
[`docs/design/cozy-builder.md` §9](docs/design/cozy-builder.md#9-phasing):
P8 → G17.1 → G5.1 → G15.1 → G18.1 → R23.1 → R23.2 → G19.1 → R9.5 →
G18.2/G18.3 → E1 → G6.1 → G11.1 → G17.2 → R25.1 → R25.2/R25.3 → R24 → R23.3.

**v0.4.0 scope (owner, 2026-12-04):** in-flight work plus R15.2.1, R15.2.5, R24.3, #192 and R14.4 (R15.2.4 only if the owner runs the RTX 3070 timings). Deferred to v0.5.0 or later: R14.3, R14.5, R15.2.2, R15.2.3, R16.4, R16.5.

**R27 (vista terrain, owner request 2026-11-29)** runs in parallel with that
chain on separate workers; it does not reorder it.

---

## S — Stability & quality *(current focus)*

- [ ] **S1 — Bug audit.** Module-by-module review (RHI/renderer/frame loop;
  scene/physics/nav/net/animation; editor/assets/glTF/scene IO). Every confirmed
  defect fixed with a regression test where one is feasible.
- [ ] **S2 — Untrusted-input hardening.** The engine builds without
  exceptions, so `nlohmann::json::get/value` on a mistyped field aborts the
  process. All external JSON (scene files, behaviour trees, remote requests)
  goes through the checked reader (`engine/core/json_fields.hpp`); network
  packets and glTF accessors are bounds-checked.
- [ ] **S3 — GoogleTest suite.** `engine_tests` on GoogleTest (vcpkg `gtest`):
  CPU tests always, GPU tests through a shared surface-less Vulkan device
  fixture (lavapipe in CI), registered with CTest. Step 1 wraps the existing
  `run_*_self_test()` functions as test cases; step 2 moves their bodies out
  of engine sources into `tests/<module>/` (smaller engine files, real
  per-assertion failure messages).
- [ ] **S4 — CI.** GitHub Actions: Linux (clang + libc++, vcpkg binary cache),
  Windows (MSVC), macOS (MoltenVK). Builds, runs S3, uploads failure logs.
- [ ] **S5 — Sanitizers + validation gates.** ASan/UBSan preset; CI fails on
  any Vulkan validation error or sanitizer report.
- [ ] **S6 — Logging.** Replace ad-hoc `fprintf` with a logging layer
  (spdlog per CLAUDE.md): levels, categories, file sink, in-memory ring buffer
  the editor console and the MCP debugger read.
- [ ] **S7 — Decompose `main.cpp`.** The 3.6k-line frame loop becomes
  `Application` (window, device, lifecycle), `FrameRenderer` (graph build +
  submission), `EditorBridge` (editor requests) and `RuntimeServices`
  (terrain streaming, play mode, networking). Behaviour-preserving.
- [ ] **S8 — Split oversized files.** Enforce the file-size rule in
  CLAUDE.md: `gltf_loader.cpp` (validation / mesh / material / skin /
  animation / scene assembly), and any file past ~1000 lines. Next:
  `src/scene/component_json.cpp` (1076 lines after the #93 train and R22.1, past the limit already;
  master alone was 1061): move per-component codecs into their own files
  as `world_clock_json.cpp` / `component_json_animation.cpp` do.
- [x] **S10 — Look-target CI.** Every CI screenshot scene has a look target
  (`tests/looks/<scene>.json`): global statistics with bands (luminance
  mean / median / percentiles, clipped and crushed shares, contrast,
  chroma, noise), named regions with colour (CIEDE2000), hue, luminance and
  speckle expectations, relations between regions, and a perceptual budget
  (FLIP) against a blessed reference image kept on the `ci-screenshots`
  branch. One generic checker (`scripts/look_targets.py`) runs on the
  rendered PNGs in CI, the per-scene capture flags migrate into targets,
  and `--bless` rewrites a target from a run. Seeded for every scene from
  two master runs; key scenes tightened by hand (#321).
  - [ ] **S10.4 — The last capture flags.** Once #285 (`--red-excess`) and
    #292 (`--standing-water`) land, turn their flags and mountain-forest's
    snow-cap flag into target regions and relations, retire the rows'
    `checks` (`scripts/screenshots/<scene>.json`, #369), and bless `gi-room` from a
    good run with hand-set `chroma` / `p5_luma` invariants so a re-bless
    cannot drift into the washed-out look.
- [ ] **S11 — Real-GPU testing** *(owner, 2026-12-02: Modal credits, $30
  total cap)*. CI runs only lavapipe, which executes in submission order and
  hides synchronisation and precision bugs. The first L4 run found 16
  NVIDIA-only failures with validation clean.
  - [ ] **S11.1 — Modal GPU runner** (#387). CI packs the test bundle, and
    `tools/modal/gpu_tests.py` runs it on an ephemeral L4/A10G behind a
    billing-report cost guard.
  - [ ] **S11.2 — NVIDIA-only failures.** #389 GI occlusion (high), #388 night
    IBL, #390 instance LOD, #391 cloud-noise bake, #392 terrain height, #393
    PBR blue, #237 half-float ULPs.
  - [x] **S11.3 — Headless present mode (#394).** `QUAT_HEADLESS=1`: a
    surface-less device and an offscreen "virtual swapchain" behind a
    `PresentTarget` interface shared with the window `Swapchain` (same
    formats, usage, frames in flight and synchronisation), so the game,
    screenshots and remote control (`profile_capture`) run on GPUs with no
    presentable surface and without Xvfb. Frames byte-identical to the
    windowed path on lavapipe (CI's headless check); one headless frame and
    one scene capture proven on a Modal L4. Follow-ups: switch the
    screenshot jobs to headless; a runner mode that drives remote control
    on Modal (`profile_capture` on the A10G).
  - [ ] **S11.5 — Fast PR feedback** *(owner, 2026-12-02: "don't want to
    wait 60 mins for a PR"; top priority with S11.3)*. Three steps:
    1. PR screenshots in three shards, with a tighter render classifier so
       tool, docs and CI-only PRs skip them.
    2. **Owner's choice (2026-12-02): CI's screenshot job runs on a Modal
       GPU instead of GitHub's CPU runners.** Phase A: the GPU test suite
       on a Modal L4 in CI now. Phase B: the screenshot suite once S11.3
       lands, with GPU-blessed references (the owner approves the re-bless).
       **Owner's allocation (2026-12-02): the merge queue, master pushes and
       manual runs only; pull requests keep lavapipe** and start no Modal
       job. The token is in Actions secrets. The cost guard (lease admission
       over Modal's app list, a token bucket refilling ≈ $0.83/day, the $25
       monthly cap) falls back to lavapipe, so budget never blocks a merge.
    3. Lavapipe screenshots drop to a small sanity subset on PRs.
  - [x] **S11.6 — Frame-sequence capture** (#455's wind video). `QUAT_SCREENSHOT_SEQUENCE=<first>:<last>`
    with a `QUAT_SCREENSHOT=out/frame_%05d.ppm` pattern writes every frame of the range
    from a readback ring that never stalls the GPU per frame (`src/app/capture_sequence.hpp`);
    frame k equals the single capture of frame k. Works wherever a run renders, so it needs
    no window once S11.3 lands. The remote `view.screenshot` stays one image per call (see
    the PR for why, and the follow-up issue).
  - [ ] **S11.4 — Synchronisation validation in CI.** Run the GPU tests with
    the validation layer's synchronization validation on lavapipe, so
    hazards fail before they reach real hardware.

## A — AI tooling: MCP server in Rust

Language models drive the engine through the Model Context Protocol: a Rust
MCP server (`tools/quat-mcp`) speaks MCP over stdio to the client and
JSON-RPC over loopback TCP to the engine.

- [x] **A1 — Remote-control transport.** `engine_remote`: loopback JSON-RPC 2.0,
  newline-delimited, token auth, poll-driven on the main thread, deferred
  replies. `QUAT_REMOTE=<port>`, `QUAT_REMOTE_TOKEN`. *(implemented, awaiting
  full-build verification)*
- [x] **A2 — World commands.** Entity create/update/destroy/reparent/list/get,
  every component through one shared JSON codec (also used by scene files),
  the data-driven `Primitive` component (shapes + PBR material, serialized),
  sun/sky/clouds, terrain, ground-height queries, batched commands with
  back-references.
- [x] **A3 — Frame services.** Viewport screenshots (PNG, non-stalling GPU
  readback), camera get/set/frame, glTF spawn, play/stop, save/load (paths
  confined to the project), navmesh bake.
- [x] **A4 — `quat-mcp` server.** rmcp-based, typed tool schemas, screenshots
  as MCP image content, reconnect handling, tests against a mock engine,
  setup docs for Claude Code / Claude Desktop.
- [x] **A4.1 — `quat-mcp` idiom pass.** Model-facing text moved to Markdown
  under `content/` (tool descriptions via `#[doc = include_str!]`, prompts as
  MiniJinja templates); `server.rs`/`client.rs` split by responsibility (one
  rmcp router per tool group); `clippy::pedantic` enforced.
- [x] **S9 — Conflict-resistant registration.** Every feature PR edits the
  same central lists (top-level `CMakeLists.txt` source lists, the
  component table in `component_json.cpp`, `remote_bridge` method wiring,
  quat-mcp `server/mod.rs` tool lists, `inspector.cpp`), so each merge
  forces the next 3–5 PRs to re-resolve them. Move to per-module
  `CMakeLists.txt` (`add_subdirectory` per `src/<module>`), a component
  registry built from per-component registration files, remote method
  tables registered per module, quat-mcp tools grouped by module with one
  router merge line each, and per-component inspector files.
  *Done:* generated registration tables (`cmake/QuatRegistration.cmake`)
  for codec components, remote command modules and Inspector sections;
  `component_json.cpp` is a dispatcher over `ComponentRegistry` (#112);
  quat-mcp `tool_groups!` / `param_groups!`. See docs/DEVELOPMENT.md,
  "Adding features without central lists".
  - [x] **S9.7 — The last two central lists.**
    - [x] S9.7.1: the Lua API registers its groups from `src/script/api/`
      (one file per global table, a generated group table); `script_runtime.cpp`
      no longer lists them. Groups are independent and expose distinct
      names (`ScriptApiGroups` tests).
    - [x] S9.7.2: Play / Stop snapshots through copy hooks on the component
      codec, replacing the hand-kept `SnapshotComponents` list
      (`engine/scene/scene_snapshot.hpp`); CameraRig, CameraRigInput and the
      weather context round-trip, and the registry refuses a codec without
      the hooks (`SnapshotHooks` tests).
- [ ] **A5 — Debugging tools.** Log tail + filters (S6), Vulkan validation
  messages, frame/GPU timings, pause / single-step / time scale, entity watch,
  physics raycasts and contact queries, navmesh path queries.
- [ ] **A6 — Shader authoring.** Create/edit material shaders (Slang modules
  implementing the material interface), compile with diagnostics returned to
  the model, hot-swap (needs R2).
  - [ ] A6 follow-up: `shadow` and `forward` variants in
    `material_shaders::variants` — shadow casting that evaluates the material
    and honours its alpha cutout (today shadows use the mesh's silhouette),
    and alpha-blended material shaders in the transparent pass.
- [ ] **A7 — Behaviour authoring.** Build and edit behaviour graphs (G2) by
  tool call, with validation errors returned as data.
- [ ] **A8 — Live tuning.** Every renderer / post-process / material
  parameter readable and writable over the remote API and MCP from one
  settings model the editor also edits (schema with ranges and units),
  saved with the scene; a `tune_look` workflow prompt.
- [x] **A9 — World-building ergonomics** (from MCP world-building sessions,
  issues #37–#42): scene-derived camera clip planes (+ `camera.set`
  near/far/cut); shading-only terrain edits without regeneration;
  batch-consistent `world.ground_height` + `terrain.status`; entity world
  bounds + `world.place_on_ground`; screenshots from an explicit camera
  (a one-frame camera swap that leaves the viewport camera untouched — the
  renderer has a single view); `asset_search` / `asset_fetch` for CC0 Poly
  Haven models (licence recorded, cooked with R17's `quat-cook` when
  installed).
- [ ] **A10 — Gameplay control** (design:
  [`docs/research/mcp-gameplay-control.md`](docs/research/mcp-gameplay-control.md)).
  Runtime control of a playing game over remote + MCP, all mutations
  reverted by Stop:
  - **A10.1 Physics** *(L)*: engine event ring (`events.poll`: contacts,
    triggers, script errors, sim state, scene changes); body velocities,
    impulses / forces, one gravity setting (Jolt + characters, saved with the
    scene), overlap / shape-cast / all-hits queries, current contacts;
    rigidbody friction / restitution / damping / CCD / axis locks; a `joint`
    component on Jolt constraints (motors, limits, break force);
    `character.move`.
    Landed (`feat/a10-physics-control`, fixes #47 #48): the event ring with
    contact / trigger events (`events.poll`), `physics.get/set/apply`,
    gravity, `raycast_all` / `overlap` / `shape_cast`, friction /
    restitution / gravity factor / damping, the `joint` component (fixed,
    point, hinge, slider, distance; limits, motors), `character.move`, the
    quat-mcp tools. Scene-change events landed with A11.2. Still open:
    script-error / sim-state events, `physics.contacts` (current contacts), CCD and axis locks, joint
    break force.
  - **A10.2 Behaviour runtime** *(M)*: a blackboard (component, `bb_*`
    leaves, Lua access); `bt.blackboard.*`, per-tick trace, breakpoints that
    pause the sim clock, forced leaf results.
  - **A10.3 Script runtime** *(M, needs G7/#22)*: list instances with
    errors and timings, inspect `self`, call exported functions, sandboxed
    `eval` (same limits, captured output), restart, binding reflection.
  - **A10.4 Play-mode control** *(M–L)*: checkpoints (ECS + Jolt
    `StateRecorder`) with a determinism test, `sim.state`, `sim.run_until`
    (event / watch / log conditions), `input.inject` into the G7 input
    sampler, `camera.view`.
  - **A10.5** *(S each)*: animation state-machine params, audio bus mix,
    particle bursts, editor selection.
- [ ] **A11 — MCP protocol upgrades** *(M–L)*: target MCP **2026-07-28**
  (rmcp 3.12), still serving 2025-11-25 clients over `initialize`. Roots /
  sampling / logging stay unused (deprecated in 2026-07-28). Three PRs:
  - [x] **A11.1 Tool surface.** Annotation audit (one per-tool policy table,
    a rule test, `anthropic/maxResultSizeChars` on large results);
    structured output (`outputSchema` + `structuredContent`) for stable
    tools; resources, resource templates, resource links and completions;
    elicitation confirms for destructive tools (MRTR on 2026-07-28,
    `elicitation/create` on 2025-11-25, `confirm: true` fallback); icons;
    the end-to-end suite run on both protocol versions.
  - [x] **A11.2 Subscriptions** over the A10.1 event ring: scene-change
    events in the engine (`SceneChangeLog`: entity created / destroyed,
    component changed, scene loaded, selection, script / shader changes;
    coalesced per frame, bounded), and resource updates for subscribed
    `quat://` resources driven by them, rate limited (legacy
    `resources/subscribe` + `subscriptions/listen`, `list_changed` for the
    listed scripts and shaders).
    - [x] **A11.2.1 Season transitions** (#206): the season system reports
      its discrete transitions (season, year, local day, weather period) to
      the change log; its continuous ticks stay unreported.
  - [ ] **A11.3 Jobs.** Engine `jobs.*` (list / get / cancel, progress) over
    the existing background work (`project.build`, `profile.capture`, nav
    bake), mapped to MCP tasks (SEP-2663) and progress notifications.
    Waits for the engine `jobs.*` API, which does not exist yet: that API
    is the first part of this item.
- [ ] **A12 — Skills** *(M)*: quat-3d workflows as Agent Skills
  (research: [`docs/research/mcp-skills.md`](docs/research/mcp-skills.md)).
  - [x] **A12.1 Skills, serving, plugin.** `tools/quat-mcp/content/skills/`
    (build-level, tune-look, debug-physics-glitch, write-gameplay-script,
    design-npc-behaviour, author-material-shader, playtest, plus
    inspect-scene and debug-session from the old prompts), served over MCP
    with the skills extension (SEP-2640, rmcp 3.12), rendered as the MCP
    prompts (replacing `content/prompts/`), packaged as a Claude Code plugin
    (`tools/quat-mcp/plugin/`) + marketplace (`.claude-plugin/`); sync tests
    keep skills, tool names, resources, prompts and the plugin copy
    consistent. Built on the tools on the base branch (A5, A6, A7, A8, A9,
    G7): author-material-shader covers factors and A6 Slang material
    shaders (it replaces the `write_material_shader` prompt). The plugin
    runs a source build or the quat-mcp bundled in a release (P4,
    `project_root` option = the release's data folder).
  - [ ] **A12.2 Skills follow their tools.** Extend the skills as the tools
    they need land: debug-physics-glitch with A10.1 physics control (#54: velocities,
    contacts, events), playtest with A10.4 (`input.inject`,
    `sim.run_until`) and R4 profiling (`profile_*`).

- [ ] **A14 — Comprehensive MCP: debug and editing** *(owner, 2026-12-01: the
  engine's edge is "a good comprehensive MCP that has debug capabilities as well
  as editing capabilities", together with G21's RTS blocks)*. One worker closes
  gaps continuously, by priority, alongside feature work. The gap list comes from
  the 2026-12-01 coverage audit (`docs/mcp-coverage.md`), and every gap has its
  own issue. The per-PR parity rule (CLAUDE.md) still applies to new features.
  - [ ] **A14.1 Parity gaps.** The audit found strict parity almost complete
    (132 typed tools; every remote method and codec reachable). What remains:
    overlays in screenshots (#277), the game camera, teleport and model
    reload (#305, #309), viewport picking and skeleton pose (#333).
  - [ ] **A14.2 Debugging.** Physics, nav and AI debug draw visible to
    screenshots (#277). Lua error stacks with breakpoints and watches.
    Per-entity event traces. Frame stepping while paused. Entity queries by
    component or predicate. World-state diffs between two moments. Crash and
    assert report retrieval. Builds on A5. Issues: #326 query, #327 Lua
    inspect/eval, #328 snapshot/diff, #329 crash reports, #330 trace,
    #331 Lua breakpoints, #332 GPU capture.
  - [ ] **A14.3 Editing.** Undo and redo over MCP (E1), multi-entity
    transactions (#334), prefabs (E3), animation state machines and audio
    buses (#336), input maps, `game.json` and data files (#335).
  - [ ] **A14.4 RTS tools** (with G21): spawn and command many units, query
    the selection, crowd and flow-field debug views, fog-of-war view,
    deterministic record and replay (#337).

## R — Rendering & performance

- [ ] **R1 — Async asset loading.** Thread-pool loads, `is_ready()` handles,
  fallback assets while loading, upload queue budgeted per frame.
- [x] **R2 — Shader hot reload.** File watcher → `slangc` → pipeline recreation
  on the next frame; compile errors surfaced, old pipeline kept on failure.
- [ ] **R3 — Asset hot reload.** Meshes/textures re-imported on change.
- [x] **R4 — Profiling.** *(owner request: "no prod engine could be taken
  seriously without it; the MCP should be able to query it")* Instrumentation
  is central (graph executor, system calls, frame loop), not sprinkled.
  - **R4.1 Profiling facade + Tracy.** `tracy` from vcpkg (overlay port:
    on demand, loopback-only listener) behind `ENGINE_PROFILE` (default ON
    for Debug / RelWithDebInfo, OFF for Release unless asked). One public
    header of macros (`QUAT_ZONE*`, `QUAT_FRAME_MARK`, `QUAT_PLOT`,
    `QUAT_THREAD_NAME`) feeding Tracy and the built-in profiler; Tracy
    headers stay out of every other header. Named main / worker / loader
    threads; one zone per render-graph pass, per scene system, and for the
    physics step, nav, scripting, audio, remote poll, editor and asset
    upload; plots for draws, instances, triangles and VMA budget / usage.
  - **R4.2 GPU zones + built-in frame profiler.** Per-pass GPU timing from a
    timestamp query pool per frame in flight (`vkCmdWriteTimestamp2`, read
    back a frame later without stalling, availability-checked, honouring
    `timestampValidBits` / `timestampPeriod`, disabled gracefully without
    timestamps); TracyVkContext (calibrated where the device offers it)
    when Tracy is on. Allocation-free per-frame scope ring; rolling avg /
    p50 / p95 / max per pass and system (CPU and GPU) and per frame (CPU,
    GPU, present wait) over 240 frames; editor Profiler panel (frame graph,
    sortable CPU vs GPU table).
  - **R4.3 Remote commands.** `profile.frame`, `profile.capture` (async over
    frames; `profile.result {id}`: top zones by total and p95, spikes over a
    budget with their worst zones, per-frame totals), `profile.counters`,
    `profile.reset`; bounded inputs, compact replies.
  - **R4.4 MCP.** `profile_frame`, `profile_capture` (starts, then polls
    with bounded waiting), `profile_counters`; a "find a performance
    problem" workflow prompt.
- [ ] **R4.5 — Data-oriented CPU pass** *(after R4; benchmark-gated: each
  change is kept only when an R4 capture or a benchmark shows a win)*:
  a per-frame linear / arena allocator in core; hot / cold splitting of
  components (strings, vectors and `shared_ptr` out of hot components such
  as `MeshSource`, `BehaviorTree`, `NavAgent`, `FootIK`; names resolved to
  indices at load); a compact TRS local transform and a parent-first
  hierarchy sweep; an `entt::group` for render extraction; cache-line
  padding of per-thread data; a glm SIMD trial behind the layout
  `static_assert`s.
- [ ] **R5 — GPU-driven rendering.** Bindless materials, one indirect draw per
  pass, instance data in storage buffers.
- [ ] **R6 — GPU culling.** Frustum + Hi-Z occlusion culling in compute.
- [ ] **R7 — Shader graph runtime.** Node graph → generated Slang module
  implementing the material interface (no `#ifdef` variants).
- [ ] **R9 — Instanced rendering (trees, rocks, grass).**
  - ✅ **R9.1 Instanced draws.** (cycle 1) The renderer batches identical mesh+material
    draws into one instanced draw; shaders read per-instance transforms
    through a buffer device address (GBuffer + shadow passes), deriving the
    normal matrix per instance (fixes audit A13). Existing per-entity
    MeshRenderers are batched automatically.
  - ✅ **R9.2 `InstancedMesh` + `Scatter`.** (cycle 2) One entity carries thousands of
    placements; seeded procedural scattering on terrain (density, slope /
    height limits, scale/rotation jitter) for trees and rocks. Serialized,
    inspector + remote/MCP editable.
  - **R9.3 GPU grass.** Compute-generated, wind-animated grass blades around
    the camera (the standard approach for dense ground cover).
  - **R9.4 Instance culling + LOD.** GPU frustum/occlusion culling per
    instance (with R6) and distance fade / LOD selection.
    - [x] R9.4.1 Per-view GPU instance culling: a compute pass culls the
      frame's instanced draw lists per view (camera; each sun cascade
      against its light-space volume extruded toward the sun by the caster
      reach, and to the casters whose shadow can reach the camera slice the
      cascade shades) into compacted visible lists + indexed indirect commands
      (draw-indirect-count where offered, direct fallback without
      drawIndirectFirstInstance); the GBuffer and shadow passes draw from
      them. Shadow savings: a projected-size cull for casters
      (`shadows.caster_min_texels`) and a per-model caster distance
      (`instanced_mesh.shadow_distance`). CPU reference + GPU tests.
    - [x] R9.4.2 Instance LOD: screen-size selection in the GPU cull
      (camera: projected sphere; cascades: texels against the render
      height) with a hysteresis band over a persistent per-instance history
      (stable slots per InstancedMesh placement) and a dithered crossfade in
      the GBuffer (complementary IGN masks, solid / fading buckets drawn with
      plain / dithered pipelines), from R17.1's mesh LODs; `lod.*` render
      settings, `shadows.lod_bias` and `instanced_mesh.lod_bias`; the same
      dithered fade over the last metres of `shadow_distance` (10 %, at least
      1 m), which used to cut shadows off abruptly.
    - [ ] R9.4.3 Two-pass Hi-Z occlusion culling for the main view (Haar &
      Aaltonen 2015) on R12's pyramid (shared with R6).
    - [ ] R9.4.4 Far-cascade caching / staggered updates, if correct with
      moving casters.
  - ✅ **R9.5 Placement along curves, on surfaces, masks and brushes**
    (design: [`docs/design/cozy-builder.md` §4.5](docs/design/cozy-builder.md#45-placement-along-curves-on-surfaces-and-brushes-r95)).
    Scatter domains beyond rect / circle: along a G18 spline or curve
    network (1D spacing with jitter, bands across the curve, tangent / normal
    alignment), on mesh surfaces (area-weighted triangle sampling with
    normal filters, `DynamicMesh` included); inclusion / exclusion masks
    (distance to curves, polygons, volumes; G19 paint channels); a
    `ScatterBrush` of replayable add / erase strokes, each seeded, so undo
    is popping a stroke. Deterministic as R9.2. *(needs G18.1, G19.1 for
    paint masks)* Done: `docs/scatter.md`; bit-identical on every platform.
    The paint-mask input (`ScatterGround::paint`) and the surface resolver
    (`ScatterSources::mesh`, for `DynamicMesh` ids) are in place; G19.1 and
    R23.2 wire them to their stores when they land (`RemoteBridge`).
    Raycast projection onto colliders (design §4.5) is not part of it.
- [ ] **R10 — GPU compute migration.** Move data-parallel work to compute
  passes (CLAUDE.md "GPU compute first"):
  - ✅ **R10.1 Clustered light culling on the GPU.** (cycle 1) Phase 7.2 shipped a flat
    per-pixel loop over every point light (max 64) — no clustering. A
    compute pass bins lights into view-space clusters (froxels); deferred
    lighting and the forward transparent pass read only their cluster's
    list; thousands of lights; spot lights fit the same path.
  - **R10.2 GPU terrain synthesis.** FBM + domain warp in compute (seconds
    → milliseconds per tile), GPU erosion; the deterministic CPU generator
    stays as the reference for seams, physics and tests (read back async).
  - **R10.3 GPU particles.** Compute-simulated emitters (spawn, integrate,
    collide with depth, sort) drawn instanced.
  - **R10.4** GPU instance/occlusion culling — tracked as R6 + R9.4.
- [ ] **R8 — Image quality.** GTAO, screen-space reflections, contact shadows,
  optional ray-traced shadows/AO, CUBICSPLINE animation interpolation.

- [ ] **R11 — Velocity + upscalers.** Complete per-object velocity buffer
  (skinned previous positions, instances, wind offsets, particles), reactive
  mask and one jitter contract feeding TAA and a single upscaler interface;
  FSR 2/3.1 first (MIT, runs on MoltenVK), then DLSS / XeSS / FSR 4.1 plugins
  on Windows/Linux. *(tech radar: quick win)*
- [ ] **R12 — Shadows + AO foundation.** Hi-Z depth pyramid (shared with R6),
  4-cascade CSM with GPU depth bounds and texel snapping, XeGTAO port with
  bent normals → visibility-bitmask SSILVB, contact shadows, then stochastic
  SSR. Supersedes the AO/SSR/contact-shadow parts of R8. *(quick win)*
  - [x] R12.11 Materials in the depth / shadow passes: glTF `MASK` alpha test
    (GBuffer + CSM casters, separate pipelines so opaque keeps early-Z,
    coverage-preserving alpha mips), translucent (coloured) shadows for
    transmissive / blended casters (#35, #23, #62).
  - [x] R12.12 Contact shadows: per-surface depth reconstruction (nearest
    texel along its own plane, neighbours chosen by second difference), so
    the march never hits a phantom surface interpolated across a silhouette
    (#86).
  - [ ] R12.13 Depth-slope prepass for contact shadows: a compute pass writes
    each texel's selected `depth_slope` (x/y) once, so a march step costs
    2 plain loads (depth + slope) instead of 2 gathers plus up to 4
    divergent loads; GTAO could reuse it for depth-derived normals.
- [ ] **R13 — Weather + wind.** One `WeatherState` (ECS singleton, Lua + MCP
  `set_weather`) driving a global wind field (grass, foliage, cloth, particles,
  ocean, clouds), wetness/snow layers, rain with an occlusion map, cloud
  shadows; then froxel volumetric fog + local fog volumes (on R10.1's
  clusters) and a 2.5D volumetric cloud layer. *(quick win → medium)*
  - [x] **R13.1 Weather + wind foundation.** One `WeatherState` singleton
    component (wind direction / speed / gustiness / turbulence, cloud
    cover, precipitation intensity + type, surface wetness, snow
    accumulation, temperature) with an A8-style field table driving the
    component codec (scene files), remote `weather.get` / `weather.set`,
    the quat-mcp tools and the editor's Renderer panel. A global wind field
    computed on the GPU (advected gust fronts + turbulence around the
    camera) that grass samples, with a CPU reference
    (`weather::wind_at`) for tests, physics and audio; clouds advect with
    it and take their cover from the weather. Wet surfaces (Lagarde's
    porosity-driven darkening / roughness and puddles on flat ground),
    snow accumulation on upward-facing surfaces (normal + height, lowering
    the terrain's snowline) and cloud shadows on the sun (a cloud shadow
    map computed on the GPU), composed with R12's CSM, all in the deferred lighting path through Slang interfaces.
  - [x] **R13.2 Precipitation.** Rain / snow particles with an occlusion
    (rain-shadow) map, wind on particles, Lua `set_weather`, splashes and
    ripples, lightning. *(after R10.3 GPU particles and G7 Lua)* Also:
    weather transitions (eased changes), and with them anchor the wind
    lattice to the advected air: today a heading change rotates the gust /
    swirl lattices about the world origin, so far from it the gust fronts
    sweep sideways (integrate a 2D displacement in `WindAdvection` and keep
    the along / across anisotropy local). Done: a camera-anchored toroidal
    volume (near + mid layers) simulated in compute, Garg & Nayar streaks,
    tumbling flakes, sleet from Dai's phase split, Tatarchuk's rain-occlusion
    map (particles, wetness, puddles and snow stay out from under cover),
    stateless splashes / snow puffs, puddle ripples, far sheets + haze,
    Reed & Wyvill bolts with a flash through the lighting and thunder, eased
    `WeatherTransition`s, Lua `weather.set` / remote `weather.strike` / MCP,
    the `precipitation` render settings and per-camera `precipitation_view`;
    the gust lattice is anchored to the advected air and cross-faded on
    turns.
    - [ ] **R13.2.1 Precipitation cost and cover history** (review of #169).
      (a) Light each particle once: compute its radiance and occlusion in
      `simulate_main` (or a parallel buffer) instead of in all six vertices
      of its quad, and draw indexed 4-vertex quads; measure the draw, the
      simulation and the 512² occlusion pass on real GPUs (a discrete GPU
      and Apple silicon) against the 0.8 ms budget in
      `precipitation_pass.hpp`. (b) A persistent, camera-scrolled
      world-space cover / accumulation texture: integrate exposure × rate
      with R13.1's wetting and drying time constants, so dry patches keep
      their history when the wind turns, covered ground stays dry while
      precipitation is disabled, and the map need not render once rain has
      stopped (Ohlsson & Seipel 2004's accumulation buffer; shared with
      R25.3's snow masks). (c) The occlusion map covers ±48 m: mid-layer
      particles beyond it are never under cover. Grow it, or cascade it.
      *(needs R13.2)*
  - [x] **R13.3 Volumetrics.** Froxel volumetric fog + local fog volumes
    (Wronski 2014; Hillaire 2015): exponential height fog and box /
    ellipsoid `FogVolume`s voxelised into a 160x90x64 froxel grid, lit by
    the sun through the CSM and the cloud shadow map, by R10.1's clustered
    point / spot lights (each froxel reads its cluster's light list) and
    the sky's ambient, temporally filtered and integrated
    energy-conservingly; the analytic height fog continues it beyond the
    grid's range; Hillaire 2020's aerial perspective volume on opaque
    pixels and clouds; the `fog_volume` codec, Inspector and remote/MCP
    docs. Volumes are frustum- and range-culled on the CPU (the nearest 256
    kept) and binned on the GPU into R10.1's clustered grid
    (`fog_volume_cull.slang`, #212), so a froxel tests only its cluster's
    volumes. Transparents and particles read the fog and aerial perspective
    since #178 (R27.4).
  - [x] **R13.4 Volumetric clouds v2** *(owner request: "clouds are nice but
    would like them to be better")*: Nubis-style (Schneider 2015 / 2017)
    weather-driven coverage and type, Perlin-Worley base + curl-distorted
    Worley detail baked by compute, a cirrus layer; Hillaire 2016's
    energy-conserving lighting with two-stream multiple scattering (R13.4.11;
    Wrenninge's octaves before it, now only the shadow map's softening),
    sun and moon (R22.1 SkyState) through the transmittance LUT; quarter
    resolution with temporal reprojection; cloud shadows and aerial
    perspective from the same model; the IBL probe bakes the same clouds.
    - [x] **R13.4.11 Clouds v2 look pass** (#157, #212, #223, #246, #310,
      #341, #343): 16-bit noise (the #223 streaks); per-type height
      gradients, erosion in shape units and Nubis's in-scatter probability
      (Schneider 2015 / 2017); precipitation sets a cover floor, deepens and
      darkens the deck, and the air under the layer is in its shadow (#246);
      light-march samples at independent golden-ratio offsets (the #310
      specks); two-stream multiple scattering, both streams inside the
      cloud (Stephens, AT622 sec. 15), so thick decks are grey, night clouds
      lit and cumulus white on top and grey below (#341, #343); capture
      checks on the overcast deck and the night sky.
- [ ] **R14 — Foliage.** Main + detail wind bending, two-sided foliage shading
  model ID in the GBuffer, hashed alpha (coverage-preserving mips: R12.11), GPU
  instance cull + LOD cross-fade (with R9.4), octahedral impostors, GPU
  density placement from R10.2 terrain maps with **biome recipes authored
  over MCP**. *(quick win → medium)*
  - [x] **R14.1 Wet ground** (#255, #202): rain water stands where the
    terrain gathers it (R26.1 concavity + flow on the nearest four tiles,
    fading into the R13.1 noise field toward the edge of their reach) and
    grass gives way to it, both judged by one shared module
    (`lib/standing_water.slang`) on the same geometric normal. A GBuffer pass
    (`WeatherGBufferPass`) writes the wet surface before GTAO and SSR, so
    puddles mirror the scene around them (Lagarde 2013, "Water drop 2b /
    3b"); still water takes its own specular occlusion (Lagarde & de
    Rousiers 2014). No new MCP knob: the weather tools drive wetness and the
    puddle level follows. Placed meshes keep the noise field (a concavity
    bake from the rain-occlusion map is a follow-up).
  - [x] **R14.2 Foliage wind and shading.** Main + detail wind bending after
    Sousa (GPU Gems 3 ch. 16): a cantilever main bend with length
    preservation, drag ~ speed² and a natural-frequency sway (Zioma, GPU
    Gems 3 ch. 6), then branch and leaf-edge flutter phased by continuous
    object-space fields (no vertex colours); detail motion ships off
    (`foliage.detail_scale` 0) until #584 bakes per-card pivots and phases. A compute pass
    (`FoliageWindPass`) evaluates the R13.1 field at every bending
    instance's root, this frame and last, so bark and leaves bend alike; the
    GBuffer, shadow casters and pick apply `lib/foliage_wind.slang` (CPU twin
    `foliage_wind.hpp`), the velocity target uses last frame's model, wind and
    time, LOD crossfade halves share the draw's record, and culling bounds
    are padded by the reach. A two-sided foliage shading-model ID in the
    GBuffer (`lib/shading_model.slang`: the clearcoat target widened to
    RGBA8 as the shading-model target, a = model, foliage's lobe and canopy
    extinction in rgb; the albedo and material alphas stay R28's) with
    thin-translucency back lighting: McAuley's energy-conserving wrap and a
    normalised Henyey–Greenstein forward lobe; grass shades with it. Hashed
    alpha (R26.3) keeps its coverage under the bend (object-space domain).
    Authored in glTF extras `quat_foliage` (the generated trees carry it),
    tuned by material override fields, `instanced_mesh.wind_scale` and the
    `foliage` render settings, all over remote / MCP. Crown shells (a
    material's `canopy_extinction` > 0) are lit
    from behind through their thickness: Beer–Lambert over the sun shadow
    map's light depth minus first-caster depth (Dachsbacher & Stamminger
    2003, Jimenez et al. 2010; `csm_transmittance`), extinction = G × leaf
    area density (Ross 1981). `foliage-backlit` / `foliage-frontlit` CI rows.
  - [ ] **R14.3 Octahedral impostors** (Brucks 2018) for the far field,
    crossfading from the last mesh LOD and bending with the same wind.
  - [x] **R14.4 GPU density placement** from R10.2 terrain maps with
    **biome recipes authored over MCP**. A `biome` component on the terrain
    lists recipes (model, density, min spacing; rules over height, slope,
    aspect, an aspect-shifted tree line and the vista erosion fields; a
    clustering noise). Candidates sit on a world-space jittered lattice
    hashed by pcg4d (Cook 1986, Jarzynski & Olano 2020) and are kept by a
    density compare (van Muijden 2017), so tiles meet without seams and
    streaming never moves a placement. Three PRs: (1) the recipe model,
    codec, inspector, `biome.preview` / `biome_preview` and the
    deterministic CPU reference; (2) the GPU `biome_place` pass with
    per-(tile, recipe) pools under a stated memory budget, budgeted per
    frame like terrain synthesis, tested against the CPU reference; (3)
    instance culling from GPU counts, with LOD, shadows, wind and picking,
    and a screenshot row, split in two: (3a) a device-local draw arena of
    InstanceData expanded once per placed block, drawn as GPU-sourced
    instanced draws (culling, LOD, shadows, static velocity) under an arena
    budget the planner charges per model part (render setting
    `biome.arena_instances`), with `biome.status` arena fields; (3b) wind
    and picking over the arena's ranges, and the screenshot row. Before the
    arena default grows much past 512K, make the cull's `scan_main` a
    two-level scan: it walks one draw's chunks serially, and one recipe part
    can reach 8k+ chunks. Recipes compete by priority: a candidate inside
    the clearance (canopy radius, ≤ 3 cells) of a higher-priority candidate
    that passes its own rules is rejected. The test is non-transitive, so it
    reaches one clearance and reads the neighbour tile that holds the
    competitor: exact across tile edges; candidates whose competitor's tile
    is not resident stay pending. Soil depth is R27.6.
  - [ ] **R14.5 Thick-canopy refinements** (the shadow-map thickness itself
    shipped in R14.2): count only canopy casters in the thickness (a
    first-canopy-caster depth beside the opaque one, so a thin wall in front
    of a crown does not leak light), and tint light crossing several leaf
    layers (spectral extinction: deep in a crown the sun turns greener).
- [ ] **R15 — Global illumination tiers.** One world-space radiance-cache
  interface with pluggable tracers: probe volume (tier 0), compute SDF tracer
  à la AMD Brixelizer GI (tier 1, runs on macOS), `VK_KHR_ray_query` tracer +
  denoiser on RT GPUs (tier 2), ReSTIR / path tracing long-term. Needs R12.
  - [x] **R15.1 Tier 0: probe volume + voxel tracer.** The tracer-agnostic
    radiance-cache interface (`RadianceTracer`, Slang `IRadianceCache`), a
    DDGI probe volume (camera-centred, scrolling, up to 3 cascades,
    relocation and classification, amortised updates) and the tier-0 voxel
    tracer (compute voxelisation of meshes, instances, skinned meshes and
    terrain tiles; 3D-DDA through the voxel cascade; terrain march beyond).
    GI replaces the IBL / flat diffuse irradiance and normalises the
    environment's specular; `gi` render settings + MCP; `gi-room` CI scene.
    Off by default.
  - [ ] **R15.2 Tier-0 follow-ups.** Toroidal voxel-volume scrolling (only
    the entering slab re-voxelises; #344). Terrain albedo from the material
    layers (today a constant). GI for transparents, particles, fog and the
    ocean (they read the IBL irradiance, and their environment specular is
    not normalised). Cloud shadows on the sun at ray hits. A sky-visibility
    estimate for ray hits beyond every cascade level's probes (their bounce
    is the open sky today). Real-GPU timings (desktop, Apple silicon) and
    any budget work they call for.
    - [x] **R15.2.1 GI for the forward passes.** Transparents, the ocean and
      precipitation read the cache's irradiance and normalise their
      environment specular through one shared lookup (`lib/gi_lookup.slang`);
      froxel fog and lit particles read each probe's mean radiance (L0,
      `blend_ambient`; a particle's once per frame in the simulation, #495),
      interpolated between the lattice probes and weighted
      by DDGI's Chebyshev visibility from the point (so probes beyond a wall
      do not light the medium).
    - [x] **R15.2.2 Toroidal voxel scrolling** (#344), terrain tiles
      re-voxelised by footprint, instances culled to the rebuilt region.
    - [ ] **R15.2.3 Lighting at ray hits:** terrain albedo from the material
      layers, cloud shadows on the sun, sky visibility beyond the probes.
    - [ ] **R15.2.4 Real-GPU timings** and the budget work they call for.
    - [x] **R15.2.5 Probe spacing without per-scene tuning** (#442; options
      3 and 4 of the issue; the owner chose per-scene spacing first, with the
      rule of thumb and a warning, and this later). Adaptive spacing chosen
      from the voxel scene (the free height around the camera), probes added
      where the irradiance gradient is steep, or a lookup that accounts for
      the falloff (occlusion of the bounce at voxel hits, or per-probe
      irradiance gradients). **Done when** a room on the settings the engine
      picks without per-scene tuning reads within the gi-room test's bounds
      (0.75 to 1.33 of the path tracer) at
      `GpuGiRoom.IndirectLightMatchesAPathTracedReference`'s points, with the
      GI cost stated. #504 (the moment filtering residual under a thin roof) was
      fixed on its own (hit clamp, variance cap and light-bleeding reduction,
      #597); lobe width, octahedral bilinear and rays per frame stay here.
      **Done (PR #622):** `gi.probe_spacing_m` 0 (the default) is auto: the
      free height around the camera picks 0.5, 0.75, 1.0 or 1.5 m
      (`gi_auto_spacing.hpp`); gi-room reads within 0.75 to 1.33 on the
      engine's picks (defaults except the hysteresis, 0.84, the cache's settling
      time only). Cost, per cascade: 1.5 m 2048 probes, 1.0 m 2592, 0.75 m
      6336, 0.5 m 16384; at 3 cascades, 128 rays, update period 4 that is
      0.2, 0.25, 0.61 and 1.6 million rays a frame. The auto pick is held to
      6400 probes per cascade (0.5 m falls to 0.75 m, with a warning and
      `spacing_limited` in `render.gi.status`); a re-lattice builds the new
      atlases alongside and retires the old ones with the frames in flight.
      Corners below the probe spacing (0.2 m from two walls,
      1.7 of the path tracer) stay a known limit, guarded at 1.8: #625
      (v0.5.0).
- [ ] **R16 — Water.** FFT ocean (JONSWAP) with single-layer water shading and
  Jolt buoyancy from a deterministic CPU height reference; later heightfield /
  shallow-water local sims and rivers from R10.2 erosion flow. *(medium)*
  - [x] **R16.1 FFT ocean.** JONSWAP cascades simulated and shaded on the
    GPU, a deterministic CPU reference of the same waves (bit-identical on
    every platform), box-cell buoyancy; remote, Lua and MCP control (#282).
  - [x] **R16.2 Hull buoyancy.** Kerner's (2015) per-triangle model on the
    CPU reference: hulls from the collider (or a box) clipped at the
    per-vertex waterline, the exact hydrostatic integral per submerged
    triangle with its centre of pressure, pressure / suction drag and ITTC
    1957 skin friction, added mass carried by the solver (loads on deck
    float at the right draft) and implicit linear / angular drag;
    `ocean.buoyancy` (remote, Lua, MCP), an inspector readout and an
    `ocean-buoyancy` screenshot row.
  - [x] **R16.3 Wave-relative hydrodynamics.** Drag against the waves'
    orbital velocity (the analytic time derivative of the CPU reference's
    spectrum, Airy-decayed with depth), Kerner's slamming force, and hull
    wakes and foam fed into the ocean rendering. Split in two: R16.3a (the
    CPU hydrodynamics, #482) and R16.3b (the GPU interaction foam map,
    #483), which completes the item.
  - [ ] **R16.4 Local water simulation.** A heightfield / shallow-water sim
    around the camera with two-way coupling to floating bodies.
  - [ ] **R16.5 Rivers and lakes** from R10.2's erosion flow.
- [x] **R17 — Asset cooker formats.** KTX2 + Basis Universal textures,
  meshoptimizer codecs and quantisation. *(quick win)* Simplified mesh LODs
  were cut from R17 (no consumer yet) and moved to R17.1.
  - [x] **R17.1 Mesh LODs.** Cooker writes simplified index buffers
    (`meshopt_simplifyWithAttributes` with the normal stream), the loader
    validates and exposes them on `MeshAsset`, the renderer selects by
    screen size; round-trip test.
- [ ] **R18 — VFX graph (Niagara-class).** On R10.3's GPU particle core: a
  modular emitter model (spawn / init / update / render stages), a node
  graph compiled to Slang compute modules (shares R7's codegen), events
  between emitters, ribbons/trails, mesh particles, beams, GPU data
  interfaces (sample skeleton, mesh surface, terrain, depth/SDF, wind
  field), parameter collections, sub-UV + motion vectors, an editor graph
  (imgui-node-editor) with live preview, and MCP authoring of emitters.
  *(large; after R10.3, R7)*
- [ ] **R19 — Virtualized geometry (Nanite-class).** Cluster DAG built
  offline with meshoptimizer clusterlod (extends R17's cooker), page
  streaming, GPU-driven two-pass occlusion culling on R12's Hi-Z, a
  visibility buffer + material resolve pass, hardware raster through
  indirect draws (mesh shaders where `VK_EXT_mesh_shader` exists) plus a
  compute software rasteriser for sub-pixel triangles so every platform
  (MoltenVK included) has a path; foliage and instanced meshes first, then
  shadows (virtual shadow maps as a follow-up). *(very large; after R5, R6,
  R9.4)*
- [ ] **R20 — Cinematic camera + post stack.** A physical camera on the
  `camera` component (aperture, shutter, ISO → EV100 exposure after Lagarde
  & de Rousiers 2014; focal length + sensor → FOV; focus distance), a
  gather-based bokeh depth of field in compute (Jimenez 2014: half
  resolution, split near / far fields, CoC tile max + dilation, near-field
  bleeding), McGuire 2012 tile-max / neighbour-max motion blur from R11's
  velocity with the camera's shutter, AgX (Blender 4) and Khronos PBR
  Neutral beside ACES, colour grading (white balance, contrast /
  saturation / lift-gamma-gain in ACEScct, `.cube` look LUTs as validated
  untrusted input) and film extras (cos⁴ + artistic vignette, temporally
  stable grain, chromatic aberration), all in the A8 settings table, over
  MCP and in the editor. Post runs after TAAU at the display extent:
  TAAU → DoF → motion blur → bloom → exposure → tonemap / grade / film.
  *(medium; after R11)*
- [ ] **R21 — Lighting realism: SSR, HDRI IBL, energy-conserving specular.**
  Takes over R12's stochastic-SSR step. *(medium; needs R11, R12)*
  - [x] **R21.1 Energy-conserving specular.** DFG LUT with the punctual
    lights' height-correlated Smith term; multiple-scattering GGX for the
    environment (Fdez-Agüera 2019) and punctual lights (Kulla-Conty 2017
    compensation); horizon occlusion of normal-mapped reflections against
    the geometric normal from depth; A8 toggles; white-furnace tests.
  - [x] **R21.2 HDRI environments.** Guarded Radiance `.hdr` decode (limits,
    budget, fuzz test); GPU equirect → cube with rotation / intensity,
    filtered-importance-sampled GGX prefilter (Křivánek & Colbert 2008),
    SH9 irradiance, split-sum LUT; the HDRI's sun extracted into a shadowed
    directional light and clamped out of the maps; A8 `environment` group,
    `environment.set hdri`, scene files, editor; CPU-reference tests.
  - [x] **R21.3 Screen-space reflections.** Stochastic SSR (Stachowiak
    2015): GGX visible-normal rays marched through R12's Hi-Z pyramid,
    ray-reuse resolve, temporal accumulation on R11 velocity, IBL fallback
    with edge and roughness fades; A8 `ssr` group; mirror-plane test.
  - [ ] **R21.4 OpenEXR HDRIs** (tinyexr or OpenEXR core via vcpkg, with
    the same limits and fuzzing as `.hdr`).
  - [ ] **R21.5 SSR reprojection at the reflected point.** Reproject the
    SSR history through the hit's virtual position (surface + ray direction ×
    hit distance, stored by the resolve; surface velocity on misses), as
    Stachowiak 2015 / FidelityFX SSSR do, instead of the reflector's surface
    velocity, which trails when the camera moves over a mirror. GPU test: a
    camera pan over the mirror floor, error bounded against a history-free
    render. (PR #80 review.)
- [ ] **R22 — Time of day, sun & moon, night sky** *(owner request: "starry
  nights … a time system where the sun rises and sets, with a moon")*.
  Canonical reference: Jensen, Durand, Stark, Premože, Dorsey, Shirley, "A
  Physically-Based Night Sky Model" (SIGGRAPH 2001).
  - [x] **R22.1 World clock + astronomy** (simulation only, no shader
    changes). `engine_astro`: pure double-precision CPU ephemerides — UTC ↔
    Julian date with ΔT, Greenwich / local mean sidereal time, precession,
    nutation (low precision), the Meeus / NOAA low-precision Sun (≈ 0.01°)
    with the equation of time, sunrise / sunset / solar noon, the Meeus
    ch. 47 Moon (≪ 1°) with phase angle, illuminated fraction, bright-limb
    angle, optical libration and moonrise / moonset, refraction, airmass and
    extra-atmospheric sun / moon illuminance (lux), and the celestial-sphere
    rotation (J2000 → world) for the star field. Tested against Meeus'
    worked examples and published rise / set times. A `WorldClock` (one per
    scene, like `WeatherState`) advances on the sim clock (pause / step /
    time scale apply), derives a renderer-facing `SkyState` POD each tick
    and, when enabled, drives the scene's `DirectionalLight` so real
    sunrises and sunsets work with the existing atmosphere; disabled, nothing
    changes. Scene files, remote `time.get` / `time.set` / `time.skip`,
    quat-mcp tools, an editor Time of Day section and CI sunrise / noon /
    sunset screenshots and the Lua `time.clock` / `set_clock` / `skip` (#87).
  - [ ] **R22.2 Night sky rendering** (after #80 lighting realism and #64
    weather land; state of the art, physical units throughout). Too large for
    one change: delivered in the slices below, each with its acceptance
    criteria. Photometric calibration shared by every slice: one HDR unit is
    16 000 cd/m² (the sky-view LUT's ×8 stands for the ≈128 klux
    extra-atmospheric Sun), so sky, stars, Moon and ground share one scale.
    - [x] **R22.2.1 Exposure, ground and bright stars.**
      - *Lights and emitters in photometric units (#166):* point lights in
        lumens (`point_light.lumens`, I = Φ / 4π cd), primitive / material
        emission in cd/m² (`emissive_nits`), on the same scale as the sun
        and sky; the IBL maps carry the sky-view LUT's exponent so the
        night sky lights opaque surfaces. Acceptance: the `night` capture's
        ground mean luma > 2 and the `twilight` capture under 2 % clipped
        (`scripts/check_capture.py`). Breaking: see CHANGELOG.md.
      - *Wide-range auto-exposure:* pre-exposed HDR (Lagarde & de Rousiers
        2014; the frame's exposure is applied where light is written so
        RGBA16F holds 10⁻⁴ lux nights and 10⁵ lux noons), a 256-bin
        log-luminance compute histogram over ~40 EV with percentile
        metering, a temporally smoothed (log-domain) adapted luminance and
        an adaptive key (Krawczyk, Myszkowski & Seidel 2005), clamped in
        EV100 (`exposure.min_ev100` / `max_ev100` replace the multiplier
        clamps). R20's physical camera and manual EV stay available and use
        the same calibration. Fixes R22.1's washed-out low-sun frames.
      - *Ground (#98, #13):* the below-horizon ground is a Lambertian planet
        surface lit by the transmitted Sun and Moon and by a precomputed
        sky-irradiance LUT (Bruneton & Neyret 2008), seen through the
        camera-to-ground transmittance and in-scattering (aerial
        perspective), so it meets the sky without a step.
      - *Stars:* the Yale Bright Star Catalogue (cooked offline into
        `assets/sky/bright_stars.qsc`; licence recorded) as energy-conserving
        sub-pixel Gaussian PSF splats in physical units (a compute pass),
        B−V → colour, extinction from the transmittance LUT, scintillation
        growing with airmass, rotated by `SkyState::world_from_celestial`,
        dimmed by clouds; daylight hides them through exposure alone.
      - *Acceptance:* GPU tests — exposure converges for 0.001 lux and
        100 000 lux scenes; Sirius renders 1.49 mag brighter than Vega
        (energy ratio 3.94 ± 3 %); stars change no tonemapped pixel at noon;
        the sky just above the horizon is at most 2.5× the ground just below
        for sun elevations −6° … 90° (#98's step was ~10×; a 1.6–2× step is
        physical: the farthest ground seen from 200 m is ~50 km away). CI golden rows `twilight` and `night`.
    - [ ] **R22.2.2 Moon.** NASA CGI Moon Kit albedo + elevation (public
      domain), a Hapke / Lommel-Seeliger BRDF with the opposition surge,
      phase and libration from `SkyState`, earthshine; the Moon as a second
      light in the sky-view LUT (Hillaire 2020) and as the directional
      shadow caster with a twilight hand-off from the Sun; IBL / irradiance
      baked with a normalisation so night ambient survives RGBA16F.
      *Acceptance:* full-moon ground illuminance 0.1–0.3 lux, the lit
      fraction and bright-limb angle match `SkyState` in a render, a
      `night-moonlit` golden row (Paris, 2026-12-24 22:00: full moon 41° up)
      with the foreground moonlit as the ground beyond it already is.
    - [ ] **R22.2.3 Milky Way and faint stars.** An HDR celestial texture
      (ESA Gaia sky map CC BY-SA 3.0 IGO, or NASA SVS Deep Star Maps, public
      domain — licence verified first) for stars below the catalogue limit
      and the galactic band, in physical units with the bright catalogue
      stars removed, rotated by the sidereal matrix; refraction of star
      positions near the horizon. *Acceptance:* integrated star-field
      illuminance ≈ 3·10⁻⁴ lux; no double-counted bright stars.
    - [ ] **R22.2.4 Night-sky glow.** Airglow and zodiacal light (Jensen et
      al. 2001) and a light-pollution skyglow parameter (Garstang 1986).
      *Acceptance:* moonless clear-sky ground illuminance ≈ 0.001 lux;
      zenith sky ≈ 21.5 mag/arcsec² without pollution.
    - [ ] **R22.2.5 Night perception.** Scotopic / mesopic response with the
      Purkinje shift, night acuity loss and noise (Thompson, Shirley &
      Ferwerda 2002; Kirk & O'Brien 2011). *Acceptance:* photopic output
      unchanged above ~3 cd/m²; a test of the mesopic blend.
    - [ ] **R22.2.6 Integration.** Time-sliced IBL rebakes as the sky
      changes; moonlit volumetric clouds and fog; optional aurora and
      meteors. *Acceptance:* a time-lapse from noon to midnight without
      pops; golden rows for a moonlit cloudy night.
- [ ] **R23 — Runtime procedural geometry** (design:
  [`docs/design/cozy-builder.md` §4.4](docs/design/cozy-builder.md#44-runtime-procedural-geometry-r23)).
  Generic: any game that builds meshes at runtime (builders, roads, rivers,
  destruction debris).
  - [x] **R23.1 Geometry kernel** (`engine_geometry`, CPU, deterministic,
    no graphics dependency): Clipper2 polygon offset / booleans / repair
    (vendored, so its round joins use the deterministic trig),
    earcut triangulation with holes, a weighted straight skeleton (own
    implementation; CGAL's is GPL) per Aichholzer et al. 1995, Felkel &
    Obdržálek 1998 with Eder / Held / Palfrader 2020's robustness lessons and
    Kelly & Wonka 2011 weights; profile sweeps along G18 frames, lofts,
    tapered extrusion; a `MeshData` builder (welding, crease normals,
    MikkTSpace tangents, box / planar / along-curve UVs, meshopt); seeded
    procedural stone meshes. Fixture + fuzz property tests. Bit-identical
    across OSes, Clipper2 included (no FP contraction, deterministic trig,
    golden hashes for meshes and polygon operations; bounded work per call;
    [`docs/geometry.md`](docs/geometry.md)). R23 ships as two PRs: R23.1
    first, then R23.2. Sweeps take polylines with rotation-minimising
    frames until G18 (#131) lands; the `engine_spline` adapter is a G18
    follow-up (TODO in `sweep.hpp`). The optional simplified LOD is left to
    R23.2's upload path. Follow-up: a real work budget in the skeleton (a
    cap on total vertex scans, so a non-converging input fails in fixed
    milliseconds rather than at the `64·V` event guard).
  - [ ] **R23.2 Dynamic meshes.** `DynamicMesh` component + a
    `DynamicMeshStore` service: CPU `MeshData` uploaded through a staging
    ring with a per-frame byte budget, swapped at a frame boundary (old mesh
    draws until the new one is resident), retired via
    `DeferredReleaseQueue`; drawn through the normal batching / shadow /
    velocity paths. Per-instance custom data (`vec4`: tint, appear time) on
    `InstancedMesh` and `DynamicMesh` readable by the material interface;
    stable instance ranges per source key (partial updates); generated
    static colliders (boxes / convex / mesh, built on the job pool,
    owner = entity); navmesh dirty regions. No Vulkan types in the public
    API (P2). *(needs R9.2, R17; A6 #19 for emissive custom data)*
    - [x] **R23.2.1** The store, staging-ring uploads with a per-frame
      budget, frame-boundary swaps, region (vertex-range) updates, deferred
      retirement; `DynamicMesh` resolved to a `MeshRenderer` (batching,
      shadows, velocity, bounds, picking); generator specs in scene files;
      static mesh colliders owned by the entity; codec, remote `geometry.*` /
      `mesh.dynamic.*`, MCP tools, Lua `geometry`; the `village` showcase
      scene ([`docs/geometry.md`](docs/geometry.md#dynamic-meshes)).
    - [ ] **R23.2.2** Per-instance custom data (`vec4`) on `InstancedMesh`
      and `DynamicMesh` for the material interface; stable instance ranges
      per source key; box / convex collider modes and collider builds on
      the job pool (mesh colliders build on the main thread today,
      debounced until a mesh settles); per-vertex motion vectors across
      version swaps and region updates; navmesh dirty regions; per-submesh
      materials; generator-spec editing in the Inspector (its section shows
      the mesh id, material and collider today); a per-poll work budget for
      geometry requests (each is bounded, but many in one poll still add up
      on the main thread).
  - [ ] **R23.3 GPU-generated meshes.** Generator-registered Slang compute
    modules (A6 interface rules) writing vertex / index / instance buffers
    and indirect args from pooled buffers in a render-graph compute pass,
    each with a CPU reference the tests compare against (R10.2 pattern).
    *(needs R23.2, A6)*
- [ ] **R24 — Decals.** Deferred box-projected decals writing GBuffer
  albedo / normal / roughness with angle fade and sort order (Kim,
  SIGGRAPH 2012), instanced and culled like instances; clustered decals for
  the forward pass later (on R10.1). Remote / MCP / Lua placement. *(needs
  R12's depth inputs)*
  - [x] **R24.1 Deferred decals in the GBuffer.** A `decal` component (the
    transform places the box) applied between the GBuffer writers and the
    wet surfaces: a GPU cull, then a tiled compute apply (one bit per decal
    per 16x16 tile, so the list keeps the draw order) writing albedo /
    normal (re-oriented onto the GBuffer normal) / roughness / metallic per
    channel mask, with angle, edge and distance fades, sort order and
    ray-differential texture LOD (no mip artefacts at depth edges). PNG /
    JPEG / KTX2 textures by path, hot-reloaded. Scene JSON, Inspector, Lua
    `decals`, remote `decal.*` and quat-mcp `decal_*` (place, edit,
    remove, query). The `decals-courtyard` screenshot row.
  - [x] **R24.2 Clustered decals for the forward pass.** Transparent and
    forward-shaded surfaces take decals binned into R10.1's clusters: a GPU
    cull bins every visible decal box into the light froxels (an exact
    box-vs-AABB separating-axis test, draw order kept), and the transparent
    pass paints its fragment's cluster list onto blended and glass surfaces
    before lighting (an opaque "over" layer: a sticker on glass stops it
    transmitting; texture footprints from the surface's derivatives).
    Devices without non-uniform texture-array indexing draw transparents
    without decals. *(needs R24.1, R10.1)*
  - [x] **R24.3 Decal receivers and emissive decals.** A receiver mask so
    characters and dynamic objects passing through a decal box are not
    painted: a no-decals bit (`SHADING_NO_DECALS`) in the alpha byte of the
    GBuffer's shading-model target (`lib/shading_model.slang`: model in the
    low bits, exact byte decode), written for materials flagged `no_decals` and set per material or per entity
    through the `decal_receiver` material field (scene JSON, remote, MCP,
    editor); forward-shaded transparents and glass honour the flag. An
    `emissive` decal channel (`emissive_nits`, shaped by the albedo texture)
    adds light to the GBuffer's emissive target (deferred) and to the
    forward surface's own emission (clustered forward and glass), with
    `DecalGpu` grown to 176 bytes. *(needs R24.1)*
- [ ] **R25 — Seasons** (design:
  [`docs/design/cozy-builder.md` §4.14](docs/design/cozy-builder.md#414-seasons-r25)).
  Generic season machinery; games supply per-asset content.
  - [x] **R25.1 Season state + climate.** A `SeasonState` singleton:
    `year_phase` from the R22.1 Sun's ecliptic longitude (by hemisphere), or
    an independent phase rate, or manual. Season weights, and an option to
    drive the `WorldClock` date from the season (day length follows it while
    `fixed_day` loops the time of day). A `Climate` component (temperature,
    precipitation and cloud curves over the year) drives `WeatherState`
    through a seeded daily sequence, so R13's accumulation brings and melts
    snow. `season.*` remote / MCP / Lua. *(needs R22.1 #87, R13.1 #64)*
    Done: clock / independent / manual modes with `year_minutes` /
    `day_minutes` (the cozy 40-minute year and 12-minute day) and a
    `real_calendar` switch; climate curves with Dai's (2008) rain / snow
    split and a Parton & Logan (1981) diurnal course; season-aware weather
    presets; wetness and snow accumulate in world-clock time
    (`weather_clock_time`), so a fast day snows and thaws at its sun's pace;
    `season` / `climate` codec components, inspector sections, and the
    `season-*` CI screenshot strip (`QUAT_SEASON`). Moved to R25.2: the
    per-frame season constant block for shaders (its first consumer).
  - [ ] **R25.2 Seasonal materials and variants** *(next, with R25.3)*.
    - [x] **R25.2.1 Seasonal foliage and grass.** The season reaches the
      passes (`frame_season`: the year phase in the GBuffer and shadow
      push constants, the weights in the grass constants) and a Slang
      `ISeasonal` interface (no `#ifdef`, `lib/seasonal.slang`):
      `SeasonalFoliage` = a four-key colour ramp (tint + foliage density per
      season, Hann-blended) at the instance's phase (per-tree spread) and a
      leaf drop that thins leaf-cluster cells by hash, in the GBuffer and the
      shadow casters alike (no depth prepass exists; velocity is written by
      the GBuffer). Authored in glTF material extras (`quat_seasonal`, read
      through fastgltf's extras callback, kept by the cooker); the generated
      oak, birch and bush carry ramps (russet, golden, red; bare in winter).
      Only materials on the built-in program are seasonal
      (`material_is_seasonal`, shared by both passes); authored A6 material
      shaders draw by their alpha mode until R25.2.2. Seasonal materials keep
      their glTF alpha mode (OPAQUE ignores alpha, MASK cuts) in both passes.
      `SeasonalGrass` for R9.3 / grass v2 is **not** an `ISeasonal`
      implementation: grass takes the season through its parameters
      (`grass_seasonal_settings`, a CPU remap of `GrassSettings` uploaded in
      the grass constants): per-season dryness raising the share of dry
      clumps (grass v2's dry ramp, clump by clump), and fresher spring
      growth. The planned material JSON `season` block became glTF material
      extras; the per-entity override is R25.2.2. CPU reference
      (`engine/asset/material_season.hpp`) tested against the GPU; the
      `season-*` CI rows show bare winter trees, autumn straw and colour,
      fresh spring.
    - [ ] **R25.2.2 Blossom, variants and leaf litter.** `Blossom` (an
      emissive-free petal tint over a spring interval), `SeasonalVariants`
      mesh sets per phase interval chosen per instance, a particle-rate hook
      over the phase (falling leaves), and a per-entity `season` override on
      the `material` component (MaterialOverride, incl. instanced meshes).
      Seasons for authored A6 material shaders (`lib/material_pass_gbuffer`
      applying `SeasonalFoliage`, with the shadow casters following).
    *(needs R25.1, A6 #19, R12.11, R9.3)*
  - [ ] **R25.3 Snow accumulation masks** *(next, with R25.2)*. A top-down precipitation
    occlusion map shared with R13's rain occlusion (Ohlsson & Seipel 2004;
    Reynolds, Laycock & Day 2015), re-rendered on geometry change. Coverage
    from accumulation × exposure × slope × material `snow_affinity` with
    noise, blended into the GBuffer. A terrain `snow_clear` paint channel,
    and grass flattened under snow. *(needs R25.1, R13.1 #64, G19.1)*
  - [ ] **R25.4 Frozen water**: ice and frost on water below 0 °C. *(needs
    R16)*
- [ ] **R26 — Terrain materials and foliage alpha** *(owner report: "the
  ground is one flat, glossy mint-green colour"; issues #15, #27, #60)*.
  - [x] **R26.1 Layered terrain material.** A `terrain.material` of up to 8
    PBR layers (albedo, normal, packed roughness / AO / height) placed by
    slope, altitude (world or snowline-relative), curvature and flow
    (GPU-computed per tile from the heightmap, with an apron gathered from
    loaded neighbours so streamed tiles agree on their borders) and painted
    weights (G19
    paint channels), composited bottom to top and height-blended (Mittring
    2007; Mishkinis 2013). Triplanar projection on steep slopes only,
    hex-tiled stochastic texturing (Heitz & Neyret 2018; Mikkelsen 2022),
    macro variation and a distance-dependent macro colour, at most four
    layers sampled per pixel; evaluated in
    terrain.slang through a Slang `ITerrainMaterial`. Presets
    `temperate_meadow` (the default), `alpine`, `desert`, `forest_floor`;
    codec, inspector, remote / MCP docs.
  - [x] **R26.2 Terrain texture sets.** CC0 Poly Haven sets (grass, dirt,
    rock, cliff, forest floor, sand, snow) fetched with pinned hashes by
    `scripts/fetch-polyhaven.py` and cooked by `quat-cook --terrain-layer`
    to KTX2 / UASTC (BC7 / BC5 / ASTC at load) with mips; untextured layers
    fall back to tinted procedural detail. The cook calibrates photographed
    albedo to measured reflectance (mean luminance, saturation cap; Lagarde
    2014): neutral grey rock, white snow (#156).
  - [x] **R26.3 Foliage alpha quality.** Hashed alpha testing (Wyman &
    McGuire 2017) on the coverage-preserving mips (R12.11), resolved by TAA,
    with the same coverage in the GBuffer and shadow passes.
  - [x] **R26.4 Tests and renders.** CPU tests of the blend rules, a GPU test
    that layer selection follows slope and altitude (and issue #59's
    altitude-aware snow slope limit), the `terrain-materials` CI screenshot
    scene, a snow-cap check on `mountain-forest` and the cooked sets'
    albedo calibration (#156).

- [ ] **R27 — Vista terrain** *(owner request 2026-11-29: procedural terrain
  that reads like a real mountain range from the air: kilometre-scale
  eroded relief to a 30+ km horizon, layered rock, rule-based snow,
  ecological forests, deep aerial perspective).* Runs in parallel with the
  G16 chain; touches no SDK API the builder depends on. Each sub-item ships a
  CI screenshot (`vista`, `vista-valley`, plus its own) for visual QA.
  - [x] **R27.1 Multi-scale synthesis + erosion.** Hierarchical world
    generation: a whole-world low-resolution pass (continental shape, uplift
    mask, ridge lines) refined per tile with ridged multifractal + domain
    warp and derivative-aware ("erosion-like") noise, then GPU hydraulic
    erosion (virtual-pipe model: Mei, Decaudin & Hu 2007; Šťava et al. 2008)
    and stream-power uplift/erosion for large-scale drainage (Cordonnier et
    al. 2016; Schott et al. 2023) plus thermal talus, run coarse-to-fine so
    channels stay continuous across tiles. Relief up to ~3 km. Exports
    flow, sediment/deposition, wear and curvature maps for R27.3/R27.6.
    The CPU generator stays the deterministic reference (seams, physics,
    tests); GPU vs CPU agree within a stated tolerance. *(builds on R10.2)*
    *Done (#181):* `"synthesis": "vista"`; tiles erode in blocks shared
    across tile corners (a partition of unity) rather than a per-tile halo,
    which left a visible seam band; `terrain::generate_vista_region` feeds
    R27.2's far field. See docs/terrain-synthesis.md.
  - [ ] **R27.2 Far-field terrain LOD.** CDLOD (Strugar 2009) quadtree over
    a streamed heightmap pyramid with vertex morphing, GPU-driven node
    selection and culling, camera-relative precision, and a coarse far-field
    ring out to ≥ 30 km fed by R27.1's whole-world pass. Near tiles keep
    full detail and physics height fields; far rings are render-only.
    - [x] **R27.2.1** CDLOD core (#183): CPU reference (selection, morph,
      composite height over near tiles + camera-centred far-field levels,
      `terrain::FarFieldSource` for R27.1), GPU selection + per-page min/max
      pyramids in compute, one instanced patch mesh drawn indirectly per
      bucket, camera-relative positions, shadow casters at the camera's
      LOD, streamed tiles fading in/out, `horizon` CI scene. Grass now
      samples tiles with the texel convention physics and the terrain use.
      Drawn to the geometric horizon from the eye's altitude over a curved
      planet (four far levels, to 512 km with 2 km tiles).
    - [ ] **R27.2.2** Hi-Z occlusion of terrain patches against the previous
      frame's pyramid (two-phase, Haar & Aaltonen 2015); today patches are
      frustum- and distance-culled only.
    - [ ] **R27.2.3** Reversed-Z (infinite far, D32F) engine-wide: with the
      terrain drawn to the geometric horizon the standard-Z near plane
      (`view_clip.hpp`, far/50000) reaches its 2 m clamp from altitude, and
      depth resolution at 100 km is about 300 m.
    - [ ] **R27.2.4** Curvature view-wide: lower instances, impostors, grass
      and decals standing on far terrain by the same drop
      (`cdlod_curvature_drop`) the terrain applies, so objects beyond 1 km
      stay on the drawn surface (0.5 m apart at 3 km today).
    - [ ] **R27.2.5** Uniform-index fallback for devices without
      `shaderSampledImageArrayNonUniformIndexing` (a page atlas, or one draw
      per page), and the Metal backend's page binding (argument buffers;
      tier-1 argument tables stop at 128 textures, exactly `max_pages`).
    - [ ] **R27.2.6** Terrain cost on a discrete GPU: measure the CDLOD
      passes at 1080p (target < 1.5 ms) and, if the fragment stage's 16-48
      height fetches per pixel dominate, add a normal / derivative page per
      height page built with its bounds (one sample per source).
  - [ ] **R27.3 Vista material rules on R26's layered material.** R26.1
    (#150) already provides the layered terrain material (slope, altitude,
    curvature, flow, height blending, triplanar, hex tiling, macro
    variation). R27.3 extends it rather than replacing it: feed R27.1's
    deposition, wear and flow maps into the layer rules (scree and talus in
    deposition zones, exposed bedrock where wear is high), add strata colour
    bands on bedrock and an aspect term with wind-drift noise for snow, and
    add an `alpine_vista` preset tuned against the owner's reference.
  - [x] **R27.4 Aerial perspective + height fog.** Hillaire 2020 camera
    aerial-perspective froxel LUT (in-scattering + transmittance) applied to
    all opaque and transparent surfaces in the lighting / forward passes,
    exponential height fog with sun in-scattering, consistent with the sky
    LUTs and R22 night sky and the photometric units of #127.
  - [ ] **R27.5 Terrain lighting at range.** Heightfield self-shadowing
    beyond the CSM range (horizon angles per texel, Timonen & Westerholm
    2010, or a far terrain shadow map), heightfield sky visibility / ambient
    occlusion for valleys and gullies, both blended with CSM and GTAO.
  - [ ] **R27.6 Ecological vegetation distribution.** Forest and meadow
    placement from moisture (flow), altitude tree line, slope, aspect and
    soil depth with clustered density and competition (GDC 2017, van
    Muijden, *GPU-based procedural placement in Horizon Zero Dawn*;
    Cordonnier et al. 2017), feeding R9.2 scatter on the GPU; octahedral
    impostors (R14) so whole forests render to the horizon. R14.4 already
    places by flow, altitude tree line (aspect-shifted), slope, aspect,
    clustering and priority / canopy-clearance competition; what remains
    here is soil depth (and any transitive, successional competition).
- [x] **R28 — Parallax occlusion mapping** *(owner request 2026-12-02:
  "parallax makes normal mapping look better on surfaces like brick
  walls")*. Height-field relief on materials (#400).
  - [x] **R28.1 The march, pixel depth offset, self-shadow, material data.**
    Per-pixel ray march of a height map (Tatarchuk, GDC 2006, *Practical
    parallax occlusion mapping*) with a secant refinement. Steps scale with
    view angle and are capped by the texels crossed, and the relief fades
    out with the mip level. The tangent frame comes from screen derivatives
    (Schüler 2006). The GBuffer, shadow and velocity passes write the
    displaced depth (conservative), and soft self-shadowing toward the sun
    is applied. Slang interfaces (`IRelief`, `ITextureLookup`), no
    `#ifdef`s. The height channel comes from glTF `extras.quat_parallax`,
    with height scale and reference plane, and the cooker packs it. Scene
    JSON, the remote API, MCP and the editor can set it (`height_scale`,
    `height_reference`). Lua has no material API.
  - [x] **R28.2 CI scene.** `parallax-courtyard`: brick and cobble (CC0
    Poly Haven) at grazing angles.
  - [x] **R28.3 Quality switch and before/after.** The `parallax.enabled`
    render setting (GBuffer and casters together; MCP parity). The rows
    `parallax-courtyard-off`, `parallax-closeup` and
    `parallax-closeup-off`, with their look targets.
  - [x] **R28.4 Review fixes.** The self-shadow sits on whole 8-bit codes,
    so it never ties at the coverage threshold. GPU tests cover the relief
    shadow casters.
  - Moved out of scope: terrain relief (its hex-tiled triplanar layer
    blend needs its own march) is #399. Timing on the Modal A10G waits for
    headless profiling (S11).

## P — Platforms & shipping

- [ ] **P1 — macOS via Vulkan-on-Metal.** MoltenVK/KosmicKrisp, harden the
  descriptor-set fallback path, feature checks instead of assumptions, macOS CI.
- [ ] **P2 — RHI backend seam.** Isolate Vulkan types behind backend
  interfaces (device, buffers, images, pipelines, command recording, render
  graph execution) so a native Metal backend can be added without touching the
  renderer. Slang already emits Metal Shading Language.
- [ ] **P3 — Steamworks layer.** Behind an engine interface (builds without
  the SDK): init/overlay, achievements, stats, cloud saves, rich presence,
  Steam networking (GameNetworkingSockets already matches its API). The SDK
  must be added to the repo by hand (Valve's partner download).
- [ ] **P6 — Release builds.** Tag-driven GitHub Releases with Linux,
  Windows and macOS (Vulkan-on-Metal) archives the owner can download and
  run; runtime asset-root resolution; smoke-tested in CI.
- [ ] **P7 — Signed releases.** Follow-up to P6: Developer ID signing +
  notarization (stapled) of the macOS .app so it opens with a plain
  double-click, Authenticode signing of the Windows build (SmartScreen);
  credentials as CI secrets, signing skipped on forks. Bundle a MoltenVK /
  Vulkan loader built for the engine's macOS 14 minimum (Homebrew bottles
  raise it to the runner's OS).
- [x] **P4 — Game packaging.** Game projects (`game.json`: name, reverse-DNS
  id, version, start scene, window, icon, content roots — strictly validated,
  format-versioned) with the sample `games/coin-collector`; the runtime player
  `quat-player` (same engine libraries and application layer, no editor, no
  hot reload, remote control only in development packages) built beside the
  editor; `quat-pack`: files collected by following references (scene codec,
  glTF URIs, Lua requires/literals), cooked with `quat-cook` when present,
  `manifest.json`, per-OS layout and smoke test through the P6 scripts
  (Linux tar.gz, Windows zip, macOS `.app` with Info.plist + icon from
  `game.json`); release-workflow packages per OS; editor (E7) and MCP
  (`project.*`) triggers. See docs/game-packaging.md. *Scope moved:* Steam
  depot layout → P3; follow-ups: Windows `.exe` icon resource, exporting from
  a downloaded editor release, cross-OS packaging.
- [ ] **P5 — Native Metal backend.** On top of P2.
- [x] **P8 — Engine SDK** (design:
  [`docs/design/cozy-builder.md` §3.3–3.5](docs/design/cozy-builder.md#33-how-the-game-consumes-the-engine-an-installed-sdk-package-p8);
  guide: [`docs/sdk.md`](docs/sdk.md)). The installable, versioned CMake
  package that games in their own repositories build against:
  - `find_package(quat3d 0.N CONFIG)` with exported `quat3d::engine`,
    `quat3d::remote`, `quat3d::editor`;
  - only the stable public headers installed, with no Vulkan in them
    (`components.hpp`, `scene.hpp`, `scene_io.hpp` decoupled;
    `material_params.hpp` split out);
  - `engine/version.hpp` and `quat3d::version()`;
  - a bundled dependency prefix (`deps/`, the release half of the vcpkg
    tree);
  - `quat3d-toolchain.cmake`, with mismatched compilers refused;
  - `SameMinorVersion` while 0.x;
  - `Quat3dGame.cmake` with `quat_add_game()`: data root, game material
    shaders, Windows DLLs;
  - tools (`quat-cook`, `quat-pack`, `quat-player`, `slangc`, `quat-mcp`),
    engine shaders and the Slang lib modules; `share/quat3d` is quat-pack's
    engine root;
  - per-OS SDK archives from the release workflow.

  Semver policy: 0.x breaks only in MINOR releases, with CHANGELOG
  migration notes and one-minor `[[deprecated]]` shims; from 1.0, breaks
  only in MAJOR releases. No ABI promise. Data formats are versioned
  separately and read backwards.

  Checks (CTest label `sdk`, all OSes):
  - `sdk_install`;
  - `public_headers_self_contained`;
  - `sdk_consumer` (`examples/sdk-consumer`, built only against the
    installed package);
  - the version and compiler refusals;
  - `layering_check` (text and link graph) with a negative test.

  The engine also builds as a sub-project with the same target names
  (source override for co-development).
- [ ] **P8.1 — SDK follow-ups.**
  - promote a Vulkan-free `instanced_mesh.hpp` seam into the stable set;
  - `CHANGELOG.md` "Breaking" sections per the policy, once #96's CHANGELOG
    lands;
  - ~~`quat_add_game_module()` and module registration (G17.1)~~ (done in G17.1);
  - ~~`quat3d::editor` placeholder~~: G17.1 exports `quat3d::player_editor`
    (the editor with a game's modules); editor headers stay uninstalled
    until a game needs to extend the editor itself;
  - trim the Windows SDK (104 MB packed / 583 MB unpacked against ~50 MB
    on Linux and macOS): MSVC static libraries without embedded debug info,
    and no gmock / protoc / upb in `deps/`;
  - ~~read-only world clock, Sun and season views for game modules
    (#173)~~: `engine/scene/{world_clock_view, season_view}.hpp` are
    stable (`engine/astro/time.hpp` joins the support set);
  - stable headers that do not exist yet (`engine/game/*`, `geometry/*`,
    `camera_rig`, `spline`, `command_stack`, …) join the set as their items
    land.

## G — Gameplay systems

- [x] **G1 — Audio (miniaudio).** `AudioSource` / `AudioListener` components,
  3D spatialisation and attenuation, mixer buses, streaming music, editor
  preview, scene serialization.
- [x] **G2 — Behaviour node graph.** Visual node editor built on
  `imgui-node-editor` (thedmd, vcpkg port) over the existing data-driven
  behaviour trees (JSON stays the asset format); blackboard; more leaves
  (perception, animation parameters).
- [ ] **G3 — Shader node editor.** Visual front-end for R7 (same
  `imgui-node-editor` foundation as G2).
- [ ] **G4 — Networking.** Multiple players, entity spawn/despawn replication,
  interest management, RPCs, lag compensation, dedicated-server build.
- [ ] **G5 — Input actions.** Action maps over keyboard/mouse/gamepad,
  rebinding, saved per user.
  - [x] **G5.1 Action maps** (design:
    [`docs/design/cozy-builder.md` §4.1](docs/design/cozy-builder.md#41-input-actions-g5)):
    JSON action-map assets (button / 1D / 2D actions; keys, mouse buttons,
    mouse delta, wheel, pointer, screen-edge zones, gamepad, chords),
    triggers (pressed / released / held / tap / hold / double-click / drag
    with a pixel dead zone), modifiers (dead zone, scale, invert, smoothing,
    camera-relative), a context stack (UI consumes pointer input over
    widgets), C++ service + Lua (`input.action`, G7's API kept) + remote
    `input.inject`; G7's built-in axes / actions become the default map.
    *(needs G7 #22)*
  - [ ] **G5.2 Rebinding + per-user persistence** (user overrides beside
    the project defaults; device glyph names for UI). *(needs G6.1)* The
    rebinding API, remote `input.bind` and the per-user overrides file
    landed with G5.1; what is left is the glyph names and a rebinding UI.
- [ ] **G7 — Game scripting (Lua 5.4 + sol2).** `Script` component with
  lifecycle callbacks, a sandboxed per-scene Lua state with instruction and
  memory limits, an API over entities/components (via the codec), input,
  physics, audio, navigation; hot reload; remote `script.*` + MCP tools so
  assistants can write gameplay; a small playable example.
- [ ] **G6 — In-game UI.** A runtime UI system for games (not ImGui).
  - [ ] **G6.1 Core subset** (design:
    [`docs/design/cozy-builder.md` §4.8](docs/design/cozy-builder.md#48-runtime-ui-subset-g61)):
    retained widget tree from JSON layouts (panel, row / column flex layout,
    icon button, toggle group, slider, thumbnail list / grid, label,
    tooltip, modal), theme tokens, DPI scaling, SDF text (Inter) and Lucide
    icons, G5 input routing (pointer over UI never reaches the world),
    bindings to actions and to values exposed by C++ modules and Lua, a pass
    after tonemap composited in sRGB (#102), keyboard / gamepad focus.
    *(needs G5.1)*
  - [ ] **G6.2 The rest**: rich text, animation, localisation tables,
    screen transitions.

- [ ] **G8 — Animation upgrades.** Inertialization, two-bone foot IK,
  ACL compression; then Jolt ragdolls / powered hit reactions, Jolt cloth,
  motion matching. *(quick win → medium)*
- [ ] **G9 — Hair + fur.** Shell + fin fur and hair cards with a hair shading
  model now; spike Jolt 5.6 GPU strand-hair simulation (must share the device
  and VMA); compute-rasterised strands long-term (64-bit atomics, check
  macOS). *(medium → long)*
- [ ] **G10 — Destruction.** Offline pre-fracture cooker, Blast-style bond
  graph on Jolt compound shapes, breakable constraints, debris tiers and a
  `DEBRIS` layer, bond-delta replication over the net layer, destruction
  fields over MCP. *(medium)*

**RPG / action-adventure set** (owner: "RPG games will be possible?"). With
G5 + G6 these make a small third-person RPG shippable via P4; all game data
is JSON/Lua so it is authorable over MCP.

- [ ] **G11 — Save / load game state.** Versioned save files (player,
  world deltas, script state via an explicit Lua `save`/`load` contract,
  quest/inventory state), slots + autosave, migration on version bump.
  - [ ] **G11.1 Save core** (design:
    [`docs/design/cozy-builder.md` §4.9](docs/design/cozy-builder.md#49-save--load-g111)):
    slots written atomically (version, game id + version, play time,
    thumbnail) holding chunks — an engine `entities` chunk (entities tagged
    `Saved`, through the component codec), `world_clock`, `season`, `weather`,
    `terrain_edits`, plus chunks game modules register with a version and
    migrations (unknown chunks kept); a `Transient` tag that scene files and
    saves skip (derived content); autosave; loads validated through
    `core::JsonFields`. *(needs G17.1)*
  - [ ] **G11.2 Lua save contract** (the `save` / `load` script functions,
    quest / inventory state with G12 / G13).
- [ ] **G12 — Dialogue + quests.** Data-driven dialogue graphs (choices,
  conditions, Lua hooks, localisable string tables) and a quest system
  (objectives, triggers, journal), each with an editor node view (reusing
  imgui-node-editor) and MCP authoring tools.
- [ ] **G13 — Gameplay framework.** Stats/attributes with modifiers,
  abilities with cooldowns/costs, items + inventory + equipment, loot
  tables — all data (JSON schemas) driven from Lua, validated on load.
- [ ] **G14 — Combat.** Hitbox/hurtbox shapes on skeleton joints, animation
  events/notifies and root motion (extends G8), damage pipeline, lock-on
  targeting, NPC combat behaviour-tree leaves.
- [ ] **G15 — Camera rigs.** Orbit/follow camera with collision
  (sphere cast), lock-on framing, smoothing, cutscene camera tracks.
  - [x] **G15.1 Orbit / strategy rig** (design:
    [`docs/design/cozy-builder.md` §4.2](docs/design/cozy-builder.md#42-camera-rig-g151-orbit--strategy-rig)):
    a generic `CameraRig` component (focus, yaw, pitch, distance; pitch
    easing with log-distance; free yaw or yaw steps), every degree of
    freedom on an exact critically damped spring (Holden 2021, Lowe 2004;
    log distance for uniform zoom), key / stick / edge-scroll pan, grab-the-
    world drag pan with inertia, zoom toward the cursor, ground-following
    focus height and camera ground clearance, soft bounds, framing via
    `frame_box()`; optional `CameraRigInput` mapping G5 actions; remote
    `camera.rig.get / set / frame`, quat-mcp tools, Lua. *(needs G5.1)*
  - [x] **G15.2 Third-person follow rig** (#309, design:
    [`docs/follow-rig.md`](docs/follow-rig.md)): a generic `FollowRig`
    component following a target entity — target-local pivot offset,
    camera-relative shoulder offset, look height; yaw / pitch / distance
    targets with limits on G15.1's exact critically damped springs (separate
    position, vertical, rotation, zoom and shoulder half-lives); look-ahead
    along the target's velocity; cuts on teleports; collision by A10.1
    sphere cast from the pivot (shoulder cast too), pulling in at once and
    easing out, ignoring the target's own bodies; optional
    `FollowRigInput` (G5 actions); a Lua `on_camera` hook between the solve
    and collision; `camera.active` / `camera.set_active` in Lua and one
    path for choosing the game camera (Inspector, Lua, `QUAT_GAME_CAMERA`,
    remote `camera.active.*`); remote `camera.follow.get / set` and the
    quat-mcp tools; Coin Collector on the rig. Lock-on framing stays with
    G14 (it plugs into the same solve → hook → collision order).
  - [ ] **G15.3 Cutscene camera tracks** on G18 splines.

**Generic building blocks for game projects** (first consumer: the Cozy
Builder, G16; design: [`docs/design/cozy-builder.md`](docs/design/cozy-builder.md)).
Everything here is engine code with generic names; game rules never enter
the engine.

- [ ] **G17 — Game modules (extension points).**
  - [x] **G17.1 Native game modules.** A game registers its own components
    (field tables → codec, remote schema, Lua, inspector rows; no ImGui in
    games), stateless systems in named phases (input / pre_physics /
    post_physics / post_transform / pre_render) with ordering, remote
    methods with JSON Schemas, Lua modules, G5 action maps, G6 screens and
    G11 save chunks through an `engine::game::Registrar`, with services
    (physics queries, terrain edits, dynamic meshes, assets, WorldClock,
    season, weather, job pool, command stack) behind Vulkan-free headers.
    Static C++ libraries are linked into per-game player + editor executables
    by the SDK's `quat_add_game()`: explicit generated registration, no
    plugin DLLs (no stable C++ ABI, macOS signing). `game.json` format 2
    adds `modules`, `mcp` and an `engine` version range; format 1 stays
    valid.

    **Layering rule + CI**: nothing in this repository depends on a game or
    on the in-tree samples, enforced by a `layering_check` CTest and a
    `QUAT_BUILD_SAMPLES=OFF` CI entry. Games build only against the
    installed SDK (P8). *(needs P8, S9, P4 #55, G7 #22)*
    *Done:* `engine/game/{module, fields, module_set, json_schema, player}.hpp`,
    the player libraries (`quat3d::player*`), `quat_add_game_module()`,
    format 2, coin-collector ported (guide: docs/game-modules.md, which
    lists the differences from the design sketch). UI screens and save
    chunks fail the boot until G6.1 / G11.1; `Services` grows as E1, G19,
    R23.2 and R25 land.
  - [ ] **G17.2 Declared game MCP tools and skills.** Module methods carry
    MCP metadata (tool name, Markdown description from the project's `mcp/`
    folder, annotations); `rpc.methods` returns schemas + metadata and
    quat-mcp registers them as dynamic tools on connect (name and
    collision checks, `tools/list_changed`), with no Rust code per game;
    game skills from `<project>/mcp/skills/` served beside A12's. The game
    repository's `.mcp.json` runs the SDK's matching `quat-mcp`. *(needs
    G17.1, A12 #83)*
- [x] **G18 — Splines and curve networks.** ([`docs/splines.md`](docs/splines.md))
  - [x] **G18.1 `Spline` component + curve library**: centripetal
    Catmull-Rom (Yuksel et al. 2011), cubic Bézier and polylines with
    per-point width / height / tags; arc-length tables and even-spacing
    sampling; up-locked and rotation-minimising frames (Wang et al. 2008);
    closest point, XZ intersections, offsets, bounds; ground projection via
    `GroundHeightFn`; codec, remote `spline.*`, MCP, Lua.
  - [x] **G18.2 Curve networks**: endpoint snapping, splits at crossings,
    node classification (end / bend / T / X / n-way), ids stable under
    local edits. *(needs G18.1)*
  - [x] **G18.3 Stroke capture**: pointer drag → ground hits → resample,
    Ramer–Douglas–Peucker, Schneider (1990) cubic fit → spline; loop
    closing, straight segments; shared by games and the editor's spline
    gizmo. *(needs G18.1, G5.1)*
- [ ] **G19 — Terrain editing.**
  - [x] **G19.1 Edit layers**: an ordered, serialised list of stamps
    (polygon / curve capsule / circle with falloff): flatten to a height or
    plane, raise / lower, smooth, paint material channels and a grass mask;
    applied after generation per tile, deterministic (CPU reference + GPU
    path on R10.2 tiles), region-limited recompute that refreshes the
    terrain pass, Jolt height fields, Scatter revisions, the grass mask and
    nav regions; `terrain.edit.*` remote / MCP / Lua and a `TerrainEdits`
    service. *(needs R10.2)*

- [ ] **G21 — RTS building blocks** *(owner, 2026-12-01: "RTS could be the
  engine's edge". The sample RTS skirmish is v0.6.0's shipped game; proposal
  #325)*. Generic engine blocks with Lua and MCP parity (A14.4); game rules
  stay in the game. These build on G15.1's strategy camera, terrain, the
  navmesh, G2 behaviour trees and instanced GPU rendering. Design:
  [`docs/design/rts.md`](docs/design/rts.md) (staging in its §15). Owner's
  decisions (2026-12-02, all §18 recommendations): a fixed-point simulation
  at 20 Hz; combat, economy and production in C++, with Lua for AI and
  missions acting through commands; CPU paths first, and GPU stages on by
  default in v0.6.0 only if the CPU/GPU equality tests pass on all three OSes;
  simulation-only replays in G21.0; 1 km² maps for v0.6.0, designed for
  4 km²; two factions of about six unit types, with CC0 stand-in art in the
  public repo and paid art only in packaged builds; skinned instancing for all
  games, lifting `never_cull` in G21.4a with its own tests.
  - [x] **G21.0 Simulation core** (L). An `engine_sim` library: `Fix32` and
    `Angle16` math, the fixed-tick scheduler with render interpolation,
    `SimId` storage, the sim RNG, commands and their scheduler, `sim_state`
    serialisation, a per-tick state hash, record and replay, a cross-OS
    golden-hash test, `units.spawn`/`units.query`, and `sim.*` MCP and Lua.
    - [x] **G21.0.1** `Fix32` / `Angle16` fixed-point math, the sim RNG, the
      sim-rules lint and cross-OS math golden hashes (#456).
    - [x] **G21.0.2** `SimId` storage, commands and their scheduler, the
      fixed-tick scheduler, `sim_state` serialisation and the per-tick hash
      (#461).
    - [x] **G21.0.3** Record and verified replay, and the cross-OS golden
      skirmish hash test (#462).
    - [x] **G21.0.4** The `sim_world` component and the session in Play,
      `units.spawn` / `units.query`, `sim.*` remote / MCP / Lua (#463).
  - [x] **G21.0b Map bake** (M, after G21.0). An `*.rtsmap` holding the
    movement grid, sectors and portals, baked from terrain, colliders and the
    navmesh, with a stale check and `rts.map.bake`.
    - [x] **G21.0b.1** The `*.rtsmap` format, the integer bake (costs, size
      classes by distance transform, sectors, portals and their links), the
      untrusted-input parser, the stale check, the scene gatherer (terrain,
      static box colliders, optional navmesh agreement) and the cross-OS
      golden hash.
    - [x] **G21.0b.3** Bakes that do not block the frame (#611): `async` bake
      and check jobs (the scene read a few rows per frame and restarted if it
      changes, the bake and write on a worker taken on a fixed poll in
      reproducible runs), `rts.map.job` status and cancel over remote,
      quat-mcp and Lua, a cached stale check, and the Simulation section's
      map path, Bake / Check buttons, progress bar and stale badge.
    - [x] **G21.0b.2** `rts.map.bake` / `rts.map.status` over remote,
      quat-mcp (`rts_map_bake`, `rts_map_status`) and Lua, writing and
      reading the sidecar file (the design's editor button follows in G21.0b.3,
      once the bake no longer blocks the frame).
  - [ ] **G21.1 Selection and orders.** Box selection from a screen rect to
    entities (GPU-assisted for large counts), control groups, a command queue
    (move, attack, build, patrol), and formations.
  - [ ] **G21.2 Crowds.** Local avoidance (RVO/ORCA or Detour's crowd) and
    flow fields for large groups sharing a goal, with a GPU path for large
    counts and a CPU reference where determinism matters.
  - [ ] **G21.3 Fog of war.** A GPU visibility grid fed by sight radii, with a
    rendered overlay and Lua and MCP queries.
  - [ ] **G21.4 Crowd animation.** Animation LOD and crowd rendering for
    thousands of units: vertex-animation textures, or shared animation updates
    per clip and time bucket.
  - [ ] **G21.5 RTS sample skirmish** (v0.6.0). Single player against a G2 AI
    opponent, with G6.1 UI (HUD, unit panel, minimap), packaged on every OS.
  - [ ] **G21.6 Deterministic lockstep multiplayer** (later). A deterministic
    simulation end to end (`det_math`), command lockstep and desync detection.

## E — Editor (production readiness)

- [x] **E1 — Undo/redo.** Command stack covering every editor and remote edit.
  The stack is an engine library (`core::CommandStack` in `engine_core`:
  apply / revert, drag merging, transactions, memory budget, clean marker)
  that games use at runtime too (G16), not editor-only code. Three PRs:
  - [x] **E1.1 The library** (`include/engine/core/command_stack.hpp`, an SDK
    stable header; [`docs/command-stack.md`](docs/command-stack.md)):
    `Command` (apply / revert / label / bytes / merge id), `CommandStack`
    (execute, undo, redo, merging, transactions, a byte and entry budget,
    the clean marker, history), `LambdaCommand` and `ValueEdit<T>`.
  - [x] **E1.2 The editor** (`docs/command-stack.md`): inspector edits (drag merging), gizmo
    transforms, create / delete / re-parent / rename, add / remove
    component, through the stack; Edit > Undo / Redo and Ctrl+Z / Ctrl+Y /
    Ctrl+Shift+Z in the E8 command registry; a dirty marker.
  - [x] **E1.3 Remote:** `scene.create` / `update` / `remove_components` /
    `destroy` / `set_parent` / `duplicate` / `clear` / `batch` record into the
    editor's history (a recording call filter on the RPC server); `edit.undo`,
    `edit.redo`, `edit.history` and the quat-mcp tools `edit_undo`,
    `edit_redo`, `edit_history`.
- [x] **E2 — Project + asset database.** Project file, stable asset GUIDs
  instead of paths, import settings. Design and staging:
  `docs/design/asset-db.md` (owner decisions in its §12).
  - [x] **E2.0 Design** (#646).
  - [x] **E2.1 Asset database core**: `.meta` format, GUIDs, scan + index +
    cache, duplicate handling, `core::rename_confined`; `asset.info`,
    `asset.resolve`, `guid` on `asset.list`.
  - [x] **E2.2 GUID-keyed `AssetId`**: manager invalidation by GUID, built-in
    data-root metas with fixed GUIDs, hot reload through the index.
  - [x] **E2.3 `AssetRef` in scenes**: scene format 3, reference scanner,
    `quat-pack` index, `asset.migrate` / `quat-assets`, `asset.references`.
  - [x] **E2.4 Import settings**: per-kind schemas, the cooker reads them,
    cook stamp, `asset.set_import`.
  - [x] **E2.5 Editor**: browser rename / move / delete / duplicate, Import
    inspector, Relink; `asset.move`, `asset.delete`.
- [ ] **E3 — Prefabs.** Saved entity trees with instances, overrides, nested
  prefabs and variants (RTS unit tiers, mods). Design and staging:
  `docs/design/prefabs.md` (owner questions in its §13).
  - [x] **E3.0 Design.**
  - [ ] **E3.1 Prefab asset**: `prefab` kind, node ids, resolve for nested
    prefabs and variants, `PrefabLibrary`, packager; `prefab.read`,
    `prefab.create_variant`.
  - [ ] **E3.2 Instances in scenes**: overrides diff / apply, scene format 4,
    `scene.spawn_prefab`, `prefab.create` / `instance` / `unpack`, Lua and MCP.
  - [ ] **E3.3 Propagation**: reconcile on prefab change, orphaned overrides,
    `prefab.update`, `prefab.diagnostics`.
  - [ ] **E3.4 Apply / revert and spawning**: E1 undo for apply, template and
    batch spawn with a measured budget, `prefab.apply` / `prefab.revert`.
  - [ ] **E3.5 Editor**: Create Prefab, Inspector overrides, Apply / Revert,
    prefab stage.
  - [ ] **E3.6 RTS fit**: unit definitions name a prefab, crowd renderer reads
    resolved prefabs, mod shadowing, lockstep data hash. *(needs G21.1)*
- [ ] **E4 — Workflow.** Multi-select, copy/paste, snapping, focus, search.
- [ ] **E5 — Preferences + layouts.** Persisted settings, key bindings.
- [ ] **E6 — Asset thumbnails + previews.**
- [x] **E7 — Build & export dialog** (drives P4). File → Build & Export…:
  host target, output folder, shipping/development, optional smoke test;
  runs `quat-pack` in the background with progress, its log and a "Show in
  folder" toast. Restyled on E8's widget kit, toasts and command registry
  when those land.
- [x] **E8 — Editor UI/UX redesign** *(owner request, top editor priority)*.
  A coherent, modern editor on par with Unreal 5 / Godot 4 / Blender:
  - [x] **E8.1 Design system** (`src/editor/ui/`): theme tokens (dark + light,
    one accent, semantic colours), Inter + JetBrains Mono + an icon font,
    DPI-aware sizing and spacing scale, and a widget kit — property grid
    rows (label column, reset-to-default, tooltips), XYZ-coloured vector
    fields, component headers (icon, enable toggle, ⋮ menu), search fields,
    icon buttons/toolbars, toasts, empty states.
  - [x] **E8.2 Shell**: main menu, main toolbar (play/pause/step, gizmo mode +
    space, snapping, camera speed), status bar (FPS/frame time, sim state,
    selection, remote/MCP connection), viewport as a dock panel with an
    overlay toolbar (view modes, stats), default layout + reset, layout
    persistence, a command palette (Ctrl+P) and consistent shortcuts.
  - [x] **E8.3 Core panels** on the kit: Hierarchy (search, type icons,
    F2 rename, drag re-parent, context menu), Inspector (property grid,
    searchable Add Component), Asset browser (breadcrumbs, grid/list, search,
    type icons), Console (A5 log ring, filters). The hierarchy visibility
    toggle moved to E8.4: the engine has no per-entity visibility yet.
  - [x] **E8.4 Feature panels and follow-ups**: migrate the panels still on
    plain ImGui (Physics, Animation preview, the behaviour editor's toolbar
    and nodes, the Grass and Audio inspector sections) and those of later
    PRs (particles, scripts) to the kit (the upscaler settings were already
    on it, as part of the Renderer panel); hierarchy visibility
    toggle and an entity enable toggle (need an engine-side visible /
    enabled concept honoured by every draw path, not editor state in the
    ECS); wire Undo / Redo to E1's command stack; ImGui 1.92 dynamic font
    textures in `ImGuiPass` (free font scaling, thumbnails for E6).
    Progress: the `visibility` component, its derived `Hidden` / `Disabled`
    tags and `visibility_system` (b1), the raster draw paths (b2: colour,
    shadows, GI voxelisation and rain occlusion through the shared draw
    lists, picking, point lights, the sun, instanced draws, decals, biome
    foliage) and the Hierarchy's eye toggle and Enable / Disable context
    entries (b4, which write the component) are in; b3 (#660, #661) takes
    hidden entities out of particles, fog, grass, ocean and terrain draws and
    disabled ones out of physics, characters, joints, scripts, behaviours,
    navigation, animation and audio. The panels are on the kit: Physics and
    Animation (#645, #653), Grass (#655), Audio (#659), Scripts (#663),
    Particles (#662) and the behaviour editor's toolbar and canvas (#665).
    ImGui 1.92 dynamic font textures (E8.4c) are in `ImGuiPass`
    (`ImGuiTextures`): glyphs bake on demand, any font size, no atlas rebuild
    on a DPI change.
    Done in the #52 follow-up PR: a forced `QUAT_EDITOR_THEME` is not saved;
    re-parenting under a zero-scaled parent is refused; scene paths must be
    valid UTF-8; escaping file symlinks are not listed; snap steps are
    clamped; swatch text follows the swatch's luminance.
  - **Verification:** real editor screenshots (headless capture of the
    docked editor) with before/after images for every slice:
    `scripts/editor-screenshots.sh` and `docs/screenshots/editor/`; the CI
    screenshot job captures the editor at 1600x900 once it adopts that
    script's settings. Done in #694 (#312): seven standing CI editor rows
    (Renderer + Console, Physics + rotate gizmo, Animation + scale gizmo,
    Behaviour graph, Grass + Stats, light theme + command palette, Build &
    Export dialog) through the `QUAT_EDITOR_STATE` capture hooks; the
    Profiler tab stays uncaptured (live timings).

---

## Games (built on the engine, not part of it)

Games live in **their own repositories** and build against a tagged engine
SDK (P8) through `find_package(quat3d CONFIG)`. They use only its stable
public headers, Lua, data and the remote/MCP API. Each game repository has
its own ROADMAP, STATUS and CI. The items here track each game's phases and
their **engine** dependencies, so that engine priorities stay visible.
Engine items never depend on game items.

- [ ] **G16 — Cozy Builder** *(owner's target game)*: a Tiny Glade-style,
  exterior-only, no-fail-state town builder with a ~60° tilted strategy
  camera, freehand walls / paths / fences / ivy and sketched building
  footprints procedurally generated with detail (stones, crenellations,
  gates, windows, doors, straight-skeleton roofs), adapting to the terrain,
  with day / night, weather and seasons for mood. The setting is a medieval /
  fairy-tale village. Repository: `cozy-builder`, which the owner creates
  and connects to Claude's GitHub app. Design:
  [`docs/design/cozy-builder.md`](docs/design/cozy-builder.md) (Part II
  moves to the game repository in G16.1).
  - [x] **G16.0 Design.** The document above: engine / game split, game
    modules, engine capabilities, generation rules, MCP tools, assets,
    performance targets, tests, phasing.
  - [ ] **G16.1 Project skeleton in the `cozy-builder` repository.**
    Needs from the owner: the empty repository, connected to Claude's GitHub
    app. SDK releases download from public GitHub Releases with no token.
    Then:
    - `engine.lock` and CI against the SDK tag (build, tests, Linux
      screenshots, an SDK-bump PR flow);
    - Part II of the design moved there;
    - `game.json` format 2 and module registration;
    - the fixed meadow scene (terrain + grass + WorldClock + SeasonState);
    - the camera rig with the owner's numbers and the input map;
    - `cozy_builder_tests`;
    - the asset fetch script with SHA-256 + licence records and a seasonal
      inventory.

    It runs and packages. *(needs P8, G17.1, G5.1, G15.1, P4 #55)*
  - [ ] **G16.2 Walls.** Strokes → wall curve network, junction rules
    (pillars, corner towers), profile sweep with terrain adaptation, stones
    in courses, crenellations, box colliders, picking, erase, ghost +
    validation; `build_wall_path`, `build_remove`, `build_query`,
    `build_validate`. *(needs G18.1–G18.3, R23.1, R23.2, R9.5)*
  - [ ] **G16.3 Buildings and roofs.** Footprints, merge groups, floors,
    CGA-style façade rules (door near a path, windows by bay),
    straight-skeleton hip / gable / mansard roofs and cone tower roofs,
    foundation flattening + plinth, towers; `build_house`, `build_tower`,
    `build_styles`. *(needs G16.2, G19.1, R23.1)*
  - [ ] **G16.4 Paths, gates, fences, ivy.** Brush-painted paths (terrain
    paint + decals + stepping stones), gates where paths cross walls and
    fences, ivy growth; `build_path`, `build_fence`. *(needs G16.2, G19.1,
    R24, R9.5)*
  - [ ] **G16.5 Decoration and mood.** Free props with surface alignment,
    foliage brush, lamps on at dusk from `SkyState`, window glow, weather
    presets; `build_place`, `build_paint_foliage`. *(needs R9.5, R22.1 #87,
    R13.1 #64, A6 #19)*
  - [ ] **G16.6 Build UI, undo / redo, save / load.** Tool bar, style strip,
    mood panel, menu + slots, autosave; `build_undo` / `build_redo`.
    *(needs G6.1, E1, G11.1)*
  - [ ] **G16.7 MCP and the `build-town` skill.** G17.2 declarations for
    every `build.*` tool, the skill, a demo town built from a command list,
    golden screenshots (noon / dusk / night / rain) in the game
    repository's CI. *(needs G17.2, G16.2–G16.6, #20's screenshot harness in
    the SDK)*
  - [ ] **G16.8 Scale and polish.** The performance targets (design §7) on
    a stress town, GPU detail generation where budgets miss, grow-in
    animations, tilt-shift DoF, a packaged release. *(needs R9.4, R23.3,
    R20 #79, R4 #82)*
  - [ ] **G16.9 Ambient life** *(optional, late phase)*: villagers, sheep
    and birds. Villagers and sheep use `NavAgent` + behaviour trees, birds
    are boids flocks, and the navmesh is refreshed on edits. *(needs R23.2)*
  - [ ] **G16.10 Seasons.** A climate profile; per-asset seasonal variants
    (ramps, leaf drop, blossom, bare variants); snow affinity in styles;
    roof snow caps; path `snow_clear`; seasonal audio and decorations; the
    season dial; four-season golden screenshots. *(needs R25.1–R25.3,
    G16.5; runs beside G16.6–G16.8)*

  Later, by default and not yet scheduled: generated maps (after the fixed
  meadow), gamepad support (after desktop), and water and bridges (after
  R16, with R25.4 freezing), which come before G16.9 ambient life. The
  default season pace is a 40-minute year with a 12-minute day, with a
  "follow the real calendar" option.

---

## History (phases 1–14)

Completed under the original phase plan (see `PHASES.md` in git history for
full per-slice notes):

1. **Foundation** — CMake + vcpkg, SDL3 window, Vulkan device, swapchain, VMA.
2. **Render graph** — Slang cooking + reflection, pipeline cache, descriptor
   buffers, render graph with automatic sync2 barriers.
3. **Assets** — asset manager, glTF meshes/textures, PBR material interface,
   deferred GBuffer + lighting + tonemap.
4. **ECS** — entt scene, systems, camera, glTF scene graph, PBR direct lighting.
5. **Animation** — skeletons, clips, animator, GPU skinning (compute), blending,
   state machine.
6. **Physics** — Jolt world, colliders/rigid bodies, character controller,
   triggers.
7. **Lighting** — CSM shadows, clustered point lights, sky, forward
   transparency, physically based transmission, IBL, texture mips/transforms,
   clearcoat, specular AA.
8. **Post** — TAA, bloom, auto-exposure.
9. **Editor** — ImGui docking shell, viewport, hierarchy, inspector, asset
   browser, animation preview, physics debug, gizmos/picking, play mode,
   scene save/load.
10. **Async loading / hot reload** — *not done; moved to R1–R3.*
11. **Atmosphere** — Hillaire sky LUTs, volumetric clouds, dynamic IBL.
12. **Terrain** — seeded generation + erosion, chunked LOD, Jolt height
    fields, seamless streaming.
13. **NPCs** — Recast navmesh, nav agents, behaviour trees, click-to-walk and
    patrol routes.
14. **Networking** — GameNetworkingSockets transport, snapshot replication,
    client-side prediction.
