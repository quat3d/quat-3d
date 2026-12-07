# Development guide

How to build, test and contribute. Architecture rules and coding conventions
are in [`CLAUDE.md`](../CLAUDE.md); the plan is in [`ROADMAP.md`](../ROADMAP.md);
the current state is in [`STATUS.md`](STATUS.md).

## Workflow

- Pick the next item from `ROADMAP.md` in the stated priority order (check
  `STATUS.md` for anything already in flight).
- Commits are titled `[<item ID>] <what changed>`, e.g. `[S1.3] fix cascade
  split overflow`; multi-commit items use `[<ID>.<n>]`.
- Before committing: the build is warning-free and `ctest` passes.
- New behaviour gets a GoogleTest case in `tests/<module>/<topic>_test.cpp`
  (picked up automatically by `tests/CMakeLists.txt`). Do not add new
  `run_*_self_test()` functions to engine sources.
- Tick the roadmap checkbox in the commit that completes an item, and update
  `docs/STATUS.md` at the end of each work session.

## Adding features without central lists (S9)

A feature adds its own files. Each registration point is a directory, and
the build generates the list of what it holds, so parallel branches do not
conflict on shared tables (`cmake/QuatRegistration.cmake`, and the
`registration_generator` CTest):

| To add | Add a file | Registered by |
|---|---|---|
| A source file of a module | `src/<module>/…` and one line in `src/<module>/CMakeLists.txt` | the module's own CMake file (the root `CMakeLists.txt` only adds module directories) |
| A scene-codec component (scene files, remote API, Lua) | `src/scene/codec/<name>.cpp` defining `engine::scene::codec::register_<name>(ComponentRegistry&)` | generated from the directory; its `order` and `after` (what it must follow) are in the same file, see `src/scene/codec/README.md`; Play/Stop and Duplicate copy it through the codec's `snapshot` / `duplicate` hooks (`typed_codec<T>` fills them) |
| A remote command module | `src/remote/world/<name>_commands.cpp` defining `register_<file stem>(RpcServer&, const ContextPtr&)` (`*_command*.cpp` names are reserved for modules) | generated from the directory; a method name registered twice fails `CommandModules` tests |
| An Inspector section, or a component's icon | `src/editor/inspectors/<name>.cpp` specialising `ComponentInspector<T>` and defining `register_<name>_inspector(InspectorRegistry&)`, whose entry declares its `order`, `after` and the component's Add Component `icon` (an entry without `draw` only declares the icon) | generated from the directory |
| A Lua API group (a global table scripts see) | `src/script/api/<name>.cpp` defining `engine::script::detail::register_<name>(LuaVm&, ApiContext&)`, which exposes its globals with `vm.expose` | generated from the directory; groups register independently, and two groups exposing one name fail `ScriptApiGroups` tests |
| A quat-mcp tool group | `tools/quat-mcp/src/server/<area>_tools.rs` with `#[tool_router(router = <area>_tools)]` | one line in `tool_groups!` (`server/mod.rs`); parameters in `params/<area>.rs` with one line in `param_groups!` |

The registered name is the file's stem. Tests check that each generated
table matches its directory, so a file that registers under another name
fails CI. The directories are globbed with `CONFIGURE_DEPENDS`, which Ninja,
Makefiles and Visual Studio re-check on every build; with another generator
(Xcode), re-run CMake's configure after adding or removing a registration
file. Games do not use these directories: they register components and
methods at boot (`ComponentRegistry::add`, or G17.1's game-module Registrar).
The quat-mcp lists are kept alphabetical, so parallel additions land on
different lines.

No test pins a whole order. The order tests check what the order is for:
each entry comes after what it lists in `after`, order values are distinct,
and `transform` comes first. A new component edits only its own files. Two
branches that pick the same order value fail CI; they don't conflict in a
file.

## Build presets

| Preset | Use |
|---|---|
| `debug` | clang + libc++, validation layers on |
| `release` | clang + libc++, optimised, Tracy compiled in (`ENGINE_PROFILE=ON`) |
| `windows-release` | MSVC 2022 (run from an x64 developer prompt), `x64-windows` triplet |
| `macos-release` | Apple clang, `arm64-osx-14` triplet (macOS 14 minimum), MoltenVK — sets `ENGINE_DESCRIPTOR_SETS_FALLBACK=ON` |

CMake options: `ENGINE_EDITOR` (default ON), `ENGINE_PROFILE` (the Tracy
client, R4: default ON for Debug / RelWithDebInfo, OFF for Release; it also
selects the vcpkg manifest feature `profiling`, so OFF builds never build
Tracy; see [`profiling.md`](profiling.md)),
`ENGINE_DESCRIPTOR_SETS_FALLBACK` (macOS / drivers without descriptor buffers;
with it, `QUAT_FORCE_DESCRIPTOR_SETS=1` runs the macOS classic-sets path on any
device — use it to reproduce MoltenVK-only failures on Linux),
`ENGINE_PACKAGE_BUILD` (release archives: no source-tree paths compiled in —
the game finds `assets/` + `cooked/shaders/` next to its executable or in
`QUAT_ASSET_ROOT`; see `src/app/asset_root.hpp`).

Targets: the engine libraries (`engine_core`, `engine_rhi`, `engine_renderer`,
`engine_scene`, `engine_physics`, `engine_animation`, `engine_terrain`,
`engine_nav`, `engine_net`, `engine_remote`, `engine_audio`, `engine_project`,
`engine_asset_db` (asset GUIDs, `.meta` sidecars, the scanned index and the packaged `assets.index`, E2; graphics-free),
`engine_sim` (the deterministic fixed-point simulation core, G21; no float in
its sources, see `tests/sim/sim_rules_test.cpp`), `engine_editor`), the `game` executable (the editor when `ENGINE_EDITOR` is
on), `quat-player` (the runtime player games ship with — always without the
editor) and `quat-player-shipping` (the same with remote control compiled out,
`QUAT_SHIPPING`; what shipping packages contain), the game packager
`quat-pack` (`engine_pack`) and `quat-assets` (migrate a project to asset GUIDs, find referrers; same library), the offline cooker (`engine_cook` + the
`quat-cook` CLI, never linked into the game or the players) and the
GoogleTest suite `engine_tests` (`tests/`). `ENGINE_EDITOR` is a per-target
definition (the `engine_editor_build` interface target), not a global one, so
one editor build produces both executables from the same application sources
(`game_world` / `game_world_runtime` are the two builds of the window-free
world layer).

## GPU requirements

Vulkan 1.3 with dynamic rendering and synchronization2, plus
`VK_EXT_descriptor_buffer` (or the `ENGINE_DESCRIPTOR_SETS_FALLBACK` build).
The CDLOD terrain (R27.2) also needs `shaderSampledImageArrayNonUniformIndexing`:
its height pages are one sampled-image array indexed per patch. NVIDIA, AMD,
Intel, Mesa (lavapipe included) and MoltenVK have it; without it the terrain
pass fails to create and no terrain is drawn (the GPU terrain tests skip). A
uniform-index fallback is ROADMAP R27.2.5. Startup logs the device and driver
(`[rhi] selected GPU:` / `[rhi] driver:`), the lines to quote in a GPU bug report.

## Testing

```sh
ctest --test-dir build/release --output-on-failure
./build/release/engine_tests --gtest_list_tests       # every test
./build/release/engine_tests --gtest_filter='-Gpu*'    # device-free tests only
./build/release/engine_tests --gtest_filter='Nav.*:Ai.*'
./build/release/engine_tests --validation              # GPU tests under the validation layer
./build/release/engine_tests --sync-validation         # ... plus synchronization validation (hazards)
./build/release/engine_tests --require-gpu             # fail (not skip) GPU tests without a device
./build/release/engine_tests --test-timeout=30         # per-test watchdog limit (default 300 s, 0: off)
./build/release/engine_tests --test-progress           # name each test on stderr as it starts
ctest --test-dir build/release -L '^gpu-smoke$'        # the GPU smoke subset pull-request CI runs
```

**Per-test watchdog (`--test-timeout=<s>` / `QUAT_TEST_TIMEOUT`, default
300 s).** Every test, and every set-up / tear-down step around it (global
environments, suite fixtures, the GPU context shutdown), runs under a
limit. A step past it ends the run: `[  HUNG    ] <Suite>.<Test> has run for
N s`, then every thread with its stack, and exit code 124.
- Windows: thread descriptions, and dbghelp stacks walked over a copy taken
  while the thread was suspended, named from the PDB that `engine_tests`
  links with `/DEBUG`.
- Linux: name, state and kernel wait channel from `/proc`, then each
  thread's `backtrace()`.
- macOS: the test's stack.

The dump writes to the stderr descriptor directly, so a test hung while
holding a C runtime stream lock cannot block it. The default is about 5x the
slowest CPU test measured on CI (`MountainScene.FileDecodesStrictly`, 63 s
on macOS; the slowest on Windows takes 15 s). The Windows and macOS GPU steps
set 700 s: on master the Windows lavapipe + validation step's stderr was
silent for at most 342 s. The slowest Linux lavapipe GPU test takes 9.5 s.
`--test-progress` / `QUAT_TEST_PROGRESS=1` prints `[ RUN      ]
<Suite>.<Test>` to stderr as each test starts. CI sets it where
`GTEST_BRIEF` hides GoogleTest's own lines: stdout is block-buffered in a
pipe, so its last lines are lost when a run is killed. See
`tests/support/test_watchdog.hpp` (#361).

**GPU smoke subset (label `gpu-smoke`).** `engine_tests_gpu_smoke` runs a
few `Gpu*` suites per area (device creation, memory, descriptor buffers, the
validation message path, the render graph, and one or two suites per pass
family: skinning, shadows, GBuffer, lighting, sky, particles, bloom,
tonemapping, ImGui, terrain, instance culling, a material shader, the whole
deferred scene). Pull-request CI runs it on lavapipe instead of the whole GPU
suite (see "CI"). The list is `ENGINE_GPU_SMOKE_SUITES` in
`tests/CMakeLists.txt`; configure fails if it names a suite no `TEST` /
`TEST_F` defines (a `TEST_P` suite's names carry an instantiation prefix),
and `engine_tests_gpu_smoke_matches` fails if any suite selects no test of
the built binary (e.g. compiled out).
Add a suite there when a new pass family has no smoke coverage, and keep it
cheap: the whole GPU suite still runs in the merge queue and on master.

**Validation (`--validation` / `QUAT_VALIDATION=1`).** The shared GPU
device runs under `VK_LAYER_KHRONOS_validation`, and every error-severity
message fails the test that was running when it arrived, as
`Vulkan validation error in <Suite>.<Test>: <message>` (the fixture's sink,
`quat::test::report_validation_message`, passed as
`Device::CreateInfo::on_debug_message`). Errors outside any test (objects
leaked at device destruction, after the last test) fail the run. Warnings
are only logged. Asking for validation without the layer installed is an
error: there is no device, so GPU tests skip, or fail under
`--require-gpu` — a run never silently loses validation. Install the layer
with `apt-get install vulkan-validationlayers` (Linux) or the Vulkan SDK
(Windows; CI registers the SDK's `VkLayer_khronos_validation.json` under
`HKLM\SOFTWARE\Khronos\Vulkan\ExplicitLayers`, since the loader ignores
`VK_LAYER_PATH` in an elevated process). A test that creates its
own validated `Device` passes `quat::test::report_validation_message` too.

**Synchronization validation (`--sync-validation` /
`QUAT_SYNC_VALIDATION=1`).** Implies `--validation` and also enables the
layer's synchronization validation (`Device::CreateInfo::synchronization_validation`,
`VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT`): a missing or
wrong barrier is reported as a `SYNC-HAZARD-*` error even on lavapipe, which
runs commands one after another and so never shows the race itself. It is
slow; use it when a GPU test passes on lavapipe but fails on real hardware.
Its blind spot: it sees the resources a command names (copies, fills,
attachments, barriers), not what shaders reach through descriptor buffers or
buffer device addresses, which is most of this engine's compute work. A
clean run therefore does not prove a pass's barriers; check those by hand
against the render graph's declarations too (#389).

Without a GPU, point the Vulkan loader at Mesa's software driver:

```sh
VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json ./build/release/engine_tests
```

Test layout:

| Path | Contents |
|---|---|
| `tests/<module>/*_test.cpp` | Test cases (new tests go here) |
| `tests/support/expect_ok.hpp` | `ASSERT_OK` / `EXPECT_OK` / `ASSERT_ERR` for `std::expected` results |
| `tests/support/gpu_context.hpp` | Shared surface-less Vulkan device; start GPU tests with `QUAT_REQUIRE_GPU(ctx)` and name the suite `Gpu*` |
| `tests/support/test_watchdog.hpp` | Per-test watchdog and progress listener (installed by `tests/test_main.cpp`); `thread_dump.hpp` lists threads and stacks |
| `tests/support/render_readback.hpp` | GPU pass tests: `upload_mesh`, `render_to_host` (appends a read-back pass to a graph, runs it, returns the pixels), `read_rgba16f` (baked LUTs / probes) |
| `tests/legacy/` | Wrappers around the old `run_*_self_test()` functions, removed as their bodies migrate into `tests/<module>/` |

**Cooked tables.** Some CPU tables are cooked from GPU output and re-measured
by a test, so a change upstream fails that test instead of drifting
silently. Re-cook with the named command, paste its output and rerun the
check:

- `photometry::k_atmosphere` (`src/renderer/ambient_illuminance.cpp`), the
  sky illuminance and sun transmittance behind the dusk exposure curve:
  `engine_tests --gtest_also_run_disabled_tests --gtest_filter=GpuAmbientIlluminance.DISABLED_CookTable`,
  checked by `GpuAmbientIlluminance.TableMatchesTheAtmosphereLuts`. Re-cook
  after any change to `lib/atmosphere.slang`, the transmittance /
  multi-scattering / sky-irradiance bakes or the `atmosphere` group's
  defaults, then check `photometry::k_dusk_illuminance_lux` (its knees are
  this table's values at -8, -6, 0 and +6 deg;
  `AmbientIlluminance.DuskKneesAreTheReferenceSunsLandmarks`). At run time
  the renderer does not read this table: `AtmospherePass` cooks one from its
  own LUTs after every bake (`photometry::cook_ambient_table`, the function
  the cook test prints with; #271), so a tuned `atmosphere` medium is
  followed. `k_atmosphere` is the default medium's, the deterministic
  reference for tests and callers without a renderer.


## Script hot reload

Editor builds watch `assets/scripts/` (and its subdirectories present at
startup) while running (`QUAT_SCRIPT_HOT_RELOAD=0` turns it off, `=1` turns
it on in non-editor builds). Saving a `.lua` file recompiles it; while
playing, its instances restart with the new code, and a compile or load
error keeps the previous version running (the error shows under **Stats →
Scripts**, in the log, and in `script.list`). Outside Play the file is only
syntax-checked. See [`scripting.md`](scripting.md).

## Shader hot reload

Editor builds watch `assets/shaders/` and `assets/shaders/lib/` while running
(`QUAT_SHADER_HOT_RELOAD=0` turns it off, `=1` turns it on in non-editor
builds). Saving a `.slang` file recompiles it with the build's slangc (same
flags as `cmake/CompileShaders.cmake`, into `cooked/shaders/`) on a worker
thread; editing a library module also recompiles every shader importing it.
The next frame swaps the rebuilt pipelines in; replaced pipelines are
destroyed once the frames in flight are done.

- A compile error keeps the previous pipeline and cooked files; the
  diagnostics show under **Stats → Shaders** and on stderr
  (`ShaderHotReload::statuses()` for tools). A slangc run that takes longer
  than `Config::compile_timeout` (60 s) is killed and reported the same way;
  shutting down kills a compile in flight instead of waiting for it.
- A shader used only by one-shot work (a bake pass whose pipeline is gone)
  compiles but has no live pipeline to swap: it is listed as **restart**
  ("compiled; no live pipeline uses it - restart to apply").
- Edits that change the pipeline layout (a new binding, a changed descriptor
  type, a bigger push-constant block, a renamed entry point) are rejected the
  same way — the C++ side builds the layouts, so they need a restart.
- Passes opt in by creating pipelines through
  `PipelineCache::create_compute_pipeline` / `create_graphics_pipeline` and
  holding the returned `rhi::ManagedPipeline`, reading `handle()` /
  `layout()` when recording.
- `QUAT_SLANGC=<path>` overrides which slangc is used.

Offline cooking re-runs when the compiler changes, not only when a `.slang`
file does (#213): every cook command (engine shaders, materials, and a game's
materials through the SDK) depends on a fingerprint of slangc
(`cmake/QuatToolStamp.cmake`: SHA-256 of `slangc` and of libslang next to
it, plus `slangc -v`), and on spirv-val's when `ENGINE_VALIDATE_SHADERS` is
on. The fingerprint is taken on every build (about 0.4 s) and only a change
re-cooks, whatever the files' timestamps say.

## Descriptor bindings

Shaders declare resources by name only; no `[[vk::binding]]` (the
`ShaderSources.DeclareNoFixedBindings` test fails on one). A pass lists the
resources it binds as `rhi::BindingRequest`s, builds its set layout with
`rhi::reflected_bindings` and writes each descriptor at the slot reflection
returned. A resource group that needs a descriptor set of its own is a
`ParameterBlock<T>`: its members reflect as `g_block.member`, and Slang puts
the block after the shader's own globals (set 1 under them, set 0 in a
shader without any), so take the set from reflection too
(`TerrainCdlod::pipeline_set_layouts`).

`GraphicsPipeline::create` and `ComputePipeline::create` check every set
layout against what each entry point uses, read from its SPIR-V
(`rhi::spirv_entry_point_resources`): a missing binding, another descriptor
type, a smaller array or a stage the binding is not visible to fails
creation with the shader parameter's name. A hot reload runs the same check
before it swaps a shader in.

## Material shaders

Authored materials (ROADMAP A6) are Slang modules in
`assets/shaders/materials/<name>.slang` implementing `IMaterial`
(`assets/shaders/lib/material.slang`) and ending with
`export struct SurfaceMaterial : IMaterial = <their struct>;` — start from
`assets/shaders/templates/material.slang`. Select one on an entity with
`primitive.shader` (+ `shader_params`), in the inspector or over remote
control (`shader.*` methods, see [`remote-control.md`](remote-control.md#material-shaders-roadmap-a6)).

- Each material is linked against the pass driver module
  `lib/material_pass_gbuffer.slang` (link-time specialisation: the driver
  declares `extern struct SurfaceMaterial`) into
  `cooked/shaders/materials/<name>.gbuffer.spv`, offline by
  `cmake/CompileShaders.cmake` and at runtime by shader hot reload — one
  program and pipeline per material, same layout as the built-in GBuffer
  program. Saving the file hot-swaps it like any other shader.
- Materials cannot declare resources: everything comes in through
  `MaterialInput` (uv, world position, normal, view direction, time, the
  entity's material constants incl. two `shader_params` vec4s, and the
  built-in PBR result `standard`). A program whose reflection does not fit the
  pass layout is rejected.
- They run in the deferred pass only (emission is a GBuffer target the
  lighting pass adds; alpha below 0.5 cuts out). Shadows do not run the
  material: a cut-out hole still casts a shadow (the mesh's silhouette). The
  variant table in `include/engine/rhi/material_shader_names.hpp` is where
  `shadow` and `forward` variants go (ROADMAP A6 follow-up).
- Sources sent over remote control may not read other files: no `#`
  directives, no `__include`, no `import "<path>"`, and `import` only names a
  library module (`rhi::check_material_source`).
- Nor may they take the GPU down (issue #110). Inline SPIR-V (`spirv_asm`),
  `vk::` attributes and intrinsics, pointers (`T*`, `Ptr<T>`, `*p`, `&x`,
  `->`) and buffer device addresses (`ConstBufferPointer`, `RawBufferLoad`)
  are refused, and so are loops without an end (`for (;;)`,
  `while (true)`). Every loop needs a compile-time bound. Slang has no
  attribute that caps loop iterations at run time (`[MaxIters]` and
  `[unroll]` are only hints), so a loop bounded by data can still hang the
  GPU. The frame loop then reports the hang or device loss, writes a
  recovery save and exits (README, "When the GPU fails").
- Test material sources live in `tests/data/materials/`;
  `tests/support/material_shader_tree.hpp` builds a scratch project with the
  library modules cooked.

## Cooking assets

FBX files are converted, not cooked: `quat-cook --fbx <in.fbx> <out.glb>
[--report r.json] [--texture-root dir]` writes a validated GLB in metres,
+Y up, and `--fbx-inspect <in.fbx>` prints what the file holds. The output
can then be cooked like any glTF. See [asset-import.md](asset-import.md)
(#338).

`quat-cook <input.gltf|glb> <output.gltf|glb> [options]` (target
`quat-cook`) prepares a glTF for shipping. A `.glb` output is one binary
file; a `.gltf` output gets a `.bin` next to it. The input goes through the
runtime's own parse and validation (`parse_gltf`, `asset::decode_png_jpeg`
and its limits), so anything the cooker accepts the engine loads; already
cooked files can be cooked again (their meshopt streams are decoded first).
Cooked files target the engine: see the normal-map note below.

- **Import settings (E2.4).** With `--project <dir>` the input's `.meta`
  `import` object (`scale`, `up_axis`, `simplify`, `lods`, `lod_ratio`,
  `blend_to_mask`, `colliders`; see [remote-control.md](remote-control.md))
  drives the cook, and `quat-pack` passes it. A flag (`--lods`, `--simplify`,
  `--lod-ratio`, `--blend-to-mask`) overrides a stored value and says so on
  stderr (`--lods 2 overrides import.lods 3 stored in assets/m.glb.meta`).
  `scale` and `up_axis` put each scene's roots under one new `import_root`
  node (a uniform scale; Z up turns -90 degrees about X), so meshes, skins and
  animations keep their data. `--stamp` (with `--project`) writes
  `<output>.cook-stamp`: the cook version, content hashes of the source and
  of the buffers and images a `.gltf` names, the settings in effect and any
  other flags. `quat-cook --check --project <dir> [--asset <path>]` compares
  each model cooked under `<dir>/cooked/` with its stamp (`cooked`, `stale`,
  `uncooked`) and exits 1 when one is stale; `asset.set_import {recook}`
  writes into `cooked/` the same way.
- **Textures** become KTX2 with Basis Universal supercompression
  (`KHR_texture_basisu`, the PNG/JPEG is dropped), full mip chains generated
  in linear light (normal maps renormalised), resized to multiples of 4 as
  the extension requires. Normal maps use UASTC (+ RDO + Zstd) and are stored
  as X in RGB / Y in alpha so they transcode to BC5; everything else uses
  ETC1S. Occlusion-only images are stored single-channel (BC4 at runtime).
  Third-party viewers read such a normal map's RGB as (X, X, X); textures in
  that layout carry `extras.quat_normal_xy: true` (the engine itself reads
  the layout from the KTX2 descriptor). Use `--normal-layout rgb` for files
  meant for other viewers.
- **Meshes**: primitives sharing a vertex stream set are optimised together
  (meshoptimizer vertex cache, overdraw, vertex fetch; unused vertices are
  dropped), then quantised — normals / tangents as 8-bit octahedral
  (`KHR_mesh_quantization`), UVs and colours in [0, 1] as 16-bit unorm,
  positions as floats through the exponent filter, skin weights as bytes —
  and compressed with the meshopt codecs (`EXT_meshopt_compression`, vertex
  codec v0 as the extension requires). Primitives with morph targets, or
  whose accessors other primitives share differently, are copied unchanged.
- Buffers are compacted to the data the output still references.
- **Level of detail** (`--simplify R`): before the passes above, each
  primitive is reduced to about R of its triangles with meshoptimizer's
  attribute-aware simplifier (normals and UVs weigh in; error bound
  `--simplify-error`, relative to the model's size). When the bound stops it
  above the target, the result is kept: the LOD misses its budget rather than
  change shape. Foliage made of
  thousands of disconnected cards or needle clusters cannot be simplified
  that way (small cards vanish within the error bound and the canopy
  empties), so a primitive of at least 64 position-welded components that
  average fewer than 24 triangles is thinned instead (stochastic
  simplification of aggregate detail, Cook et al. 2007), as foliage LODs usually are: a deterministic
  subset of whole components (cards, needle clusters) is kept and each grows
  about its centre by 1/sqrt(kept share), so the canopy keeps its projected
  area. (Vertex clustering merges neighbouring cards into large triangles
  whose UVs span unrelated texels; alpha-tested, those render as shards.)
  Vertices another primitive also uses are not moved.
- **Levels of detail in one file** (`--lods N`, R17.1): after `--simplify`,
  each primitive also gets levels 1..N-1 (N <= 4), made from LOD 0 the same
  way: level l keeps about `--lod-ratio` R_l of its triangles (default
  0.5, 0.25, 0.125) — solid geometry within `--lod-error` E_l (default
  0.005, 0.01, 0.02, relative to the model's size; when edge collapse stalls
  above twice its target, `meshopt_simplifySloppy` is used only if it stays
  within E_l), aggregate foliage thinned to a nested subset of LOD 0's cards
  (a coarser level's cards are a subset of the finer one's). LOD 0 is not
  touched: grown cards are copies appended to the vertex streams, so the
  vertex buffer holds every level's vertices (LOD 0's first). Every level's
  indices are vertex-cache optimised and share one vertex-fetch remap. The
  levels go into the primitive's `QUAT_mesh_lod` extension —
  `{"levels": [{"indices": <accessor>, "error": <absolute error>}, ...]}`,
  listed in `extensionsUsed` only, so other viewers show LOD 0 — and the
  loader fills `MeshAsset::lods` / `lod_error` (relative to the mesh's
  extent) from it; a malformed extension is dropped with a warning. A
  thinned level's error is the radius of its grown cards. A manifest that
  wants a separate far model still cooks a second output (see
  `scripts/fetch-polyhaven.py`).
- **Material rewrites** (`--blend-to-mask C`): scanned foliage is often
  exported as glTF BLEND, which the engine draws in the sorted forward pass
  without cut-out shadows; this turns every BLEND material into MASK with
  alpha cutoff C (before the textures are encoded, so the base colour gets
  coverage-preserving mips).

| Option | Default | |
|---|---|---|
| `--color-codec etc1s\|uastc` | `etc1s` | codec for every non-normal texture |
| `--normal-codec etc1s\|uastc` | `uastc` | codec for normal maps |
| `--normal-layout xy\|rgb` | `xy` | `rgb` keeps normals readable by other glTF viewers (BC7 instead of BC5) |
| `--etc1s-quality N` | 128 | 1..255 |
| `--uastc-level N` / `--uastc-rdo Q` / `--zstd N` | 2 / 1.0 / 18 | UASTC effort, RDO strength (0 = off), Zstd level (0 = off) |
| `--no-mips`, `--no-textures` | | |
| `--no-optimize`, `--no-quantize`, `--no-compress` | | skip the mesh passes |
| `--asset-root <dir>` | the game project holding the input (nearest `game.json` above it), else the input's folder | the buffer and image files the input names must lie in `<dir>`, so `models/x.gltf` → `../Textures/x.png` cooks inside a project; outside one, pass the pack's folder. Absolute URIs and links leading out are refused, and the error names the root (#363) |
| `--position-bits N`, `--normal-bits 8\|16` | 16, 8 | quantisation precision |
| `--threads N` | all cores | texture encoder threads; the cooked bytes do not depend on N or on the core count (see the `ktx` overlay port below) |
| `--simplify R` / `--simplify-error E` | 1 / 0.01 | keep about R (0..1] of each primitive's triangles |
| `--lods N` | 1 | levels of detail stored per primitive, LOD 0 included (1..4) |
| `--lod-ratio R1,R2,R3` / `--lod-error E1,E2,E3` | 0.5,0.25,0.125 / 0.005,0.01,0.02 | triangle share and error bound of levels 1.. |
| `--blend-to-mask C` | off | BLEND materials become MASK with alpha cutoff C |

**Terrain layer texture sets** (R26.2): `quat-cook --terrain-layer <dir>
--albedo <img> --normal <img> [--arm <img> | --roughness <img> --ao <img>]
[--height <img>] [--normal-dx] [--size N]` cooks one PBR texture set into
`<dir>/albedo.ktx2` (sRGB), `normal.ktx2` (X/Y layout, +Y along +v: OpenGL
sources are flipped) and `packed.ktx2` (R roughness, G occlusion, B height
normalised to 0..1), all `N` x `N` (power of two, default 1024) with full
mips, UASTC + Zstd. The terrain material builds texture arrays from them,
so every set must share one size. The engine's sets are CC0 Poly Haven
textures listed in `assets/terrain/layers.json` (pinned like the showcase
assets) and land in `assets/terrain/sets/<set>/` (gitignored):

```sh
python3 scripts/fetch-polyhaven.py assets/terrain/layers.json --cook-with build/release/quat-cook
```

Without them the terrain still renders: each layer falls back to its tinted
mean colour with procedural detail. CI fetches and caches them with the
showcase assets.

**Project texture sets** (#295): a game can use its own ground textures. A
material layer's `texture` then names a folder under the project's `assets/`
instead of a built-in set, for example `"assets/imported/ambientcg/rock023"`.
The folder holds the source maps as PNG or JPEG. The albedo and normal maps
are required; ARM, or roughness and AO, and height are optional. Maps are
found by the role word at the end of the file name, after any resolution or
format word, as asset sites name them (`_diff`, `_color`, `_nor_gl`,
`_NormalGL`, `_NormalDX`, `_arm`, `_rough`, `_ao`, `_disp`, ...), which is
the layout `asset_import` writes. Words of the asset's own name do not count
(`rough_concrete_diff_1k.jpg` is an albedo map). Poly Haven's combined
`_rough_ao_` map is not used, and neither are separate roughness and AO maps
when an ARM map is present. Map files may not be links out of the folder. An optional `terrain_set.json` sets
`size` (default 1024), `albedo_luminance` and `max_saturation` (the
calibration fields of `layers.json`), `normal` (`opengl` or `directx`) and
`maps` (explicit file names). Cook it in place:

```sh
build/release/quat-cook --terrain-set assets/imported/ambientcg/rock023
```

This writes `albedo.ktx2`, `normal.ktx2` and `packed.ktx2` next to the
sources, and a `cook-stamp` that records the cook version, the settings and
each input's name, size and time. The set is stale when any of these
changes, for example after an edited `terrain_set.json`, a replaced map
(even one with an older time) or a new engine cook version.
`quat-cook --terrain-set <folder> --check` prints the state. The MCP
`terrain_set` tool cooks a set that is new or stale before it applies the
material, and a running engine reloads a set within a second of its cooked
files changing. Errors name the set and the map: a missing or ambiguous map,
a bad `terrain_set.json` field, or a file over the size cap.

At load the engine picks the transcode target from what the device samples
(`rhi::TextureCaps`, enabled at device creation):

| Texture | BC (desktop, lavapipe) | ASTC only, or Apple GPU | Neither |
|---|---|---|---|
| Colour, sRGB or linear | BC7 | ASTC 4x4 | RGBA8 |
| Normal map, X/Y layout | BC5 | ASTC 4x4 + RA swizzle | RGBA8 + RA swizzle |
| Normal map, RGB layout | BC7 | ASTC 4x4 | RGBA8 |
| Single channel, linear | BC4 (+ RRR1 swizzle) | ASTC 4x4 | RGBA8 |

KTX2 files that already hold BC7/BC5/BC4/ASTC 4x4/RGBA8 data are uploaded
as they are when the device supports the format. Decoding and transcoding run
on worker threads (`extract_textures`); only the upload uses the device.

Every texture is untrusted input, checked against one configuration,
`asset::TextureLimits` (default 8192 per side, lowered to the device's
`maxImageDimension2D`; 512 MiB decoded per image; 2 GiB per load, shared by a
file's images through `asset::DecodeBudget`) before anything is allocated:

- PNG / JPEG (`asset::decode_png_jpeg`): only those two formats are compiled
  into stb_image (`STBI_MAX_DIMENSIONS` 16384 as a second guard); the size in
  the header is checked first and stb's buffer is adopted without a copy.
- KTX2 (`asset::validate_ktx2`): header, level index (in-file, ordered,
  sizes matching the extent), BasisLZ global data (codebook lengths, one
  image descriptor per level, slices inside their level), then libktx loads
  and transcodes. The `ktx` overlay port also makes libktx fail on corrupt
  BasisLZ codebooks instead of transcoding with them (a crash found by the
  fuzz test), and exports `KTX::ktx_read`, which the game links (no Basis /
  ASTC encoders; the `game_has_no_texture_encoder` CTest checks with `nm`).
  It also backports Basis Universal's thread-pool shutdown fix (a lost
  wakeup that hung `ktxTexture2_CompressBasisEx` in its join, #361), and
  fixes Basis's work splits (UASTC RDO jobs; ETC1S codebook jobs, used above
  262 144 unique training vectors, about 2048x2048) at 4 jobs instead of
  deriving them from the thread pool and core count. For one build of the
  encoder, a texture therefore cooks to the same bytes with any `--threads`
  value on any core count (`Ktx2EncodeThreads.*`; the bytes are those a
  4-core machine produced before). Different CPU architectures (x86 SSE4.1
  vs ARM) are not checked to match.
  `QUAT_KTX2_FUZZ_ROUNDS=<n>` lengthens the `Ktx2Decode.CorruptedFilesNeverCrash`
  fuzz test, e.g. in an ASan build (CI runs it without sanitizers).
- `EXT_meshopt_compression` views are rejected when they claim more than
  1024x their compressed size or push the file past 1 GiB decoded.
- Accessors (`validate_asset`, limits in `src/scene/gltf/gltf_io.hpp`): every
  accessor is checked before any loader allocates from it. Its elements,
  stride and offset must fit its bufferView. A sparse block's indices must be
  unsigned, strictly increasing and below the count, and its values must fit
  their view. Each accessor's type must match how it is read (POSITION VEC3,
  float MAT4 inverse binds, ...). JOINTS_0 must be unsigned byte or short;
  WEIGHTS_0 must be float or normalized unsigned byte or short. A skin needs
  at least one inverse bind matrix per joint. A triangle primitive needs
  POSITION. byteStride must be 4..252 and a multiple of 4. Offsets must be
  aligned to the component size. Counts are capped too, because a
  zero-filled accessor (no bufferView) has no bytes to bound it, and one
  accessor can be shared by many primitives:
  - any accessor: 2^26 elements;
  - a zero-filled accessor: 2^20 elements;
  - per file: 2^24 vertices, 2^26 indices (`QUAT_mesh_lod` levels included)
    and 2^25 animation keys and values.

  The `GltfAccessorBounds.*` tests include a seeded fuzz over accessor fields.
Quantised attributes are dequantised to the float vertex layout at load —
smaller downloads, same VRAM per vertex; a quantised vertex format is a
later step.

## CI

`.github/workflows/ci.yml` runs on pushes to `master`, on pull requests and on
demand (`workflow_dispatch`):

| Job | Runner | Preset | Tests |
|---|---|---|---|
| `linux` (+ `linux-build`, `linux-tests`, `linux-noeditor`, `linux-shots`, `linux-screenshots`) | ubuntu-24.04 | `release` | CPU + GPU on Mesa lavapipe under the validation layer; `game` once more with `ENGINE_EDITOR=OFF` (sharing the dependency tree), whose build runs the GPU suite on classic descriptor sets; screenshots, capture checks, determinism render. Parallel jobs on the full tier; `linux` sums them up (below) |
| `windows` (+ `windows-build`, `windows-gpu`) | windows-2022 | `windows-release` | CPU + GPU on Mesa lavapipe (a pinned `jakoch/rasterizers` build) under the SDK's validation layer; one build, the GPU suite in three GoogleTest shards on the full tier; `windows` sums them up |
| `macos` | macos-15 (Apple Silicon) | `macos-release` | CPU; MSL check of every cooked shader with SPIRV-Cross at each supported MoltenVK / Vulkan SDK revision + `xcrun metal` (blocking); GPU on MoltenVK (Homebrew's, the latest release and 1.4.1) over the runner's paravirtual Metal device — informational (`continue-on-error`) until P1 makes it a gate, except the strict-float vista tests, which gate (#425): GPU vista tiles are exact (MoltenVK included since #448), or the runtime guard sends vista to the CPU |
| `rust` | ubuntu-24.04 | — | `tools/quat-mcp` fmt, clippy, tests |
| `rust-platforms` | macos-15, windows-2022 | — | the same fmt, clippy and tests on macOS and Windows (#520); runs only when `rust` is true (quat-mcp affected, and on the full tier). Not a required check |

### What runs when

Not every run does all of that. The `changes` job decides, and the four
required jobs (`Linux (clang + libc++, lavapipe)`, `Windows (MSVC,
lavapipe)`, `macOS (Apple clang, MoltenVK)`, `quat-mcp (Rust fmt, clippy,
tests)`) always keep their names. On macOS and quat-mcp the tiers are step
conditions inside the job. On Windows, `windows-build` builds once and runs
the CPU tests and the SDK check; on the full tier it uploads engine_tests
(with its DLLs, `cooked/` and the ctest files) and three `windows-gpu` jobs
each run a third of the GPU suite from it (`GTEST_TOTAL_SHARDS` /
`GTEST_SHARD_INDEX`, 1500 s per shard, the duration logged as a notice).
The shards install the Vulkan runtime and slangc only (`setup-build` with
`toolchain: false`, `slang: true`). Unsharded, the GPU step took 894-1776 s
and reached its 1800 s limit as runner speed varied (#405's merge-queue
run); building in every shard instead made two of three miss vcpkg's cache.
`tests/scripts/ci_windows_shards_test.py` checks this structure, and that
the required names stay plain job names.

| | Pull request | Merge queue, push to master, manual run, PR labelled `ci:full` |
|---|---|---|
| Linux | build; every test without a GPU label; the GPU smoke subset (`gpu-smoke`); the no-editor build; screenshots + capture checks **only if the PR can change a frame** | build; every test, including the whole GPU suite; the no-editor build; screenshots, capture checks, determinism render |
| Windows | build; CPU tests; SDK | + GPU tests on lavapipe, in three shard jobs fed by the build |
| macOS | build; CPU tests; SDK; MSL check, **only if the PR touches something macOS-specific** | + the informational MoltenVK GPU runs (always) |
| quat-mcp | **only if the PR changes something quat-mcp reads** | always |
| Publish screenshots | when the Linux job rendered (same-repository PRs only) | pushes only |

**Linux jobs (#270).** Linux's full tier used to run its build, tests,
no-editor build, classic-descriptor-set GPU tests and ~46 min of screenshots
one after another, about two hours per merge-queue entry. It now runs them
as parallel jobs; the required name belongs to a small `linux` job that
`needs:` all of them and fails unless each job this run should have run
(per tier and change set) succeeded, so a failed, cancelled or wrongly
skipped job fails the required check (a skipped job alone would read as
success).

| Job | Pull request | Full tier |
|---|---|---|
| `linux-build` | everything above, in this order: build, tests, no-editor build; then hands `game`, `quat-cook` and `cooked/` to the screenshots (artifact `linux-game`) | builds `game` + `quat-cook` only, uploads `linux-game` and saves the showcase asset caches |
| `linux-tests` | — | build, every test, terrain set calibration |
| `linux-noeditor` | — | no-editor build (`scripts/ci-build-noeditor.sh`), GPU suite on classic descriptor sets |
| `linux-shots` | the same three shards, after `linux-build`, only if the PR can change a frame | three shards (`SHARD=K/3`, `scripts/ci-screenshots.sh`), as soon as `linux-build` is done; each re-renders the determinism scenes it holds |
| `linux-screenshots` | merges the shards (`scripts/ci-screenshots-merge.sh`), checks the look targets (`scripts/ci-look-targets.sh`, ~15 s plus the package install), uploads `linux-screenshots`, runs the capture checks | same |
| `linux` | the required check: sums up the jobs above | same |

The shards run `linux-build`'s binaries rather than compiling the game
again: merge-queue and PR runs only read the compiler cache, so every
compiling job recompiles what the PR changed, and more of them compete for
the cache service's rate limit. A job only starts when the jobs it needs
have finished, so on the full tier `linux-build` builds just the game and
`linux-tests` compiles the engine a second time in parallel (a build-tree
artifact for the tests would be gigabytes of objects). Each row file
(`scripts/screenshots/<scene>.json`) may name its shard (`"shard": K`);
the last shard takes every row that names none, and keeps the time-of-day
rows together, though the merge job also re-runs their order check over
all shards' rows, so it does not depend on where they land. **The shards are
balanced by measured time (#606):** `scripts/screenshot_shards.py` assigns
the scenes longest first to the least loaded shard (greedy
longest-processing-time) from `scripts/screenshot_timings.json`, the seconds
each scene took (the median over ten full-tier runs), counting the Determinism scenes twice
(the shard renders them again). A slow shard 3/3 had set the critical path at
~55 minutes against ~20 for the others; the plan puts all three at about 32
minutes of captures. After adding a scene or when one gets slower, take the
`results.tsv` of each shard artifact of several recent runs (artifacts
`linux-screenshots-shard-*`; the median is taken over the files), run `scripts/screenshot_shards.py refresh
<results.tsv>...` and then `apply` (it rewrites the rows' `"shard"` fields;
`plan` shows the loads, `check` fails when the rows are not the plan).
`tests/scripts/screenshot_rows_shards_test.py` requires a measured time for
every row and the committed shards within 10 % of each other. Runner speed
varies by about 1.5x, so the plan aims at balance on average. The determinism
step fails if `mountain-forest`, `showcase`, `scatter-curves` or `vista` is no longer a scene.

**Re-runs and artifacts.** "Re-run failed jobs" re-runs only the failed jobs
and their dependents, so a job re-run in attempt 2 must find the artifacts
of jobs it didn't re-run. A consumer never downloads by
`${{ github.run_attempt }}`; it uses what its producer says it uploaded:
- the shards download the name `linux-build` outputs (`game`, e.g.
  `linux-game-1`). Without one (no game uploaded) the shard fails, and an
  empty name, which would fetch every artifact, is never requested;
- shard results are `linux-screenshots-shard-<index>-<attempt>`. The merge
  downloads them all and reads each shard's newest attempt
  (`scripts/ci_shard_attempts.py`), so the shards that passed in attempt 1
  stay merged.

Before this, every partial re-run of a screenshot failure looked for
`linux-game-2` and failed (#425, #419), and its merge dropped the shards
that had passed. `tests/scripts/ci_rerun_artifacts_test.py` (ctest
`ci_rerun_artifacts`) pins these rules in `ci.yml`. A shard that uploads
nothing still fails. A vcpkg
dependency change builds the ports in `linux-build`, `linux-tests` and
`linux-noeditor` at once on the full tier: the wall clock is unchanged, the
runner minutes triple for that run.

**Job timeouts (#360).** Each job's `timeout-minutes` is about twice its p95
duration, measured over 160 green `push`, `merge_group` and `pull_request`
runs (2026-12-01), with 10 min as the floor. Jobs that build the vcpkg ports
must also fit a **cold** dependency build (a `vcpkg.json` or baseline
change), measured from the `vcpkg archives: 0 restored, N now` log line:
Windows 57 min (run 46433512933, configure 47), `linux-tests` 34 min (run
46675930350, configure 24); no cold macOS run was found, estimated 45–55. A hung job then fails within
an hour or two instead of holding a runner and a merge-queue group for
GitHub's 3 h job limit (#323's no-editor build hung for 3 h). A timeout reads
"cancelled" and drops the PR from the queue (#181, #272), so re-measure
before tightening further, and raise a limit along with a job's p95 when the
job grows. A cold dependency build must finish within the limit by itself:
re-running a timed-out job continues from the partial binary cache its
attempt saved (keys are per run attempt; the save steps run on
cancellation), but only within the same run. A merge-queue run sees only
master's cache, so a PR that changes the dependencies builds them cold
there, and a timeout drops it from the queue every time.

| Job | Median | p95 | Max | Cold vcpkg | `timeout-minutes` |
|---|---|---|---|---|---|
| `changes` | 0.1 | 0.3 | 0.4 | — | 10 |
| `linux-build` (full tier: game only) | 5.1 | 14.4 | 18.7 | ~40 (est.) | 70 |
| `linux-build` (PR: build + tests + no-editor) | 14.4 | 26.1 | 30.2 | ~50 (est.) | 70 |
| `linux-tests` | 18.3 | 30.9 | 40.8 | 34 | 65 |
| `linux-noeditor` | 9.8 | 26.5 | 28.9 | ~50 (est.) | 65 |
| `linux-shots`, one of three shards | 18.1 | 36.3 | 39.4 | — | 75 |
| `linux-screenshots` | 0.2 | 0.3 | 0.7 | — | 15 |
| `linux` | 0.1 | 0.1 | 0.1 | — | 10 |
| `publish-screenshots` | 0.7 | 1.1 | 1.2 | — | 15 (push-race retries) |
| `windows` (before sharding: one job) | 29.4 | 55.7 | 66.7 | 57 | 115 |
| `windows-build` | — | — | — | 57 | 100 |
| `windows-gpu`, one of three (full tier) | — | — | — | — | 45 |
| `windows` (aggregate) | — | — | — | — | 10 |
| `macos` | 14.4 | 24.8 | 29.1 | ~45–55 (est.) | 70 |
| `rust` | 2.4 | 3.3 | 3.8 | — | 10 |

Minutes, from job start to completion; "est." is the warm p95 plus the cold configure measured on Linux (24 min). Re-measure with
`gh api repos/quat3d/quat-3d/actions/runs/<id>/jobs` over recent green runs.

**macOS on pull requests.** The plan allows 5 concurrent macOS jobs,
and every PR and merge-queue run used to need one; GitHub cancels a job
it cannot place ("not acquired by Runner"), which drops a PR from the
merge queue. A PR now runs the macOS job only when `scripts/ci-changes.sh`
answers `macos=true`: the RHI and app layer (`src/rhi/**`,
`include/engine/rhi/**`, `src/app/**` and their tests), shaders and
`cmake/**` (the MSL check, the SDK templates), any CMake file, preset,
triplet, vcpkg manifest or port, the sources with platform branches
(sockets, private files, session tokens, child processes, file durability,
stderr capture, the SDL3 ImGui backend) and their tests, the HiDPI and
display-change code (appearance, fonts, the ImGui atlas pass; #320),
the player's entry point, macOS packaging, and CI's own definition and the
scripts the macOS job runs. Otherwise the job skips, which reports success
under the required name. `ci:full`, the merge queue, master pushes and
manual runs always run macOS. **The trade-off:** macOS builds with Apple
clang and Apple's libc++ (arm64-osx-14), and `uint64_t` is `unsigned long
long` there but `unsigned long` on Linux, so code such as
`std::min(size_t, uint64_t)` compiles on Linux and Windows and fails only on
macOS. Such macOS-only compile breaks outside the list are caught by the
merge queue, at the cost of one dropped queue entry; label the PR `ci:full`
when in doubt.

**Pinned downloads come from the cache (#348).** GitHub's release CDN
and the runner's apt mirror failed about eight jobs in one day (HTTP 618
even through `curl --retry 5`), so no run downloads a pinned tool while
the cache is warm. Every entry is restored by every run (PR, merge queue,
push, manual) and **saved only by pushes and manual runs on the default
branch**: entries in master's scope are readable from every PR and queue
run, while a PR's or queue ref's own entries serve nobody else. Restored
files are checked against the same pinned digests as fresh downloads
(`scripts/fetch-pinned.sh`); a mismatch is reported and downloaded again.
A miss downloads with retries, as before. Each job's summary lists, per
tool, "cache hit (verified)" or "downloaded (cache miss)", and the apt line
counts reused and downloaded `.deb`s.

| Cache key | Holds | Where |
|---|---|---|
| `slang-<version>-<OS>-<arch>-<sha256>` | the Slang release archive | `setup-build` |
| `vcpkg-tool-<vcpkg commit>-<OS>-<arch>` | the vcpkg executable for the release the commit's `vcpkg-tool-metadata.txt` names | `setup-build` (`scripts/fetch-vcpkg-tool.sh`) |
| `vcpkg-cmake-<vcpkg commit>-<OS>-<arch>` | the CMake archive vcpkg's tool requires (fetched up front with `vcpkg fetch cmake`, which checks it against vcpkg's own SHA-512; Linux and Windows, whose runner CMake is older) | `setup-build` |
| `vulkan-downloads-<sdk sha256>-<lavapipe sha256>` | Windows: Vulkan SDK installer + lavapipe zip | `setup-build` |
| `apt-<distro><version>-<dpkg arch>-<package-list hash>-<run id>` | Linux: the `.deb`s for that package list (restored by prefix, newest first; saved only when the set changed, after `apt-get autoclean` dropped superseded ones) | `setup-build` |
| `sccache-<version>-<OS>-<arch>` | the runner tool-cache directory the sccache action looks in before downloading | `setup-sccache` |
| `moltenvk-releases-<OS>-<arch>-<hash of fetch-moltenvk-release.sh>` | macOS full tier: the pinned MoltenVK release tarballs | `ci.yml` (`macos`) |

apt still needs a mirror for `apt-get update`. When the runner's mirror
fails, update and install run once more against `archive.ubuntu.com`
(signatures are checked either way); a second failure fails the job.
Downloads that are not pinned stay as they were: the vcpkg checkout
(a retried `git clone`), Homebrew, rustup, the Poly Haven assets (cached
separately) and the SPIRV-Cross sources (their builds are cached). A
version bump changes the key, so the first master push after it downloads
once and saves.

- **`ci:full`:** a PR labelled `ci:full` runs the full tier. Adding the
  label is enough: `.github/workflows/ci-full-label.yml` re-runs this PR's
  CI run for the PR's current head, read from the API
  (`scripts/ci-full-rerun.sh`). If that run has no `changes` job yet, or
  the job is still queued for a runner, nothing happens: it reads the label
  when it starts. If the job is running, the script waits for it (at most
  2 minutes; it takes seconds). If it already chose the full tier
  (its `CI tier` check-run annotation, read through the API), or
  a newer push has moved the head (that push's run reads the label), nothing
  happens. If the run is still building, it is cancelled first. The
  `changes` job reads the labels from the API, so the re-run sees the label. It re-runs the same run
  rather than adding a `labeled` trigger to ci.yml, because a second run for
  the commit whose jobs skip for other labels would report the required
  checks as skipped (which counts as success) over a real failure. Other
  labels cost two skipped jobs. PRs from forks get a read-only token: for
  them the workflow prints a notice instead, so push or have a maintainer
  re-run CI. Use it for changes whose risk
  lives in what the PR tier leaves out: Windows or MoltenVK GPU behaviour,
  determinism, or a GPU suite outside the smoke subset.
- **Render-affecting PRs** (the `render` output of
  `scripts/ci-changes.sh`): everything except a short list of paths no CI
  scene can reach (the remote endpoint and quat-mcp, the real-GPU runner
  `tools/modal/`, networking, audio, packaging and the player executables,
  samples, `examples/`, `tests/` including most of `tests/scripts/`, docs, CMake's
  `Check*.cmake` scripts and scripts no capture runs). Unknown paths count
  as render-affecting. They still publish their screenshots, so their
  renders can be diffed before merging. Any edit to `ci.yml` counts. The
  look-target tests and their data (`tests/scripts/look_targets_test.py`,
  `tests/scripts/data/`) still count too: their metric tests run with
  their dependencies only in `linux-screenshots`. Render-affecting PRs
  render the same three shards as the full tier: about 35 minutes after
  `linux-build`, instead of about 80 for the single shard they used to get.
- **quat-mcp PRs** (`rust`): `tools/quat-mcp/**`, the remote protocol
  (`src/remote/**`, `include/engine/remote/**`), what quat-mcp reads from
  outside its crate (`docs/scripting.md`, `.claude-plugin/**`),
  `scripts/rust-notices.py` and CI's own files.
- `scripts/ci-changes.sh --self-test` and `scripts/ci-full-rerun.sh
  --self-test` run first in every `changes` job (the first also under
  ctest); extend their cases with the rules. Every output fails open: an empty file
  list, the API's 3000-file cap or a failed `changes` job runs everything.

### Compiler cache (sccache)

Every first-party C/C++ compile (Linux clang, Windows MSVC, macOS Apple
clang) and every quat-mcp `rustc` goes through sccache, set up by
`.github/actions/setup-sccache`: the pinned sccache release, whose binary is
checked against a pinned SHA-256 per OS before anything runs it, on the
GitHub Actions cache backend. CMake gets it as
`-DCMAKE_<LANG>_COMPILER_LAUNCHER=sccache` on CI's configure line only, so
local builds and vcpkg's port builds (cached by vcpkg itself) are unchanged;
the Rust job sets `RUSTC_WRAPPER=sccache` and `CARGO_INCREMENTAL=0`.

- **Who writes:** pushes to `master` and manual runs
  (`SCCACHE_GHA_RW_MODE=READ_WRITE`). Pull request and merge-queue caches
  are scoped to their own ref, which no other run can read, so those runs
  only read master's entries. A manual run on `master` warms the cache for
  every PR (e.g. after a cache eviction); one on a branch warms only that
  branch's later manual runs. A PR's
  first run therefore compiles what it changed (and what includes it); a
  `master` that has not been pushed since a widely included header changed
  gives every PR misses until it is.
- **MSVC:** sccache cannot cache a compile that writes a shared PDB (`/Zi`).
  CI's Windows configure sets CMP0141 and puts any debug info in the
  objects (`/Z7`) for Debug / RelWithDebInfo; the release preset it builds
  has none. Local Windows builds keep CMake's defaults.
- **Reading the stats:** each job prints `sccache --show-stats` after its
  builds (the `sccache stats` step; one server per job, so Linux's line
  covers both builds) and the action adds a summary at the end. "Cache
  hits" against "Compile requests executed" is the hit rate; "Cache misses"
  are compiles that ran; "Non-cacheable calls" are links, configure probes
  and the like. A PR that touches only a few files should show most of the
  engine as hits. A hit rate near zero on a PR means master's cache is
  missing or was evicted (see below); near zero on a master push means its
  writes failed (look for "cache write errors", e.g. rate limiting by the
  cache service, which sccache survives by compiling). The step
  (`scripts/ci-sccache-stats.sh`) then also prints the tail of sccache's
  server log (`SCCACHE_ERROR_LOG`, warnings and errors only), which names
  the failing request.
- **Rate limiting:** the cache service answers bursts with HTTP 429. sccache
  then compiles and counts a write (or read) error; it keeps going. Its
  start-up probe is skipped (`SCCACHE_SKIP_CACHE_CHECK`): a rate-limited
  probe used to turn a whole job read-only, so nothing it compiled was
  stored (seen on the first CI runs, all 941 Windows objects).
- **The 10 GB budget:** the repository's caches share 10 GB and GitHub
  evicts the least recently used. Master's sccache entries (one per
  object, per OS) compete with the vcpkg binary caches, the showcase assets,
  the SPIRV-Cross builds and the Cargo cache. To leave room, the vcpkg cache
  is now saved only when configure built new archives (before, every run
  saved a full copy under a new key), and the Cargo cache is saved by
  master pushes only.

Each C++ job pins vcpkg to the manifest baseline and Slang to the same
release. The vcpkg binary cache (one per OS) is saved right after configure
whenever configure built new archives, so only the first run (or a
dependency change) pays for the full dependency build (cold: ~17 min macOS,
~28 min Windows). Logs are uploaded as an artifact when
a run fails. The Windows and macOS test steps print GoogleTest's brief summary
(`GTEST_BRIEF=1`), so skipped GPU tests are visible in the log.

GitHub's cache service rate-limits restores under load. `actions/cache/restore`
reports a refused restore (`(429) Too Many Requests`) only as a warning and
a miss, and a vcpkg "miss" cold-builds every dependency (about 46 min on
Linux, 47 min on Windows). The caches whose miss is that expensive, vcpkg's
binary cache (`setup-build`) and the showcase's cooked models, restore
through `.github/actions/cache-restore-retry` (#465). The limit is per
wall-clock minute: a refusal says "will reset in N seconds", and in every
refusal logged so far, now + N is the next minute boundary. This
repository's concurrent jobs can spend a minute's budget within seconds, so
the wrapper retries a miss 1-10 s after the next minute boundary, jittered,
up to `max-attempts` times (default 5), and annotates the run with the
cache's name when every attempt missed.
A fixed back-off does not work: on run 47043213268, retries 20 s and 60 s
apart all landed at :54 of an exhausted window, and Linux built every
dependency from source (#473). A genuine miss, from a new key, costs about a
minute per retry. vcpkg's prefix `restore-keys` make that rare. The cooked
models have no fallback key and are keyed on the quat-cook binary, so a
cooker change is a genuine miss: that cache tries 3 times and reports a final
miss as a notice, not a warning (`max-attempts: 3`, `miss-level: notice`).
apt's downloads retry once (`max-attempts: 2`, a notice on a miss): a
refused restore once cost a screenshot shard 472 s of downloading from a slow
mirror, against at most 70 s of waiting. Caches whose miss only re-downloads a
verified file (Vulkan SDK, Slang, vcpkg's tools, showcase downloads) restore
once: waiting would cost as much as the download.

A restore can also stall instead of failing. Every `actions/cache/restore`
step in CI has `continue-on-error: true` and a 2-min bound: `timeout-minutes`
in workflows, `SEGMENT_DOWNLOAD_TIMEOUT_MINS` in composite actions (their
steps reject `timeout-minutes`; the showcase's wrapper calls in ci.yml also
have a 10-min step limit), so a stalled or failing cache service reads as a
miss and cannot fail a job whose tests passed. The worst-case arithmetic is
in the wrapper's description. (Run 47122244052 was cancelled at the job
timeout in the showcase restore's wait after a 48-min build while sccache's
cache reads were rate-limited; the restore itself was not hung.)
`tests/scripts/ci_cache_restore_retry_test.py`
checks the wrapper and where it must be used.

apt can hang as well as fail: a mirror that keeps a connection open
without progress held `apt-get update` until a 75-min job timeout twice
(#470). Every apt-get in CI therefore has a 30 s per-connection timeout
(`Acquire::http(s)::Timeout`), retries, and a `timeout --kill-after=30`
around the whole run (5 min for update, 10 min for install), so a hang
becomes a failure and setup-build falls back to archive.ubuntu.com. The
`dpkg --configure -a` repair before the fallback is bounded the same way
(5 min). With both mirrors stalling, the step fails after about 40 min (the dpkg repair and the 2.5-min autoclean included),
inside every job's timeout (#473). `tests/scripts/ci_apt_timeouts_test.py`
checks every apt-get under `.github/`. It also runs the install step against
a stub mirror that hangs.

Gates and policies:

- **Warnings are errors** on every OS: CI configures with
  `-DENGINE_WERROR=ON`, which adds `-Werror` (`/WX` on MSVC) to
  `engine_flags`, i.e. first-party targets only. vcpkg ports, the
  FetchContent headers and the third-party translation units compiled with
  `ENGINE_THIRD_PARTY_TU_FLAGS` are unaffected. Local builds leave it off
  (a newer compiler's new warning should not block work); turn it on with
  the same flag before pushing. Fix a warning at its cause, never by
  silencing it. `release.yml` deliberately configures without it: a tag
  builds code CI already gated, and its package configuration
  (`ENGINE_PACKAGE_BUILD=ON`) is not otherwise exercised, so a warning only a
  newer runner compiler emits must not block a release. A pull request
  changing the build or `release.yml` is checked with a manual
  `release.yml` run, which does not publish.
- **entt's asserts are on** in every CI build: CI configures with
  `-DENGINE_ENTT_ASSERTS=ON`, which force-includes
  `include/engine/core/entt_assert.hpp` so `ENTT_ASSERT` prints the failed
  check and aborts in the release preset too (entt otherwise uses `<cassert>`,
  which `NDEBUG` removes, and misuse such as emplacing a component the entity
  already has silently corrupts a pool: #620). Shipping and `release.yml`
  builds leave it off, since the checks sit on ECS hot paths. When a test
  aborts with `ENTT_ASSERT failed: ...`, the line names the entt check and the
  header line; fix the caller (`replace`/`emplace_or_replace`/`get_or_emplace`
  instead of a second `emplace`). Debug builds have the asserts without the flag.
- **Validation:** the Linux and Windows GPU tests run with
  `QUAT_VALIDATION=1` (see Testing): a validation error fails the test that
  caused it. macOS (MoltenVK, informational) runs without the layer.
- **Deterministic captures (#128):** a `QUAT_MAX_FRAMES` run advances
  every frame by a fixed 1/60 s (`QUAT_FIXED_DT` overrides; the CI capture
  scripts use 1/15 s, the span their frame counts were tuned for), and its
  auto exposure settles every frame (`QUAT_SETTLE_EXPOSURE`). The
  simulation, wind, weather, water, clouds, the material clock and TAA
  history follow that frame clock (`capture_frame_dt()` is the one place a
  frame's dt is chosen: a fixed-dt run never reads the measured frame time).
  Each CI shard also publishes `meta.txt` (runner CPU model, lavapipe / LLVM
  build) so a row that differs between runs of one commit can be traced to its
  runner. Asynchronous work finishes in wall-clock
  time instead (terrain tiles, the vista, the far field, terrain texture
  sets, particle flipbooks, decal textures), so a capture **settles** first
  (`src/app/capture_settle.hpp`, #408 / #409 / #215). When the next frame
  would be the captured one and that work is still pending, the app keeps
  rendering it with simulation and render time frozen. Only terrain tile
  fades and the render-frame index advance; the index drives TAA jitter and
  the sampling seeds, so the temporal history keeps converging on the static
  view. The captured frame therefore shows the same world however long the
  wait. `QUAT_SETTLE_TIMEOUT_S` bounds the wait (default 120 s, 0 disables;
  `ci-screenshots.sh` sets a third of the row's timeout, at most 120 s, so a
  timed-out settle still reports before the row is killed). On a timeout the
  capture is taken anyway and
  marked: the run logs `[capture] settle timed out ...; still pending: ...`
  and writes `<screenshot>.settle.tsv` (`waited_s`, `held_frames`,
  `timed_out`, `pending`; also written when it settled), which
  `scripts/ci-screenshots.sh` reads. Before settling, the frame count raced
  the async work, and lavapipe's seconds-long frames hid it: an NVIDIA L4
  rendered the vista scene in 2 s and captured its placeholder. The
  `Determinism check`
  step renders `mountain-forest`, `showcase`, `scatter-curves` and `vista` a second
  time, in the screenshot shard that rendered them, with the same binary, and requires
  the PPM to be bit-identical to the Screenshots step's
  (`scripts/compare_ppm.py`); on failure the PPMs are uploaded as
  `linux-determinism-<shard index>`. New per-frame state must read the frame
  `dt`, not a clock. **Asynchronous results land in lockstep (#529).** A
  worker thread finishes in wall-clock time, so a result polled with
  `wait_for(0)` lands on a frame that varies from run to run (vista's world
  solve takes about 4 s: frame 2 or 3 of a run whose frames take 1.7 s), and
  every GPU slice after it moves one frame with it; the cloud march's
  temporal history carries that offset into the captured frame, and TAA
  amplifies it (clouds and TAA off: two runs were bit-identical). A reproducible
  run (a fixed frame time: `QUAT_FIXED_DT`, and every bounded run, whose
  frames `AppConfig` fixes at 1/60 s) turns on `engine::core::set_async_lockstep`:
  a poll site that uses `core::async_result_ready` (the vista world solve, the
  far-field streamer, the vista GPU-vs-CPU probe) consumes its result on a
  fixed poll and waits for the worker if needed. New code that polls a job
  future whose result changes what a frame draws uses it too, but only for a
  worker that never needs the main thread (the terrain streamer's external GPU
  jobs progress between frames and would deadlock in the wait).
- **Frame sequences (#455; with `QUAT_HEADLESS=1` too):** `QUAT_SCREENSHOT_SEQUENCE=<first>:<last>`
  with `QUAT_SCREENSHOT=<dir>/frame_%05d.ppm` writes every frame of the
  inclusive range, numbered by frame index, and ends the run after `last`
  (`max_frames = last + 1`; `QUAT_MAX_FRAMES` may be set but must equal
  that). The index is the one `QUAT_MAX_FRAMES` counts, so frame k is the
  single capture of `QUAT_MAX_FRAMES=k+1`, byte for byte under the same
  `QUAT_FIXED_DT`. `app_config.cpp` parses and validates it
  (`CaptureSequence::parse`: decimal indices, `first <= last`, at most 3600
  frames and index 10^9, exactly one `%0<N>d`, N = 1..9, in the file name;
  anything else sets `AppConfig::config_error` and `Application::run` exits
  1 with the reason before opening a window, instead of capturing something
  else). Capture reuses the single capture's copy (`record_readback_copy`)
  and PPM writer (`write_ppm`); `CaptureSequenceWriter` keeps one
  host-visible buffer per frame slot, takes a slot's pixels right after the
  fence wait the frame loop already makes, and converts and writes on worker
  threads (four in flight at most), so only the last frame waits for the GPU,
  as a single capture does. The settle wait (above) runs before the first
  frame of the range only; holding mid-range would freeze the motion being
  recorded. So "frame k equals the single capture of `QUAT_MAX_FRAMES=k+1`"
  holds when nothing asynchronous is pending (always the case with
  `QUAT_SETTLE_TIMEOUT_S=0` and a scene that has finished loading): a single
  capture settles before frame k, and a hold advances the render-frame index
  (TAA jitter) that the sequence's frame k does not see. A missing output
  directory is refused at config time (the engine does not create it), and
  a run in which any frame could not be written exits 1 (`wrote N frames (M
  failed)`). `scripts/ci-sequence-check.sh` runs all of this end to end
  through `Application` in CI (headless, `noon`: files 0..3, frame 3 byte-equal
  to the `QUAT_MAX_FRAMES=4` capture, both refusals). PPM, not PNG: the PNG encoder lives in the remote library, which
  shipping players do not link. Turn the frames into a video with
  `ffmpeg -framerate 60 -i out/frame_%05d.ppm -pix_fmt yuv420p out.mp4`.
- **Docs-only pull requests:** pushes skip CI by path, but every pull
  request starts a run, so the required checks always report (branch
  protection and the merge queue wait for them). Its `changes` job
  classifies the PR's files with `scripts/ci-changes.sh` (the same rules as
  the push filter); when none is code, Windows, macOS, quat-mcp and every
  Linux job skip, which counts as success, and the required Linux check (the
  `linux` aggregator, which always runs) reports success. If `changes` itself fails, everything builds. A
  renamed file counts at both its old and its new path. Markdown that the
  build or quat-mcp reads counts as code: everything under
  `tools/quat-mcp/` (its `content/` is compiled in, and its tests read the
  plugin's `skills/*/SKILL.md`), `docs/scripting.md` (compiled into
  quat-mcp), `docs/sdk.md` and `docs/design/cozy-builder.md` (the
  `sdk_docs_check` test).
- **Cancelling superseded runs:** runs share a concurrency group per pull
  request (`ci-pr-<N>`) or per ref. A new push to a PR cancels its running
  build (only `pull_request` runs are ever cancelled). Pushes to `master`,
  manual runs and tags (`release.yml`) are never cancelled: a new push waits,
  and GitHub keeps only the newest pending run.
- **Merge queue:** `ci.yml` also runs on `merge_group`. The queue builds each
  entry on top of master under a unique `gh-readonly-queue/master/pr-<N>-<sha>`
  ref (its own concurrency group, never cancelled), without path filters, and
  merges it only when the required checks pass: `Linux (clang + libc++,
  lavapipe)`, `Windows (MSVC, lavapipe)`, `macOS (Apple clang, MoltenVK)` and
  `quat-mcp (Rust fmt, clippy, tests)`. Renaming one of those jobs breaks
  branch protection. Queue runs are always the full tier.
  `publish-screenshots` skips queue runs. A queued PR is built on top of
  master, so a PR merges `master` into its branch only when GitHub reports
  a conflict (docs/FACTORY.md).
- **`publish-screenshots` publishes same-repository PRs only**, compared by
  repository id (`head.repo.id == repository.id`, also checked in
  `scripts/ci-publish-screenshots.sh`), not by name: after the repository
  moved to `quat3d/quat-3d`, a re-run of a PR event recorded before the
  move still named `tomerab1/quat-3d` and silently skipped publishing.
- **`publish-screenshots` has one concurrency group per PR or branch**
  (`ci-screenshots-<N|ref>`, never cancelling a running job). A shared
  group dropped other PRs' queued publishes; per PR, only a superseded head's
  pending publish is replaced. Publishes of different PRs run concurrently
  and stay safe: each one commits on the tip it fetched and pushes without
  force, and a rejected push re-applies the run on the new tip (up to 12
  attempts, with jittered back-off).
- **Supply chain:** every workflow defaults to `permissions: contents:
  read`; only `publish-screenshots` (pushes `ci-screenshots`) and the
  release `publish` job have `contents: write`. Jobs that run build output
  or third-party build scripts check out with `persist-credentials: false`.
  Every third-party action is pinned to a full commit SHA (version in a
  comment) and `.github/dependabot.yml` proposes weekly updates.
  **Every downloaded binary is checked against a pinned SHA-256 before it
  runs**, and a version bump updates its digest in the same change:
  - Slang, every OS: `slang-sha256-*` next to `slang-version` in
    `.github/actions/setup-build/action.yml`.
  - Windows Vulkan SDK installer (headers, import library, loader, validation
    layer): `vulkan-sdk-sha256` next to `vulkan-sdk-version`. LunarG's
    digest, as winget's `KhronosGroup.VulkanSDK` manifest publishes it.
  - Windows lavapipe: `lavapipe-url` (a fixed `jakoch/rasterizers` release,
    never "latest") and `lavapipe-sha256`.
  - MoltenVK release tarballs (macOS): the tag table in
    `scripts/fetch-moltenvk-release.sh`; unpinned tags are refused.
  - sccache (every OS): `sccache-sha256-*` next to `sccache-version` in
    `.github/actions/setup-sccache/action.yml`, the digests of the
    executables inside the release archives (the action itself only checks
    the archives against the release's own `.sha256` files).
  - The verified Windows downloads are cached by digest and re-checked after
    every restore, so a cache entry cannot swap a file.

  vcpkg is pinned by commit (its ports check each source's SHA-512). What is
  **not** version-pinned, by design: apt packages on Linux (clang, libc++,
  Mesa's lavapipe, `vulkan-validationlayers`; signed Ubuntu archive) and
  Homebrew on macOS (MoltenVK, the Vulkan loader, CMake; bottle SHA-256s
  from Homebrew's signed API). Both are integrity-checked by their package
  managers but follow the runner image's repositories, so their versions
  move with them. The macOS job's MSL check builds SPIRV-Cross from source at
  the commits MoltenVK's release names, including the newest upstream
  release.

### Debugging MoltenVK

MoltenVK translates SPIR-V to Metal Shading Language with SPIRV-Cross when a
pipeline is created, and a failed translation surfaces only as
`vkCreateGraphicsPipelines failed: VkResult(<n>)` (issue #103). Two tools name
the shader and the error:

- **`scripts/msl-check.sh <cooked-shader-dir> [out-dir]`** translates every
  cooked entry point with SPIRV-Cross (`SPIRV_CROSS=<cli>`, default the one
  on `PATH`) and, on macOS, compiles the MSL with `xcrun metal`.
  Translation bugs differ between SPIRV-Cross revisions, so use the revision
  the MoltenVK in question embeds:
  `scripts/build-mvk-spirv-cross.sh <moltenvk-tag> <work-dir>` builds the CLI
  at that release's `ExternalRevisions/SPIRV-Cross_repo_revision` (about a
  minute; it also runs on Linux, where it reproduces translation output but
  not Metal compile errors). The `macos` job runs the check, blocking, for
  Homebrew's MoltenVK, the latest release, 1.4.1, 1.4.0 and the LunarG
  Vulkan SDK 1.4.341 tag (`spirv-cross@vulkan-sdk-1.4.341.0`; the script
  takes `spirv-cross@<tag-or-commit>` for any SPIRV-Cross revision). Homebrew's own
  `spirv-cross` and Ubuntu's 2021 package are not MoltenVK's revisions and
  both miss real failures. `mvk_debug` (below) shows MoltenVK's own
  translation.
- **`scripts/fetch-moltenvk-release.sh <tag> <work-dir>`** downloads a
  MoltenVK release's macOS dylib, checks it against the SHA-256 the script
  pins for that tag (`--list` prints the pinned tags; any other tag is
  refused), and prints an ICD manifest for `VK_ICD_FILENAMES`, to run the GPU
  tests on a MoltenVK other than Homebrew's (the `macos` job does this for
  every pinned tag, and reports a newer upstream release until it is pinned).
- **`mvk_debug` workflow input:** `gh workflow run ci.yml --ref <branch> -f
  mvk_debug=true` runs the macOS GPU tests with `MVK_CONFIG_LOG_LEVEL=4`
  (debug), `MVK_CONFIG_DEBUG=1` (the generated MSL of each converted shader)
  and `MVK_CONFIG_SHADER_DUMP_DIR` (every SPIR-V and MSL shader MoltenVK
  saw), and uploads them as the `macos-mvk-debug` artifact. The same
  variables work on a Mac when running `engine_tests` by hand (MoltenVK's
  `Docs/MoltenVK_Configuration_Parameters.md` lists them all).

### Which MoltenVK runs (macOS)

`quat-3d.app` bundles the Vulkan loader and MoltenVK (`Frameworks/`, ICD
manifest in `Resources/vulkan/icd.d`), but the loader honours the standard
driver variables first, as it does for every Vulkan application, and the
engine does not override them:

- **A LunarG Vulkan SDK environment replaces the bundled MoltenVK.** The
  SDK's `setup-env.sh` exports `VK_DRIVER_FILES` / `VK_ICD_FILENAMES` (and
  `VK_LAYER_PATH`) pointing at the SDK's own MoltenVK. The executable
  started from a shell that sourced it (directly or from a login profile),
  e.g. `quat-3d.app/Contents/MacOS/<exe>` or the packaged smoke test, runs on
  the SDK's MoltenVK. A Finder or `open` launch does not inherit the shell's
  environment, unless `launchctl setenv` or `open --env` passes the
  variables on.
  The same holds for `VK_ADD_DRIVER_FILES`, `VK_LOADER_DRIVERS_SELECT` /
  `VK_LOADER_DRIVERS_DISABLE` (manifest-name globs) and, when the bundled loader is
  not used (a build tree run against Homebrew's loader), for Homebrew's
  `molten-vk`.
- **Startup logs the driver that actually loaded** (category `rhi`, on every
  platform): `driver: MoltenVK 1.4.1 (id 14, …, Vulkan 1.4.x) on Apple M2;
  VK_ICD_FILENAMES=/Users/…/VulkanSDK/…/MoltenVK_icd.json`. The name and
  version come from `VkPhysicalDeviceDriverProperties` (`driverName`,
  `driverInfo`); the tail names the loader variable that chose the driver,
  or `ICDs: loader default discovery`. Ask for this line in any macOS
  rendering report.
- **Supported minimum: MoltenVK 1.4.0, LunarG Vulkan SDK 1.4.341.** CI's MSL
  check covers these SPIRV-Cross revisions plus Homebrew's and the latest
  MoltenVK release, so a shader that compiles there compiles on any
  supported Mac. Older MoltenVK builds are not tested. Those revisions
  mistranslate some shapes newer ones handle, such as an atomic through a
  buffer device address (#130), and `msl_portability_test` rejects those
  shapes on every platform.
- **A version of "1.4.2" does not identify a build.** MoltenVK's main branch
  has reported 1.4.2 since December 2025, seven months before the 1.4.2
  release, so a MoltenVK built from main in that window (a LunarG SDK may
  ship one) prints `MoltenVK 1.4.2` and still predates fixes the release
  has. Driver workarounds are
  therefore keyed on the first version every build of which has the fix.
- **No UNORM views of the swapchain before MoltenVK 1.4.3.** Until
  KhronosGroup/MoltenVK#2747 (June 2026) a view that reinterprets a
  swapchain image's format stays on the drawable it was first used with,
  while the image moves to another drawable on each acquire. The device
  therefore leaves `VK_KHR_swapchain_mutable_format` off on MoltenVK older
  than 1.4.3 (`rhi::swapchain_format_views_track_images`, logged at
  startup), and the editor UI composites through a scratch image and a
  same-format copy, the path `QUAT_NO_MUTABLE_SWAPCHAIN=1` selects
  elsewhere. Same pixels, one extra full-window copy per frame.
- To run on the bundled MoltenVK from an SDK shell, unset the variables
  first: `env -u VK_DRIVER_FILES -u VK_ICD_FILENAMES -u VK_ADD_DRIVER_FILES
  -u VK_LOADER_DRIVERS_SELECT -u VK_LOADER_DRIVERS_DISABLE
  quat-3d.app/Contents/MacOS/game`.

## Engine SDK

`cmake --install <build> --prefix <sdk>` produces the engine SDK (ROADMAP P8;
[`sdk.md`](sdk.md)). The install rules are in `cmake/Quat3dInstall.cmake`,
and the installed header list is `cmake/Quat3dSdkHeaders.cmake`. A new public
header that a game should use goes into that list. It must stay free of
Vulkan, VMA and other non-SDK includes, and every `engine/` header it includes
must be in the list too (`layering_check`, `public_headers_self_contained`).
A header added to a stable header's includes changes what the SDK must
install, so run the guards:

```sh
ctest --test-dir build/release -L sdk --output-on-failure
```

These guards install into `build/release/sdk-test/prefix`, then build
`examples/sdk-consumer/` and the header test against that prefix alone. A new
static library the engine links privately needs a matching `find_dependency`
in `cmake/quat3dConfig.cmake.in`. A helper target that holds a build-machine
path must stay out of the export (`$<BUILD_INTERFACE:…>` or an imported
target recreated by the config, like `quat3d_deps::lua`).

## Releases

`.github/workflows/release.yml` builds `game`, `quat-player` and `quat-pack` in Release with
`ENGINE_PACKAGE_BUILD=ON` on all three OSes (toolchain setup shared with CI
through `.github/actions/setup-build`), packages it with
`scripts/package-release.sh`, and smoke-tests each package with
`scripts/smoke-test-package.sh` (unpack, launch headless for 30 frames, require
a clean exit, a screenshot, and data resolved next to the executable):

| Package | Contents | Smoke test |
|---|---|---|
| `quat-3d-<v>-linux-x64.tar.gz` | `game` (RUNPATH `$ORIGIN/lib`), `quat-mcp`, `lib/` libc++ runtime, data | Xvfb + lavapipe |
| `quat-3d-<v>-windows-x64.zip` | `game.exe`, `quat-mcp.exe`, vcpkg DLLs (applocal), MSVC runtime DLLs, data | lavapipe |
| `quat-3d-<v>-macos-arm64.zip` | `quat-3d.app`: `game` and `quat-mcp` in `MacOS/` (both signed with the bundle), Vulkan loader + MoltenVK in `Frameworks/` (ICD manifest in `Resources/vulkan/icd.d`), data in `Resources/`, ad-hoc signed | MoltenVK, with Homebrew's Vulkan uninstalled first |
| `coin-collector-<v>[-dev.<sha>]-<os>.{tar.gz,zip}` | The sample game through `quat-pack`: `coin-collector` / `coin-collector.exe` / `Coin Collector.app` (Info.plist and icon from `game.json`) next to `game.json`, `manifest.json` and only the data it uses | as above, plus the start scene must load |

`quat-mcp` is built with `cargo build --release --locked` in
`tools/quat-mcp` before packaging (`QUAT_MCP=<path>` overrides where
`package-release.sh` takes it from), and the smoke test runs its
`--version`. Each archive carries `packaging/README-RUN-<os>.txt` (games:
`packaging/game/README-RUN-<os>.txt`) as `README-RUN.txt`. Every archive also carries `LICENSE` and a
`THIRD_PARTY_NOTICES.md` (games: the engine build's, without quat-mcp's
crates; see [game-packaging.md](game-packaging.md#licences)) generated by
`scripts/third-party-notices.sh`. That file is the repository's summary
followed by the licence text of every vcpkg port (`share/<port>/copyright`),
FetchContent package, font, bundled runtime and Rust crate in quat-mcp
(`scripts/rust-notices.py markdown`, over `cargo metadata`). CI fails in two
cases:
- `scripts/check-third-party-notices.py` (`linux-build` job) fails when a
  `vcpkg.json` dependency, a FetchContent package or a font directory has no
  row in the summary;
- `scripts/rust-notices.py check` (rust job) fails when a crate in
  `Cargo.lock` declares no licence, or one outside its accepted list.
The same job then runs `ctest -L sdk` and packages the engine SDK with
`scripts/package-sdk.sh`: `quat3d-sdk-<v>-<os>.tar.gz` (Linux, macOS) or
`.zip` (Windows), attached to the release next to the game packages
([`sdk.md`](sdk.md)).
Pushing a `v*` tag publishes a GitHub Release (tags with a `-`, e.g.
`v0.2.0-rc.1`, are prereleases) whose notes are `docs/releases/<tag>.md`
followed by GitHub's generated PR list; a release tag without that file fails
the workflow. Running the workflow by hand
(`gh workflow run release.yml --ref <branch>`) only uploads the packages as
workflow artifacts. How to cut a release: [`RELEASING.md`](RELEASING.md).

## Game projects and packaging

Games live in `games/<name>/` with a `game.json` (docs/game-packaging.md):

```sh
QUAT_GAME=games/coin-collector ./build/release/game          # edit it in the editor
QUAT_GAME=games/coin-collector ./build/release/quat-player   # play it, no editor
./build/release/quat-pack games/coin-collector --player ./build/release/quat-player \
    --out dist [--config development] [--smoke-test] [--stage-only]
```

`quat-pack` validates `game.json`, collects the files the game references
(the start scene and scenes in `content` roots → models, audio, scripts; Lua
`require`s and script literals), cooks models with `quat-cook` when it is
next to `quat-pack` or on `PATH` (R17), stages the data root with
`manifest.json`, and lays out the package with
`scripts/package-release.sh` (`--stage-only` stops after staging). Progress
lines (`[pack] step i/n ...`, `[pack] package <archive>`) drive the editor's
*File → Build & Export…* dialog and the remote `project.build` /
`project.build_status` methods, which run it in the background. Development
builds of `quat-pack` find the cooked shaders and scripts in the source
tree; package builds take `--shaders` and `--engine-root` (or
`QUAT_SHADER_DIR` / `QUAT_ENGINE_ROOT`). On Windows the layout runs under
Git Bash (`QUAT_BASH` overrides where it is).

The player resolves its game from `QUAT_GAME`, else `game.json` in the data
root next to the executable; it changes the working directory to the game
project so scene-relative paths resolve the same everywhere. Shipping
packages contain `quat-player-shipping`, which has no remote control at all;
`quat-player` honours `QUAT_REMOTE` only outside a package or in a package
whose `manifest.json` says `development` (missing or invalid: shipping), and
`QUAT_GAME` cannot raise that. `quat-pack --out` / `project.build` `output`
may not equal, lie inside or contain a content root or the start scene's
folder.
### Headless present mode

`QUAT_HEADLESS=1` renders with no window surface (ROADMAP S11.3, #394). The
device is surface-less, as the GPU tests' is, so any Vulkan GPU works,
including ones that cannot present (NVIDIA on Modal has no
`VK_EXT_headless_surface`) and machines with no display server. SDL still
runs, on its `offscreen` video driver, for events, timing and the editor's
input backend; its window has the `QUAT_WINDOW_SIZE` size and no display.

The frame loop draws into an `engine::rhi::PresentTarget`
(`include/engine/rhi/present_target.hpp`). For a window that is the
`Swapchain`. Headless it is an `OffscreenPresentTarget`: one image per frame
in flight, in the format a window would get (B8G8R8A8_SRGB where the device
renders to it), with the same usage and, as with
`VK_KHR_swapchain_mutable_format`, a UNORM view per image for the editor UI.
Acquire and present keep the window's synchronisation: acquire signals the
frame's image-ready semaphore with an empty `vkQueueSubmit2`, and present
waits the render-finished semaphore and signals the present fence. The frame
leaves its image in `TRANSFER_SRC_OPTIMAL` instead of `PRESENT_SRC_KHR`.
Screenshots (`QUAT_SCREENSHOT`), remote captures (`render.screenshot`,
`render.pick`, `profile_capture`) and `QUAT_MAX_FRAMES` work unchanged. A
window resize (remote or scripted) rebuilds the ring through the same
rebuild sequence as a swapchain (`ensure_swapchain`, #234). The mode is
explicit and never a fallback: a windowed run that gets no surface still
fails.

On lavapipe, headless frames are **byte-identical** to the windowed ones
under Xvfb. CI checks this on every run: the `Headless check` step of the
screenshot job (`scripts/ci-headless-check.sh`) renders `editor-inspector`
and `noon` again with `HEADLESS=1` and compares the PPMs with no tolerance,
except where the editor prints the measured frame time (the status bar and
the viewport overlay's fps line), which differs between any two runs,
windowed or not.
`tests/rhi/offscreen_present_target_test.cpp` covers the target itself: N
frames read back, a resolution change, and the same frames through a real
`Swapchain` on `VK_EXT_headless_surface`, byte for byte.

```sh
QUAT_HEADLESS=1 QUAT_NO_UI=1 QUAT_MAX_FRAMES=30 QUAT_SCREENSHOT=/tmp/f.ppm build/release/game
HEADLESS=1 scripts/ci-screenshots.sh build/release/game shots   # the CI set, no Xvfb
```

The screenshot jobs still render under Xvfb. To switch them over, set
`HEADLESS: 1` on the `Screenshots` step, drop `xvfb` from the runtime
packages, and keep the headless check the other way round (a windowed render
of two scenes compared with the headless ones) until the windowed path is
covered elsewhere.

### Screenshots

In the `linux-shots` jobs (also when the tests fail; see "What runs when"
for the shards), CI renders a fixed set of
scenes with the real `game` binary on lavapipe under Xvfb —
`scripts/ci-screenshots.sh`: the showcase with and without the editor UI,
`QUAT_TERRAIN=1`, `QUAT_PHYSICS=1`, the mountain-forest showcase
(`QUAT_DEMO=mountain`), an HDRI-lit showcase (`QUAT_HDRI`, the
CC0 panorama fetched by `scripts/fetch-hdri.sh`), the world clock at sunrise, solar
noon and sunset (`QUAT_TIME`, frozen), the editor's world-clock Inspector, the
volumetric clouds under the clear / cumulus / overcast weather presets, at
sunset (`QUAT_WEATHER`, `assets/scenes/sky_clouds.json`) and from inside the
top of an overcast deck (`assets/scenes/sky_clouds_inside.json`), and a foggy valley in the
mountain scene (`QUAT_WEATHER=valley_fog`), each with a frame budget, muted audio
and a per-scene timeout (`SCENE_TIMEOUT`, default 300 s; a scene row can raise its
own) so a hang fails that scene instead of the job. Each final frame is converted to PNG
(`scripts/ppm_to_png.py`, halved when 1280 px or wider, except the editor capture, kept full size so its UI stays readable). A crash, timeout or
missing image is listed in the step summary with the log tail and an
`::error` annotation. The step itself is `continue-on-error`, so every scene
still renders and publishes; the **`Capture checks` step of
`linux-screenshots` fails the run** for it, after merging the shards (`scripts/check_capture.py --results`, tested in
`tests/scripts/check_capture_test.py`): any scene that crashed, timed out,
produced no image or failed its frame checks, any scene in
`ci-screenshots.sh --list` without a row, and a missing results table. Only
a scene skipped because its downloaded assets are missing passes. A scene no
shard reported gets a `no result` row in the merged table (unless no shard
reported anything: the empty table fails as such), and the published
`entry.md` names every scene without an image on a **Not rendered** line, so
a dropped row never reads as "no change" (#355). That line comes from the
whole scene table, not from the rows that exist, and an `ok` row also needs
its PNG for the capture checks to pass. A run with no image at all (a
cancelled build, every shard stopped) is **not published**, so it never
becomes the newest run that diffs compare against (#440). A partial one is
published with an **Incomplete run** banner and an `incomplete.txt` beside
its images. The roles that compare runs (docs/FACTORY.md: Visual QA, the
Reviewer) take the newest run *without* it as their baseline. A run whose
scenes all ran and failed (a PR that breaks start-up) is a result, not a
stopped one: it is published, with every scene on its Not rendered line.
A scene that rendered but
used 80 % or more of its timeout passes with a `::warning` and a line in the
job summary: raise that row's `SCENE_TIMEOUT` before it starts timing out.
The frame
checks (`scripts/check_capture.py`, per scene): no large exact-black
rectangle (a NaN/Inf spreading through the HDR chain) and the editor scenes
must show the docked editor UI. Everything a scene must look like — its
exposure, colours, regions and its distance from a blessed reference — is
its look target (see "Look targets" below).

Where the images land:

- the `linux-screenshots` artifact (PNGs, per-scene logs, `results.tsv`;
  each shard's own output is `linux-screenshots-shard-<index>`, kept a day);
- for pushes and same-repository PRs, `scripts/ci-publish-screenshots.sh`
  commits them to the **`ci-screenshots` branch** under
  `runs/<pr-N or branch>/<short-sha>/` and rebuilds `index.md` there (newest
  first, images inline), then shows them inline in the step summary. Commits
  are append-only (no force-push; a lost push race re-applies on the new
  tip). Fork PRs never publish. Publishing runs in its own
  `publish-screenshots` job (the only one with a write token; the build and
  screenshot jobs are read-only), from the uploaded artifact. Retention: each publish keeps
  the newest 10 runs per PR/branch and the newest 20 of `master`
  (`KEEP_RUNS`, `KEEP_DEFAULT_RUNS`) at the branch tip; older run
  directories are deleted there but stay in the branch history. When the
  branch grows too large, re-root it by hand — the only force-push allowed,
  on this machine-owned branch only: check out `ci-screenshots`, `git
  checkout --orphan tmp && git commit -m "Re-root ci-screenshots"`, then
  `git push --force origin tmp:ci-screenshots` (an orphan commit of the
  current tip keeps `looks/`, the blessed look-target references; never
  drop that folder). To read them without the browser:
  `git fetch origin ci-screenshots && git show origin/ci-screenshots:index.md`.

Scenes built from downloaded CC0 assets (the `cinematic` row) need them
fetched first: before the Screenshots step, CI runs
`scripts/fetch-polyhaven.py` on every `assets/showcase/*/assets.json` with
the build's `quat-cook`, caching the result (`actions/cache`): the downloads
keyed on the manifests and the fetch script, the cooked models and terrain
sets also on the SHA-256 of the `quat-cook` binary (#376). Every cook stamp
records that hash too, so a GLB or terrain set made by another build of the
cooker is cooked again, in CI and locally after a pull. The binary covers
everything the cook depends on, which a list of source paths could not: the
engine libraries `engine_cook` links (images and alpha-coverage mips, glTF,
core, terrain), the vcpkg packages that encode and simplify (libktx,
meshoptimizer, fastgltf) and the compiler. Release builds of the same inputs
have been byte-identical across CI runs (three `linux-game` artifacts
compared, #376), and code the cooker doesn't call isn't linked in, so
unrelated engine changes keep the cache. Nothing enforces that: clang and
libc++ come unpinned from apt, so a toolchain update (or a runner-image
rollout reaching jobs of one run unevenly) changes the hash and costs one
re-cook, never a stale render. `linux-build`'s job summary names the cooked
key and whether it hit, so such drift is visible. The cooked and download
caches are saved by pull-request and merge-queue runs too: the screenshot
shards and `linux-tests` restore, within the same run, what `linux-build`
saved, so a miss cooks once per run, not once per job. `--recook` cooks everything again
regardless. Fetching is
`continue-on-error` with a 25-minute timeout, and its downloads and cooked models are cached separately; a row whose manifest is not satisfied is reported as
*skipped (assets not fetched)*, not as a failure. See
[`cinematic-showcase.md`](cinematic-showcase.md).

Run locally: `scripts/ci-screenshots.sh build/release/game /tmp/shots`
(`SCENES="showcase physics"` picks a subset; needs `xvfb` and
`mesa-vulkan-drivers`). `scripts/ci-screenshots.sh --list` prints the scene
names it would render (with `SHARD=K/3`, one shard's), without a game binary.

#### Adding or changing a screenshot row

Each row is one file, `scripts/screenshots/<scene>.json` (#369): adding a
scene adds a file, and changing one edits only its own file, so feature PRs
do not conflict over a shared table. The file name is the scene name, which
the published renders and the look targets key on, so never rename a row by
accident. `scripts/screenshot_rows.py` reads and validates the files and
documents every field:

```json
{
  "order": 2350,
  "frames": 40,
  "timeout": 600,
  "env": {
    "QUAT_NO_UI": "1",
    "QUAT_SCENE": "assets/scenes/my_feature.json"
  },
  "caption": "My feature (R99.1): what the frame shows",
  "notes": ["Why the row exists and how its numbers were chosen."]
}
```

- `order` places the row in the table (rows sort by `order`, then name).
  Rows are numbered in hundreds; pick a free number between the rows it
  belongs with.
- `frames` (`QUAT_MAX_FRAMES`) and `caption` are required. `env` is the
  scene's environment, one string per variable (no spaces, `|` or glob
  characters in a value; `@OUT@` stands for the run's output directory, for
  a scene file `ci-screenshots.sh` writes there, like `gi-room-off`'s).
  `timeout` raises the 300 s default for a slow scene.
- `assets` names a `scripts/fetch-polyhaven.py` manifest (the row is
  skipped when it was not fetched), `hdris` lists `"<id> <resolution>"`
  panoramas for `scripts/fetch-hdri.sh`, and `editor: true` marks an
  editor-UI capture (checked with `--editor`, never downscaled).
- `checks` are the legacy per-scene `scripts/check_capture.py` flags, each
  with the reason it exists (`{"args": "--min-ground-luma 40", "why": ...}`).
  A new per-scene check goes in the scene's look target instead
  (`tests/looks/<scene>.json`, "Look targets"); the look target is keyed on
  the same scene name.
- `shard` places a slow row on CI shard 1 or 2; rows without one render on
  the last shard.

Check a new row with `python3 scripts/screenshot_rows.py table` and
`python3 -m unittest discover -s tests/scripts -p "screenshot_rows*_test.py"`
(also run by CTest as `screenshot_rows`).

### Look targets

**Tonemapper (#367).** The default operator is Khronos PBR Neutral
(`k_default_tonemap_operator`); a scene's `render_settings.tonemap.operator`
overrides it, and `QUAT_TONEMAP=aces|agx|neutral` forces one for a whole run
(comparison captures). Switching the default from ACES moved every look
target; comparison sheets (ACES, AgX, Neutral per row) are on `scratch/367-tonemap-sheet`.
Neutral has no filmic toe, so tests that calibrate against the ACES curve pin
`TonemapLook::op = aces` explicitly.

**Editor rows are pinned (`QUAT_EDITOR_CAPTURE=1`).** The editor-* rows set
it: fps and frame-time text shows a fixed 60 fps / 16.67 ms, and the Assets
panel lists the fixture project `tests/fixtures/editor-capture` instead of the
repository's `assets/` tree, so a PR that adds an asset folder or a run on a
slower runner does not move them. Changing the fixture changes those
captures; bless them like any look change.

Every CI scene has a **look target**, `tests/looks/<scene>.json` (ROADMAP
S10, #321): what the capture must look like, not just that it rendered.
`linux-screenshots` checks each merged capture against it with
`scripts/ci-look-targets.sh` (one generic checker, `scripts/look_targets.py`;
it runs on the PNGs already rendered, so it adds ~15 s plus the package
install, not a render). A target holds:

- **global bands**: mean / median / p5 / p95 luma, clipped and crushed
  shares, RMS contrast, CIELAB chroma (saturation), noise, and the horizon
  step (#222);
- **regions** (rects in fractions of the frame) with bands, a mean colour
  within a CIEDE2000 ΔE of a target, a hue range, speckle (#310), snow-white
  share, an emitter's glow / halo / glare;
- **relations** between two regions ("the far ridges are bluer than the near
  slopes by at least 15 b*");
- a **reference**: a published capture on `ci-screenshots`, pinned by its
  SHA-256, and a FLIP budget (NVIDIA's reference implementation) against it.

The format, every metric and why each hand-set band is what it is are in
[`tests/looks/README.md`](../tests/looks/README.md). A failed look turns
the scene's `results.tsv` row into `bad look: <check> <value> outside
<band>`, which fails the capture checks; the step summary and each
published run's `looks.md` list every check with its measured value and
band, and `entry.md` gains a **Look** column.

**Blessing a look change.** A PR that changes a look on purpose updates
the scene's target in the same PR, from its own published run:

```sh
git fetch origin ci-screenshots
python3 -m venv .venv-looks && .venv-looks/bin/pip install -r scripts/requirements-looks.txt
.venv-looks/bin/python scripts/look_targets.py bless --run runs/pr-<N>/<short-sha> \
    --scenes cinematic clouds-sunset        # omit --scenes for every scene
git diff tests/looks                        # the reviewable change
```

`bless` sets every band's `value` and every region colour to the run's
measurements and points the reference at the run; `min` / `max`
invariants, tolerances, regions and relations stay as written, and a run
that breaks an invariant is refused (change the invariant by hand, with a
reason in its `note`). `--new` seeds a target for a new scene. The
reviewer sees the new numbers in the diff and the new reference in the
run. The publish job then copies each referenced image to
`looks/<scene>-<sha16>.png` on `ci-screenshots`, which run retention never
prunes. Check locally against the branch with
`scripts/look_targets.py check --images <dir of PNGs> --refs-rev origin/ci-screenshots`,
or run the CI step itself: `REFS_REV=origin/ci-screenshots scripts/ci-look-targets.sh <dir>`
(the directory needs the run's `results.tsv`).

**Targets are per renderer.** A reference and its bands hold for the
renderer they were blessed from: an L4 frame differs from lavapipe's by far
more than any band (a mean difference of 15–65 levels on several scenes). So
lavapipe's targets are `tests/looks/<scene>.json`, and any other renderer's
are `tests/looks/<renderer>/<scene>.json` (`nvidia-l4`, …). The renderer
comes from the run itself, never from a setting:
- `ci-screenshots.sh` writes `renderer.txt` from its logs' `selected GPU`
  line (`scripts/renderer_id.py`), the shard merge keeps it (or writes
  `mixed`), and the publish job stores it with the run and names it in
  `entry.md`.
- `ci-look-targets.sh` checks a set only against its renderer's targets. A
  scene without one there is "no target", which is not a failure, and is
  never judged by another renderer's. `mixed` or `unknown` fails every look.
- `bless --renderer nvidia-l4 --run …` writes only that renderer's targets,
  and refuses a run whose `renderer.txt` names another (a run without one is
  lavapipe's). A renderer's first target starts from lavapipe's, so regions,
  relations and hand-set invariants carry over, and every measured value is
  re-measured.
- `scripts/compare_png_sets.py --same-renderer` refuses to diff two runs
  drawn by different renderers.

The packages are pinned with hashes in `scripts/requirements-looks.txt`,
generated from `scripts/requirements-looks.in` with
`pip-compile --generate-hashes --allow-unsafe` (pip-tools); change the `.in`
file and regenerate, never edit the `.txt` by hand.

Never widen a band to make an unintended change pass: find what moved it
(see LEARNINGS, "re-derive the bands from master's current renders").

## Generated assets

The nature models in `assets/meshes/nature/` (conifers and their
distant-forest variants, broadleaf trees, rocks, a bush) are generated, not
authored: `tools/asset-gen` builds them procedurally from a seed and writes
glTF 2.0 binaries. The `quat-asset-gen` tool is not part of the default
build (`EXCLUDE_FROM_ALL`; its library is built for `engine_tests`); after
changing the generator, build it explicitly and regenerate:

```sh
cmake --build --preset release --target quat-asset-gen
./build/release/tools/asset-gen/quat-asset-gen assets/meshes/nature   # --seed N (default 1)
```

`AssetGen.CommittedAssetsAreCurrent` fails while the committed files are
stale. The mountain showcase (`assets/scenes/mountain_forest.json`) scatters
them; `MountainScene.*` checks its instance counts and that every placement
respects its layer's slope / height limits.

## Building in a cloud container

Claude Code cloud sessions start without the toolchain. Use the `quat-3d`
cloud environment (it allows `codeload.github.com` and `www.lua.org`, which
vcpkg needs; the default environment blocks them), then:

```sh
# toolchain + SDL3 system headers
apt-get update
apt-get install -y libc++-18-dev libc++abi-18-dev pkg-config libvulkan-dev \
  libx11-dev libxext-dev libxft-dev libxcursor-dev libxrandr-dev libxi-dev \
  libxss-dev libxtst-dev libxfixes-dev libxkbcommon-dev \
  libwayland-dev wayland-protocols libegl-dev libdecor-0-dev autoconf automake libtool

# vcpkg at the manifest baseline
git clone https://github.com/microsoft/vcpkg.git ~/vcpkg
git -C ~/vcpkg checkout 10ceb139a610ebf3c6aa49cdc4a4b7f3db5d3f2b
~/vcpkg/bootstrap-vcpkg.sh -disableMetrics

# slangc (GitHub release downloads are reachable), checked against the
# SHA-256 that .github/actions/setup-build/action.yml pins
curl -fsSLo /tmp/slang.tgz https://github.com/shader-slang/slang/releases/download/v2025.12/slang-2025.12-linux-x86_64.tar.gz
echo "8ff27feb4355bcdb5749e8c2156dd79e3756c452d9fe30836da111470568ed0f  /tmp/slang.tgz" | sha256sum -c -
mkdir -p ~/slang && tar xzf /tmp/slang.tgz -C ~/slang
export PATH="$HOME/slang/bin:$PATH"

# If GitHub's archive downloads are refused (HTTP 403 "GitHub access to this
# repository is not enabled for this session") while `git clone` of public
# repositories works, rebuild the archives from git instead; the script
# checks each against the port's SHA-512 (see its header)
export X_VCPKG_ASSET_SOURCES="x-script,$PWD/scripts/vcpkg-git-archive.sh {url} {sha512} {dst}"

cmake --preset release -DENGINE_PROFILE=OFF   # first run builds all dependencies (long)
cmake --build --preset release
VK_ICD_FILENAMES=/opt/lavapipe/lvp_icd.json ctest --test-dir build/release --output-on-failure
```

Configure also fetches ACL v2.1.0 and RTM v2.2.0 (header-only animation
compression, `cmake/FetchAcl.cmake`) with git from GitHub. Offline, pass
`-DFETCHCONTENT_SOURCE_DIR_ACL=<acl clone> -DFETCHCONTENT_SOURCE_DIR_RTM=<rtm clone>`.

### Compile-checking without vcpkg

When vcpkg can't download (blocked network), clone the dependency headers at
the versions vcpkg pins (`grep '"version' ~/vcpkg/ports/<port>/vcpkg.json`)
into `~/deps` and run `scripts/check-compile.sh <files...>`. It configures the
real project once in `build/check-compile` with header-only stand-ins for the
vcpkg packages (`scripts/check-compile/stub-packages.cmake`, which maps each
package to its clone), then compiles each file with `-fsyntax-only` exactly as
`compile_commands.json` says its CMake target does: that target's include
directories, definitions and flags (#241). A file compiled by several targets
is checked once per target (the application layer for `game`, `quat-player`
and `quat-player-shipping`), and an include the target can't resolve fails as
it does in CI. The configure takes about a second and re-runs only when a
CMake file changed; compiles run in parallel (`CHECK_JOBS`).

```sh
mkdir -p ~/deps && cd ~/deps
git clone --depth 1 --branch v3.16.0 https://github.com/skypjack/entt.git
git clone --depth 1 --branch v3.4.0  https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator.git vma
git clone --depth 1 --branch v5.5.0  https://github.com/jrouwe/JoltPhysics.git jolt
git clone --depth 1 --branch v0.9.0  https://github.com/spnda/fastgltf.git
patch -d fastgltf -p1 < <repo>/ports/fastgltf/0001-parse-node-weights.patch  # the overlay port's fix
git clone --depth 1 https://github.com/nothings/stb.git
git clone --depth 1 --branch release-3.4.10 https://github.com/libsdl-org/SDL.git sdl
git clone --depth 1 --branch 0.11.25 https://github.com/mackron/miniaudio.git
git clone --depth 1 --branch v1.92.8-docking https://github.com/ocornut/imgui.git
git clone --depth 1 https://github.com/CedricGuillemet/ImGuizmo.git imguizmo
# imgui-node-editor (Behaviour panel): the vcpkg port's tag plus its patches,
# which make 0.9.3 build against imgui 1.92; vcpkg also installs its headers
# under imgui-node-editor/, which ine-inc/ stands in for
git clone --depth 1 --branch v0.9.3 https://github.com/thedmd/imgui-node-editor.git
for p in fix-vec2-math-operators remove-getkeyindex fix-imgui-v1.92.5; do
  patch -d imgui-node-editor -p1 < ~/vcpkg/ports/imgui-node-editor/$p.patch; done
mkdir -p ine-inc && ln -sfn ~/deps/imgui-node-editor ine-inc/imgui-node-editor
GIT_LFS_SKIP_SMUDGE=1 git clone --depth 1 --branch v4.4.2 https://github.com/KhronosGroup/KTX-Software.git ktx
git clone --depth 1 --branch v1.1.1 https://github.com/zeux/meshoptimizer.git
# simdjson: fastgltf's parser, read directly for glTF extras (R25.2)
git clone --depth 1 https://github.com/simdjson/simdjson.git
# engine_geometry (R23.1): triangulation (Clipper2 is vendored in src/geometry/vendor)
git clone --depth 1 --branch v2.2.4 https://github.com/mapbox/earcut.hpp.git earcut
# ACL + RTM (animation compression; not in vcpkg — cmake/FetchAcl.cmake pins them)
git clone --depth 1 --branch v2.1.0 https://github.com/nfrechette/acl.git
git clone --depth 1 --branch v2.2.0 https://github.com/nfrechette/rtm.git
# Lua + sol2 (engine_script, G7); glm as vcpkg pins it (Ubuntu's 0.9.9.8 is
# laxer, see LEARNINGS); GoogleTest for tests/
git clone --depth 1 --branch v3.5.0 https://github.com/ThePhD/sol2.git
git clone --depth 1 --branch v5.4.8 https://github.com/lua/lua.git
git clone --depth 1 --branch 1.0.3 https://github.com/g-truc/glm.git
git clone --depth 1 --branch v1.17.0 https://github.com/google/googletest.git
# Recast/Detour as vcpkg installs them (<recastnavigation/Recast.h>), and
# GameNetworkingSockets' headers
git clone --depth 1 --branch v1.6.0 https://github.com/recastnavigation/recastnavigation.git
mkdir -p recast-inc/recastnavigation && cp recastnavigation/{Recast,Detour,DetourCrowd,DetourTileCache,DebugUtils}/Include/*.h recast-inc/recastnavigation/
git clone --depth 1 --branch v1.4.1 https://github.com/ValveSoftware/GameNetworkingSockets.git gns
apt-get install -y nlohmann-json3-dev libvulkan-dev libc++-dev libc++abi-dev ninja-build

cd <repo>
scripts/check-compile.sh src/scene/scene.cpp tests/scene/*_test.cpp
```

Environment (see `scripts/check_compile.py`): `DEPS` (default `~/deps`),
`EXTRA_FLAGS` appended to every command (e.g.
`-Wshorten-64-to-32 -Wconversion` for MSVC's narrowing errors),
`COMPILE_COMMANDS` to use a real build's database instead of configuring,
`CHECK_CMAKE_ARGS` / `CHECK_BUILD_DIR` for another configuration. The default
is the editor build with `ENGINE_PROFILE=OFF`; both profiling configurations
must compile, so for `ON` clone Tracy at the vcpkg version
(`git clone --depth 1 --branch v0.13.1 https://github.com/wolfpld/tracy.git`)
and run with `CHECK_CMAKE_ARGS=-DENGINE_PROFILE=ON
CHECK_BUILD_DIR=build/check-compile-profile`. A package the project newly
finds needs a stand-in line in `stub-packages.cmake` (the check's configure
fails with CMake's "could not find package" until it has one).

This catches compile errors and warnings, not link errors or test failures.
Lua builds into a static library with one compiler call per file, so the
script tests can be linked and run locally:

```sh
(cd ~/deps/lua && for f in l*.c; do case $f in lua.c|ltests.c) continue;; esac
   cc -O2 -DLUA_USE_POSIX -c $f; done && ar rcs liblua.a l*.o)
```

The `quat_player_shipping_has_no_remote` check (`cmake/CheckNoRemoteControl.cmake`)
can be approximated without a link: compile the shipping player's app-layer
sources (`QUAT_SHIPPING_APP_SOURCES` with `-DQUAT_SHIPPING`, plus
`game_world_runtime`'s sources without it) with `-c -O2` and run its pattern
over `nm -C` of the objects. Data types in `engine::remote::` count: remote-only
wiring (screenshot cameras, `terrain.status`) belongs in code compiled per
executable, guarded by `QUAT_SHIPPING`, not in the shared world library.

Modules whose dependencies are header-only (animation and terrain need glm;
remote needs nlohmann-json and glm — `apt-get install nlohmann-json3-dev
libglm-dev`) can also be linked and their tests run, against a GoogleTest built
with libc++ in `~/deps/googletest/build`:

```sh
G=~/deps/googletest
clang++ -std=c++23 -stdlib=libc++ -Wall -Wextra -Wshadow -fno-exceptions -fno-rtti \
  -DGLM_FORCE_DEPTH_ZERO_TO_ONE -DGLM_FORCE_RADIANS -Iinclude -Isrc -Itests \
  -isystem $G/googletest/include src/remote/*.cpp tests/remote/*_test.cpp \
  $G/build/lib/libgtest_main.a $G/build/lib/libgtest.a -lpthread -o /tmp/remote_tests
/tmp/remote_tests
```

## Real GPU on Modal

CI's GPU tests run on lavapipe. `tools/modal/gpu_tests.py` runs the same
suite (`engine_tests --gtest_filter=Gpu* --require-gpu --validation`) on a
real NVIDIA GPU on [Modal](https://modal.com), from a cloud session or any
machine with Modal credentials. The default is one L4 (Vulkan 1.4, driver
620.x, under Modal's gVisor sandbox).

**Where the binary comes from.** Nothing is compiled on Modal. CI's Linux
job (`linux-build` on the pull-request tier, `linux-tests` on the full tier)
runs `scripts/pack-gpu-tests.sh`. It packs `engine_tests`, `cooked/` and the
tracked tree, because the test binary finds them through absolute paths
compiled into it. CI uploads the result as the `linux-gpu-tests-<attempt>`
artifact and keeps it for 3 days (not for forks' PRs). The runner downloads it with `gh`, caches
it under `~/.cache/quat-gpu-tests/`, and unpacks it in the container at the
CI checkout path. A cloud container can't run vcpkg (GitHub access is scoped
to this repository), so the CI build is also the only full build available
there. A local `scripts/pack-gpu-tests.sh` tarball from an Ubuntu 24.04
build works too (`--bundle`).

**Runtime image.** `ubuntu:24.04` plus `libc++1-18` (the CI build links
libc++ dynamically), `libvulkan1`, `vulkan-validationlayers` and
`vulkan-tools`. It also needs `libglvnd0 libgl1 libglx0 libegl1 libgles2
libx11-6 libxext6`: without them the NVIDIA ICD that Modal mounts at
`/etc/vulkan/icd.d/nvidia_icd.json` fails to load. Packages are installed
with `--no-install-recommends`, so Mesa's Vulkan drivers stay out and the
L4 is the only device (the RHI would prefer the discrete GPU anyway). Modal
caches the image after the first build.

```sh
pip install 'modal[api-proxy-support]'   # plain `modal` can't use a cloud session's proxy
# MODAL_TOKEN_ID / MODAL_TOKEN_SECRET in the environment
python3 tools/modal/gpu_tests.py --spend                     # this billing month's spend
python3 tools/modal/gpu_tests.py --branch feat/x --dry-run   # pick the bundle, check the budget
python3 tools/modal/gpu_tests.py --branch feat/x             # run Gpu* on an L4
python3 tools/modal/gpu_tests.py --run-id <id> --filter 'GpuGi*' --timeout 300
python3 tools/modal/gpu_tests.py --run-id <id> --gpu A10G --no-validation \
    --also-run-disabled --filter 'GpuGiTiming.*'                 # GI timings (disabled in CI)
```

Timing tests are `DISABLED_` so lavapipe CI skips them, and gtest skips a
disabled test even when the filter names it: `--also-run-disabled` passes
`--gtest_also_run_disabled_tests`. Time without the validation layer.

**Which GPU.** Tests run on the default L4, the cheapest GPU that runs
the suite. Profiling and timing runs (`profile_capture`, GI timings) use
`--gpu A10G`. It is Ampere, like the owner's RTX 3070, so its numbers can be
compared with theirs.

Without `--bundle`, `--run-id` or `--branch`, the runner uses master's newest
bundle. It prints `nvidia-smi`, `vulkaninfo --summary`, the gtest output and
a summary, and exits non-zero when a test fails or the run times out.
The whole `Gpu*` suite (477 tests) takes about 65 s on the L4, about 70 s
of container time, and costs about $0.02. Lavapipe takes 230 s on 4 cores
for the same suite.

**Rendering a game frame there.** NVIDIA's driver on Modal does not offer
`VK_EXT_headless_surface`, so the `GpuDevicePresent.HeadlessSurface…` and
swapchain-rebuild tests skip, and Xvfb gives it no presentable surface
either. The game runs there in [headless present mode](#headless-present-mode)
(`QUAT_HEADLESS=1`). When the bundle holds `build/release/game` (CI's
pull-request tier packs it), `--capture-frames N` runs it after the tests for
N frames and writes the last one to `--capture-out` (default
`modal-capture.ppm`; `scripts/ppm_to_png.py` converts it). `--capture-env
QUAT_X=value` (repeatable, `QUAT_*` settings only) picks the scene:

```sh
python3 tools/modal/gpu_tests.py --branch feat/x --filter 'GpuOffscreenPresent.*' \
  --timeout 200 --capture-frames 30 --capture-env QUAT_WINDOW_SIZE=960x540 \
  --capture-env QUAT_SCENE=assets/scenes/gi_room.json --capture-env QUAT_NO_UI=1
```

The result comes back inline: with `restrict_modal_access` the container
cannot upload a blob, and a result over Modal's inline limit (about 2 MiB)
fails with `AuthError 401`, taking the test report with it. The frame
travels zlib-compressed and must stay under 1.5 MB, so capture at a modest
`QUAT_WINDOW_SIZE` (960x540 is about 0.4 MB compressed). On the L4 that run
takes 18 s of container time (15 s of tests, 14 s for the 30-frame capture).

Remote control (`profile_capture` over `QUAT_REMOTE`) works headless too; a
runner mode that drives it on Modal is a follow-up.

**A short video of one scene** (`tools/modal/frame_sequence.py`, #455):
renders a CI screenshot row headless on the GPU for a frame range at a fixed
step, using the engine's frame-sequence capture (`QUAT_SCREENSHOT_SEQUENCE`,
#546). The container encodes the frames with ffmpeg (installed in an image
layer that only sequence runs use; the function still runs with
`block_network`) and returns only `sequence.mp4` and `strip.png` (four frames
across the range). `sequence.json` records the run. The bundle is
`scripts/pack-screenshot-bundle.sh`'s, built from a checkout whose game has
both features. The run goes through the same cost guard and launch path as
the test and screenshot runs:

```sh
python3 tools/modal/frame_sequence.py --bundle shots-bundle.tar --assets-from . \
  --scene mountain-forest --range 30:209 --fps 30 --out modal-video
```

`--range 30:209` at 30 fps is 6 s of game time, starting a second in so that
animation (wind) is already running. `--window-size WxH` overrides the
scene's size. Without `--timeout` it reserves 360 s, about $0.16 at L4 rates.

**Cost guard: lease admission** (`tools/modal/admission.py`, pricing in
`tools/modal/gpu_guard.py`). The owner's Modal plan includes a **$30 monthly
allowance** that resets on the 1st. Modal's own app list is the shared lease
table, so the guard works across machines and CI runners without a ledger:
- **Every run's app is named `quat-gpu-tests-<gpu>-t<timeout>`**, so any
  client can price a live run: its worst case (below). A live app with any
  other name refuses every run (it can't be priced).
- **Check, acquire, verify.** A run checks first, then creates its app
  (`app.run()`: the app exists, no container yet, $0). It then lists the apps
  again and orders the live runs by `(created_at, app_id)`. It is admitted
  only if it and every run ordered before it fit the caps together, and at
  most 3 are live (`MAX_CONCURRENT`). Otherwise it leaves `app.run()`, which
  stops the app at about $0, and falls back. An earlier run never yields to a
  later one: no livelock, and the admitted set never exceeds the caps
  whatever the timing.
- **The month.** Spend is counted over the current billing month, started a
  day early: Modal doesn't document whether the cycle starts at 00:00 UTC, so
  the last day of the previous month counts twice rather than not at all. The
  guard adds:
  - the billing report (`workspace.billing.report`, in requests of up to 31
    days, ending at tomorrow's midnight so today counts);
  - what the report lacks of the listed apps (below), and never less than
    $0.50 for runs the list no longer shows;
  - the reservations of the runs ahead;
  - this run's worst case.

  The total must fit `--budget-usd`: the default and hard cap are both $25
  (`MAX_BUDGET_USD`), and raising it is a reviewed code change.
- **Per-app reconciliation.** The report's rows carry `object_id` (the app
  id). A stopped app the report doesn't have yet counts for its lifetime at
  its GPU's rate (the dearest GPU for an unrecognised name). An app that
  stopped within the last hour counts for the larger of its row and that
  estimate, since the row may be partial.
- **It also refuses** when `modal app list` fails or has an unreadable row,
  and when the report is empty although apps have run in the window.

**Pacing: a token bucket.** The bucket holds at most $0.35 (about two
screenshot runs' reservations, or one run's reservation if that is larger).
It refills at the day's pacing cap ÷ 24 per hour. The pacing cap is
max(`--daily-budget-usd`, default $0.80, the month's remaining budget ÷ the
days left in it), so budget left unused early in the month can be spent
later. Every run of the last 24 h draws its cost when it starts, and the
live runs ahead draw their reservations. Today's report rows for apps the
list no longer shows draw at 00:00. A run is admitted if the bucket stays
≥ 0 after its own reservation. So the GPU runs spread over the day (about
15 screenshot runs a day at $0.83) instead of going to the first runs
after 00:00 UTC.

**Deadlines on every Modal call.** `modal app list` has 60 s, and the billing
report and rates have 90 s each, run in a daemon thread. On expiry the run
falls back (rates fall back to the published floors).

**Client deadline.** The function timeout doesn't bound a container that
fails to start, because Modal keeps restarting it. On 2026-12-02 a
serialisation bug crash-looped for ten minutes. The runner therefore spawns
the call and waits at most `--timeout` + 180 s, then cancels it, terminating
its containers, and the app stops. The function itself lives in
`tools/modal/suite_remote.py`, which the image ships with
`add_local_python_source`.

**In CI** (job `modal-gpu`, `tools/modal/ci_gpu.py`). After `linux-tests`
(the full tier), the job runs the suite on an L4 from the bundle packed in
the same run, with a 300 s timeout. **It runs only on the merge queue,
pushes to master and manual dispatch** (the owner's allocation of the Modal
budget, 2026-12-02). Pull requests keep the lavapipe GPU suite and start no
Modal job at all. It uses the `MODAL_TOKEN_ID` / `MODAL_TOKEN_SECRET` Actions
secrets. There is no job-level concurrency group: concurrent runs (several
queue entries) are the lease admission's to order. Budget and
infrastructure never fail it. These all choose the **lavapipe fallback**,
where the GPU results of the Linux jobs stand, and say so in the job summary
and a notice:
- missing secrets, a missing bundle or a failed client install;
- the monthly cap, the pacing bucket, three runs already live, or a live
  app the guard can't price (at either admission check);
- a guard, billing or Modal error, or a missed deadline.

**Who can start a Modal run from CI.** Only accounts with write access,
through:
- the merge queue;
- a push to master;
- a manual `workflow_dispatch`.

No pull request can, whether from this repository or a fork, and neither
can someone else's comment, a label or a `workflow_run`. This is enforced
in layers:
- the job's `if:` (`merge_group`, master pushes and dispatch only, never
  `pull_request`), repeated on the step;
- the `MODAL_*` secrets exist only as `env` on the one step with
  `id: modal`, never job- or workflow-level, and the job may only read the
  repository;
- GitHub withholds secrets from fork PRs anyway;
- `scripts/check-modal-ci.py`, run in the changes job and as ctest
  `modal_ci_isolation`, fails CI if any workflow gains
  `pull_request_target`, `workflow_run`, `issue_comment` or
  `repository_dispatch`, uses a `MODAL_*` secret anywhere else, passes
  secrets on wholesale (`secrets: inherit`, `toJSON(secrets)`), or lets the
  job or the step run on anything but those three events (its `if:` must
  hold the allowlist and never mention `pull_request`);
- the runner's limits: one single-use container with `block_network`,
  `restrict_modal_access`, no `MODAL_*` in the test environment, the cost
  guard and the client deadline.

The bundle comes from the same run, so it was built from this repository's
code. `--run-id` and `--branch` also check the run's provenance.

The job is informational, not part of the required `linux` check, while the
known L4 failures (#388–#393) are open. Tests that fail on the L4 show as a
warning with the list in the summary. The job fails on an unlisted failure,
and on any run that did not finish, known failures or not: a signal or abort
(any exit code but 0 and 1), no closing `[==========] N tests … ran.` line,
or N different from the count `--gtest_list_tests` gives for the same filter
in the same container. `tests/scripts/modal_ci_policy_test.py`
(ctest `modal_ci_policy`) covers the fallback cases and the pacing arithmetic.

**Screenshots on the GPU** (job `modal-screenshots`,
`tools/modal/ci_screenshots.py`). This job renders CI's whole screenshot
suite headless on an L4 (`HEADLESS=1 scripts/ci-screenshots.sh`) from a
bundle `scripts/pack-screenshot-bundle.sh` packs in the job: the tracked
tree, the game and `cooked/`. The showcase assets and HDRIs come from
linux-shots' caches (or are fetched on the runner, since the container has
no network). They go into cached image layers, so an unchanged set is not
uploaded again. Measured on 2026-12-02: 44 scenes rendered in 169 s, with
186 s of client wall time and about $0.05 billed. The CI timeout is 360 s,
for a worst-case reservation of $0.162.

The trust rules, the secrets layout and the fallbacks are `modal-gpu`'s, and
so are the events: **only the merge queue, master pushes and manual runs**
render on the GPU. Pull requests always render on the lavapipe shards and
start no Modal job, whatever `MODAL_SCREENSHOTS` says.
**Admission first** (job `modal-admission`, right after `changes`): the
guard's precheck, launching nothing, outputs `granted`. A refused run skips
`modal-screenshots`, so the lavapipe shards start straight after
`linux-build`, as with the switch off. Only an admitted run waits for the
GPU job, whose own check (once its app exists) is binding.

The GPU path counts only when the run finished (exit 0, no timeout) with a
row for every scene `ci-screenshots.sh --list` names, each `ok`. On the full
tier, the determinism scenes (`mountain-forest`, `showcase`) are rendered a
second time in the same container and must match byte for byte (#128, the
shards' Determinism check). Anything else falls back. Under `replace`, the
headless check (headless frame = windowed frame on lavapipe, S11.3) runs as
its own small job, `linux-headless`, alongside the GPU job: the shards that
carry it as a step don't run there. The repository variable
`MODAL_SCREENSHOTS` switches all of this:

| `MODAL_SCREENSHOTS` | What runs |
|---|---|
| unset / `off` | lavapipe shards only; the job is skipped |
| `alongside` | both. The GPU PNGs are the `linux-screenshots-modal-<attempt>` artifact, for comparing before the GPU look targets are blessed. When admitted, `linux-shots` waits for the job (a few minutes). |
| `replace` | the GPU PNGs are uploaded under the shard name and merged, checked and published like the shards, and `linux-headless` runs the headless check. The lavapipe shards run only when admission refused the GPU or the job fell back. |

With `replace`, the lavapipe shards (`linux-shots`) do not run at all when
the GPU rendered the screenshots; they are the automatic fallback for
everything else. The job's `path` output is `modal` only after a finished
run with every scene `ok` *and* a successful upload of its PNGs (its last
step, `result`). The shards render whenever it is anything else: a refused
admission (budget, pacing bucket, live runs: the GPU job is then skipped), a
refusal once its app existed, missing credentials, a Modal error or hang, a
partial run, a scene that failed on the GPU, a differing second render, a
failed upload, a crashed job (no output) or a fork's PR (the jobs are
skipped). `tests/scripts/ci_modal_screenshots_flow_test.py` (ctest
`ci_modal_screenshots_flow`) evaluates the real `if:` conditions and the
`linux` aggregate's check for each of these cases and setting.
`tests/scripts/modal_ci_screenshots_test.py` (ctest `modal_ci_screenshots`)
runs `ci_screenshots.py` with the real cost guard against a faked Modal
workspace: the L4 run, the monthly budget, the pacing bucket and the live-run
cap, a refusal once its app existed, a Modal error, a timeout, a partial run
(non-zero exit, missing, extra or repeated rows), a failed scene, a
differing or missing determinism render, missing credentials or bundle, and
`--admission-only` granting and refusing.

Switch to `alongside` and then `replace` only after the owner has approved
the GPU's look targets, blessed from a GPU run (`scripts/look_targets.py bless
--renderer nvidia-l4 --run runs/<key>/<sha>`, written to
`tests/looks/nvidia-l4/`). Look targets are per renderer (see "Look
targets"), so GPU captures are never checked against lavapipe's targets.
Until GPU targets exist, a GPU run checks no looks at all ("no target"),
however it renders.

**Concurrent runs** (CI's jobs, other sessions) are what the lease admission
is for: up to 3 at once, each admitted against the runs created before it.
`tests/scripts/modal_admission_test.py` (ctest `modal_admission`) plays two
runs through every interleaving of check, create and verify, against a
shared fake app list. In each one, the admitted runs fit the limits and the
first app created is admitted.

The worst case is the GPU, 4 cores and 8 GiB, billed for the whole
`--timeout` (default 600 s, 60–3600) plus 180 s of start-up, once. Modal
restarts a preempted function whatever `retries` says (`nonpreemptible` isn't
offered for GPU functions). But with `max_containers=1` the restart replaces
the container, and the client deadline cancels the call at timeout + 180 s
either way. CPU and memory are passed
as (request, limit) pairs, so the container can't use more. Rates come from
`workspace.billing.rates()` and never fall below the published ones
(L4 $0.80/h), so a bad rates table can only make the estimate larger. Any
GPU other than L4, A10G or L40S needs `--allow-gpu`.

The app is ephemeral (`app.run()`), with one single-use container, no
retries, no network (`block_network`), no access to other Modal resources
(`restrict_modal_access`) and no Modal Secrets. The bundle is mounted and
only read, and the summary reports whether the mount is read-only. The test
process gets no `MODAL_*` variables. There's no deploy, no warm
containers, no schedule and no volume, and after the run the runner checks
that `modal app list` shows its own app stopped.

**Provenance.** CI doesn't pack bundles for fork PRs. The runner accepts
an artifact, with `--run-id` too, only when all of these hold:
- the artifact belongs to the run;
- the run is this repository's `ci.yml`, with head repository = repository;
- its event is `push` to master, `pull_request` or `merge_group`;
- the job that packed the bundle (`Linux tests` on the full tier, `Linux
  build` otherwise) concluded `success`.

A cancelled or red build's bundle is refused. `--bundle` runs a local
tarball you built yourself. `tests/scripts/modal_gpu_guard_test.py` (ctest
`modal_gpu_guard`) covers all of these rules without network access.

## Pitfalls

- **No exceptions:** the engine builds with `-fno-exceptions`, so
  `nlohmann::json::get<T>()` / `.value()` on a wrongly typed field aborts the
  process. Read files and network input through `engine/core/json_fields.hpp`.
  Dump JSON that may contain non-UTF-8 strings with
  `error_handler_t::replace`.
- **libc++ everywhere (Linux):** every vcpkg port with compiled C++ must use
  the `x64-linux-libcxx` triplet (see `triplets/`), or linking fails. macOS
  uses `arm64-osx-14` only to pin the minimum OS (Apple clang defaults to
  libc++); Windows uses MSVC's STL throughout.
- **No floating-point contraction (#101).** `engine_flags` compiles every
  first-party target (libraries, tools, tests, and games through the SDK)
  with `-ffp-contract=off` (`/fp:precise` on MSVC), so `a*b+c` never becomes
  a fused multiply-add: clang fuses by default wherever the target has FMA
  (arm64, x86-64 with `-mfma`), GCC even across statements, and the result
  differs in the last bit. Nav and networked prediction, scatter, splines,
  geometry hashes and the terrain / water / cloud CPU references promise
  the same bits on Linux, Windows and macOS. Their determinism tests (and
  `FpContraction.*`) must pass on all three OSes; a red one on one OS is a
  real divergence, not flakiness. Configure refuses global flags that undo
  it (`-ffast-math`, `-Ofast`, `-ffp-contract=fast|on`, `/fp:fast`,
  `/fp:contract`). Code that wants an FMA writes `std::fma`. Loop and SLP
  vectorisation still apply (checked with `-Rpass=slp-vectorizer`).
- **MSVC builds at `/W4` with no warnings.** Third-party headers must come in
  through SYSTEM include directories (`/external:I`, warning level 0) — use
  `target_include_directories(<t> SYSTEM ...)` for any non-imported
  third-party path (e.g. stb).
- **Main-thread ECS:** systems, editor actions and remote-control handlers all
  mutate the registry on the main thread; do not add threads that touch it.
