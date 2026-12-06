# Changelog

Each release's notes are in [`docs/releases/`](docs/releases/), newest first.
They are also the text of the matching
[GitHub Release](https://github.com/quat3d/quat-3d/releases), where the
downloads are. [`docs/RELEASING.md`](docs/RELEASING.md) covers how releases
are cut.

| Version | Notes | Summary |
|---|---|---|
| v0.4.0 | [`docs/releases/v0.4.0.md`](docs/releases/v0.4.0.md) | Lighting and the world: DDGI diffuse global illumination (also for transparents, the ocean, rain, fog and particles) with an auto probe spacing, an FFT ocean with floating hulls, wake foam and wave-relative hydrodynamics, deferred and clustered decals, wind-bent foliage and GPU biome placement, parallax occlusion mapping, glTF animation and morph targets, a follow camera, RTS building blocks (a deterministic sim core, replays, baked maps), a much larger MCP (pick, query, snapshot and diff, atomic batches, Lua debugging, crash reports, frame recording), and confined file access with network hardening; breaking changes for SDK users and for scene paths, remote clients and scripts (see below) |
| v0.3.0 | [`docs/releases/v0.3.0.md`](docs/releases/v0.3.0.md) | Vistas and weather: volumetric clouds v2, froxel fog and aerial perspective at range, rain / snow / sleet with lightning, layered terrain materials and foliage hashed alpha, vista terrain synthesis and CDLOD terrain to the horizon, dusk exposure compensation, world clock / Sun / season SDK views, packaging fixes (format-2 games, engine runtime data, version checks), a persisted pipeline cache, bounded glTF accessors, and SDK component codecs that need copy hooks (breaking) |
| v0.2.0 | [`docs/releases/v0.2.0.md`](docs/releases/v0.2.0.md) | Night sky and photometric lights (breaking), seasons and climate, splines and curve networks, a geometry kernel, native game modules, GPU instance culling, grass v2, HiDPI rendering, MCP 2026-07-28 with annotations, structured output, confirmations and subscriptions, and fixes for the macOS and Windows player crashes |
| v0.1.0 | [`docs/releases/v0.1.0.md`](docs/releases/v0.1.0.md) | First release: engine, editor, MCP server with workflow skills and a Claude Code plugin, Lua scripting, weather and a real-time sky clock, SSR and HDRI lighting, a cinematic camera, physics control over MCP, profiling, input action maps and a strategy camera rig, game packaging, the engine SDK (`find_package(quat3d)`), Linux / Windows / macOS builds with quat-mcp bundled, and the Coin Collector sample game |

## Breaking changes

### v0.4.0

SDK (C++):

| Was | Now | Migration |
|---|---|---|
| `find_package(quat3d 0.3 CONFIG REQUIRED)` | A 0.3 request refuses this SDK (SameMinorVersion under 0.x) | Request 0.4, and widen the game's `game.json` `"engine"` range to include 0.4 |
| `scene::load_scene(…, assets, render_settings*, environment*)` | `load_scene(…, assets, const SceneLoadOptions&)` with a required `project_root`; relative glTF paths resolve against it (#366 #432) | `SceneLoadOptions{.project_root = …, .render_settings = …, .environment = …}` |
| `core::log_message` returned `void` | Returns the line's sequence number and takes an optional entity id (#397) | Source-compatible unless bound to a `void` function pointer |
| `RpcServerConfig` accepted any values | `listen()` validates it: a real token, non-zero limits, a positive `auth_timeout` (#429 #475) | Fix the config |
| `NetServer::listen` / `NetSession::host` returned a generic error; port 0 accepted | Typed `ListenError{kind, message}`; port 0 refused (#539) | Match on `kind` |

Scene files, remote, MCP and Lua:

| Was | Now | Migration |
|---|---|---|
| A scene's `mesh.gltf` / `model_node.gltf` (and a glTF's buffer and image URIs) could name any path | Confined to the project root; a refused reference loads the entity without it, with a warning (#366 #432 #476) | Move assets into the project |
| One `Animator` per skinned primitive | One on the model root, plus a read-only `model_node` component; Lua `scene.spawn_model`'s root carries the `animator` (#315) | Edit the root's animator |
| A skin's root transform included the mesh node's transform; CUBICSPLINE sampled linearly | glTF 3.7.3 root transform; Hermite spline sampling (#315) | Rigs look different (correct) |
| `project.build` with no game open failed | Takes `project` when none is open (#375) | Pass `project` |
| `scene.update {transform}` during Play was undone by the next physics step | Moves the entity's rigid bodies and controllers too (#505) | None |
| Paths for `asset.read_text` / `write_text`, `input.define`, `project.set`, `script.*`, `scene.save` / `scene.load` opened by name | Race-free confined opens; `asset.read_text` / `write_text` confined to `assets/data`; symlinks that leave their boundary refused (#432 #476 #532 #583) | Copy symlinked files into the project |
| An unauthenticated RPC connection could idle | Closed after 5 s without `session.hello`; 4 KiB input cap until then (#429) | Custom clients send `session.hello` at once |
| `render.screenshot` showed no debug overlays | Takes `overlays`; omitted, it shows the current toggles (the editor defaults to colliders, navmesh and routes) (#492 #530) | `overlays: []` for a clean capture |

Behaviour changes:

| Was | Now | Migration |
|---|---|---|
| `gi.probe_spacing_m` defaulted to 1.5 m | `0` = auto, 0.75 to 1.5 m from the room's free height (#622) | Set a spacing to keep it fixed |
| Transparent surfaces took the sun unshadowed | They sample the sun's cascaded shadows (#569) | Panes under a roof read darker |
| Foliage did not move | Foliage materials bend in the weather's wind; grass uses the two-sided foliage model (#455) | None |
| Rain left no standing water | Puddles gather in hollows and grass gives way (#292) | None |
| Clouds as in v0.3.0 | A look pass changes every cloudy scene (#316) | Retune `clouds.*` if needed |
| Dusk exposure read the default atmosphere | Reads the live atmosphere (#274) | A tuned medium exposes dusk differently |
| A bounded capture fired on frame count | It waits for terrain, vista, textures and flipbooks, up to 120 s (#419 #600 #613) | `QUAT_SETTLE_TIMEOUT_S=0` turns it off |
| No crash handler by default | Installed, writing reports to `<project>/logs/crashes/` (#382) | `QUAT_NO_CRASH_HANDLER=1` |
| A net host's `auth_timeout` was 5 s with no admission limits | 30 s; 4 connections per address, retry backoff, a pending cap; IPv6 peers refused (#429 #475 #538 #543) | `QUAT_NET_*` limits |
| Shader slots could be pinned and `.spv` loaded truncated | Bindings come from reflection; every `.spv` is validated at cook and load (#439 #632) | A shader that pins `[[vk::binding]]` fails its test |

### v0.3.0

SDK (C++) and the macOS app:

| Was | Now | Migration |
|---|---|---|
| The SDK's CMake package found by a 0.2 version request | `quat3dConfigVersion.cmake` uses SameMinorVersion under 0.x, so it accepts only 0.3 requests | Change the version in your `find_package(quat3d …)` call to 0.3 |
| `component_registry().add(codec)` accepted a codec with only `encode`, `decode`, `has` and `remove` | `ComponentRegistry::add` refuses a codec without the `snapshot` and `duplicate` copy hooks that Play/Stop and Duplicate use (#250) | Build it with `scene::typed_codec<T>(codec)` (fills both) or call `scene::add_copy_hooks<T>(codec)`; pass `scene::CopyResets<T>` to clear runtime handles on the copy. `Registrar::component` needs no change (optional `CopyResets<T>` last argument) |
| macOS bundle `Quat3D.app` | `quat-3d.app` (bundle identifier still `dev.quat3d.editor`; #239) | Scripts that launch `Quat3D.app/Contents/MacOS/game` need the new path |

Behaviour changes:

| Was | Now | Migration |
|---|---|---|
| Low-sun scenes exposed like noon | `exposure.dusk_compensation_ev` (default -0.75 EV) applied by the estimated ambient illuminance: in full from the reference sun's sunset (~1 klux) to the end of civil twilight (~6.7 lux), fading to 0 at the start of golden hour (~7.8 klux) and by ~0.87 lux, eased in with the eye adaptation; #211, #214, knees moved by #178 | Sunrise, sunset and dusk read darker than noon. Set `dusk_compensation_ev` to 0 for the v0.2.0 look; daylight and night are unchanged |
| 2.5D cloud layer | Clouds v2 in the sky, cloud shadows and the IBL probe; `clouds` keys kept, plus `type`, `cirrus_coverage`, `cirrus_altitude_km`, `cirrus_opacity`, `march_steps`; `clouds.detail` default 0.5 (was 0.4); #145 | Existing scenes load but their clouds look different. Retune `clouds.*` if needed |
| Sky, aerial perspective and fog seen from a fixed 200 m | Seen from world y + `atmosphere.world_origin_altitude_m` (default 200 m); #178 | A camera at y = 0 is unchanged. Elevated cameras see the horizon dip and haze from their own height; set `world_origin_altitude_m` to place world y = 0 elsewhere |
| Terrain drawn with per-tile chunks | CDLOD terrain that needs `shaderSampledImageArrayNonUniformIndexing` (NVIDIA, AMD, Intel, Mesa and MoltenVK have it); #183 | Without the feature no terrain is drawn; a fallback is ROADMAP R27.2.5 |
| No pipeline cache on disk | The Vulkan pipeline cache is saved per GPU and driver in the user cache directory; #245 | `QUAT_PIPELINE_CACHE=0` turns it off; `QUAT_PIPELINE_CACHE_DIR` (absolute) moves it |
| Linux window class set by SDL's default | The Wayland app_id and X11 WM_CLASS are `quat-3d`, or the game's `game.json` id in a game; #239 | Window-manager rules that matched the old class need the new one |

### v0.2.0

Lights and emitters are in photometric units (R22.2.1, #166), converted with
the same constant as the sun and sky (one HDR unit = 16 000 cd/m², or lux).

| Was | Now | Migration |
|---|---|---|
| `point_light.intensity` (unitless) | `point_light.lumens`, luminous power | Real lamps: ~800 lm for a 60 W-equivalent bulb, ~1600 lm for 100 W. The old value `i` looked like `i * 16000 * 4 pi` lm (`14` was ~2.8 Mlm, a stadium floodlight) |
| `primitive.emissive`, `instanced_mesh.emissive` and the material field `emissive` (HDR units) | `emissive_nits`, linear `[r, g, b]` in cd/m² | Multiply the old value by 16 000 to keep the look; ~100 cd/m² is a lit sign, ~1000 a lamp shade |
| Lua `light.intensity` | `light.lumens` | As `point_light` |
| Render settings `exposure.min_exposure` / `max_exposure` (exposure multipliers); C++ `ExposureSettings::min_exposure` / `max_exposure` | `exposure.min_ev100` / `max_ev100`, the auto-exposure range in EV100 (defaults -14 and 20) | Old keys in scene files and `render_settings_set` fail with a message naming the replacement (the old multipliers have no EV100 equivalent). C++ code that sets the removed members no longer compiles: set the EV100 range instead (`min_exposure` bounded the brightest scene, so it maps to `max_ev100`) |
| `bloom.threshold` compared with absolute HDR luminance | compared with the pre-exposed image (1 = display white at the current exposure) | Values near the default 1 keep working at any exposure. Values tuned for a bright daylight scene may need lowering |
| Sky-view LUT texels were plain radiance | texels hold `rgb * 2^-e` with the exponent `e` in alpha, so night skies keep their precision; Slang `sample_skyview()` returns the decoded `float3` | Shaders that call `sample_skyview()` are unaffected. Shaders that sample the LUT texture directly must decode with `decode_skyview()` (`lib/atmosphere.slang`); IBL maps decode with `decode_ibl()` (`lib/hdr.slang`) |

Scene files, MCP calls and scripts that still use `intensity` on a point light
or `emissive` on a primitive or material fail with a message naming the
replacement. glTF emission is unitless and keeps its look (1.0 reads as
16 000 cd/m²). `dir_light.intensity` keeps its value and is now documented
in HDR units: 1 = 16 000 lux, and the default 3 is about 48 klux.

SDK consumers: `find_package(quat3d 0.1)` no longer finds this SDK,
because `quat3dConfigVersion.cmake` uses SameMinorVersion under 0.x. Request
`find_package(quat3d 0.2 CONFIG REQUIRED)`.

Shaders and the Slang compiler (#141): the minimum Slang is 2025.12.

| Was | Now |
|---|---|
| `SV_VertexID` in a vertex shader | `vertex_index()` from `lib/instancing.slang` (Slang 2025.12 lowers `SV_VertexID` to `VertexIndex - BaseVertex`, which needs `shaderDrawParameters`) |
| `SV_InstanceID` | `instance_index()`, as before |
| `slangc material.slang driver.slang-module -I lib` | every `-I` before a `.slang-module` input |

MCP (#133): `scene_clear`, `scene_load`, `script_delete` and `shader_delete`
ask for confirmation on every client (a form, or a tool error that the model
answers by calling again with `confirm: true`). Every tool declares all four
annotation hints, so tools that were shown as destructive and open-world
by default now report their real behaviour. `quat-mcp` targets MCP
2026-07-28; 2025-11-25 clients still connect.

Behaviour changes: the upscaler default is `auto` (#149); with an HDRI sun,
every `environment.set` sun field is refused and `environment.get` reports
`sun.source` (#139); `QUAT_GAME_CAMERA=0` now turns it off (#143); a game's
camera is no longer driven by the free camera, and `camera.set` / `camera.frame`
fail with `unavailable` while the game owns the view (#180).

### v0.1.0

The quat-mcp MCP prompts were renamed to match the workflow skills (#83). The
arguments are unchanged. This matters only to anyone who used quat-mcp from
the repository before #83.

| Old prompt | New prompt |
|---|---|
| `build_world` | `build-level` |
| `tune_look` | `tune-look` |
| `write_material_shader` | `author-material-shader` |
| `write_game_script` | `write-gameplay-script` |
| `design_behavior` | `design-npc-behaviour` |
| `inspect_scene` | `inspect-scene` |
| `debug_session` | `debug-session` |

`debug-physics-glitch`, `playtest`, `set-weather` and
`find-performance-problem` are new.
