# Changelog

Each release's notes are in [`docs/releases/`](docs/releases/), newest first.
They are also the text of the matching
[GitHub Release](https://github.com/quat3d/quat-3d/releases), where the
downloads are. [`docs/RELEASING.md`](docs/RELEASING.md) covers how releases
are cut.

| Version | Notes | Summary |
|---|---|---|
| v0.2.0 | [`docs/releases/v0.2.0.md`](docs/releases/v0.2.0.md) | Night sky and photometric lights (breaking), seasons and climate, splines and curve networks, a geometry kernel, native game modules, GPU instance culling, grass v2, HiDPI rendering, MCP 2026-07-28 with annotations, structured output, confirmations and subscriptions, and fixes for the macOS and Windows player crashes |
| v0.1.0 | [`docs/releases/v0.1.0.md`](docs/releases/v0.1.0.md) | First release: engine, editor, MCP server with workflow skills and a Claude Code plugin, Lua scripting, weather and a real-time sky clock, SSR and HDRI lighting, a cinematic camera, physics control over MCP, profiling, input action maps and a strategy camera rig, game packaging, the engine SDK (`find_package(quat3d)`), Linux / Windows / macOS builds with quat-mcp bundled, and the Coin Collector sample game |

## Breaking changes

### v0.2.0

Lights and emitters are in photometric units (R22.2.1, #166), converted with
the same constant as the sun and sky (one HDR unit = 16 000 cd/m², or lux).

| Was | Now | Migration |
|---|---|---|
| `point_light.intensity` (unitless) | `point_light.lumens`, luminous power | Real lamps: ~800 lm for a 60 W-equivalent bulb, ~1600 lm for 100 W. The old value `i` looked like `i * 16000 * 4 pi` lm (`14` was ~2.8 Mlm, a stadium floodlight) |
| `primitive.emissive`, `instanced_mesh.emissive` and the material field `emissive` (HDR units) | `emissive_nits`, linear `[r, g, b]` in cd/m² | Multiply the old value by 16 000 to keep the look; ~100 cd/m² is a lit sign, ~1000 a lamp shade |
| Lua `light.intensity` | `light.lumens` | As `point_light` |
| Render settings `exposure.min_exposure` / `max_exposure` (exposure multipliers); C++ `ExposureSettings::min_exposure` / `max_exposure` | `exposure.min_ev100` / `max_ev100`, the auto-exposure range in EV100 (defaults -14 and 20) | Old keys in scene files and `render_settings_set` fail with a message naming the replacement (the old multipliers have no EV100 equivalent). C++ code that sets the removed members no longer compiles: set the EV100 range instead (`min_exposure` bounded the brightest scene, so it maps to `max_ev100`) |
| Low-sun scenes exposed like noon | `exposure.dusk_compensation_ev` (default -0.75 EV) applied by the estimated ambient illuminance: in full from the reference sun's sunset (~1 klux) to the end of civil twilight (~5 lux), fading to 0 at the start of golden hour (~7.8 klux) and by ~0.5 lux, eased in with the eye adaptation; #211 | Sunrise, sunset and dusk read darker than noon. Set `dusk_compensation_ev` to 0 for the R22.2.1 look; daylight and night are unchanged |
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
