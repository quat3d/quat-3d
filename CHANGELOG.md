# Changelog

Each release's notes are in [`docs/releases/`](docs/releases/), newest first.
They are also the text of the matching
[GitHub Release](https://github.com/tomerab1/quat-3d/releases), where the
downloads are. [`docs/RELEASING.md`](docs/RELEASING.md) covers how releases
are cut.

| Version | Notes | Summary |
|---|---|---|
| v0.1.0 | [`docs/releases/v0.1.0.md`](docs/releases/v0.1.0.md) | First release: engine, editor, MCP server with workflow skills and a Claude Code plugin, Lua scripting, weather and a real-time sky clock, SSR and HDRI lighting, a cinematic camera, physics control over MCP, profiling, input action maps and a strategy camera rig, game packaging, the engine SDK (`find_package(quat3d)`), Linux / Windows / macOS builds with quat-mcp bundled, and the Coin Collector sample game |

## Breaking changes

### Unreleased

Lights and emitters are in photometric units (R22.2.1, #166), converted with
the same constant as the sun and sky (one HDR unit = 16 000 cd/m², or lux).

| Was | Now | Migration |
|---|---|---|
| `point_light.intensity` (unitless) | `point_light.lumens`, luminous power | Real lamps: ~800 lm for a 60 W-equivalent bulb, ~1600 lm for 100 W. The old value `i` looked like `i * 16000 * 4 pi` lm (`14` was ~2.8 Mlm, a stadium floodlight) |
| `primitive.emissive`, `instanced_mesh.emissive` and the material field `emissive` (HDR units) | `emissive_nits`, linear `[r, g, b]` in cd/m² | Multiply the old value by 16 000 to keep the look; ~100 cd/m² is a lit sign, ~1000 a lamp shade |
| Lua `light.intensity` | `light.lumens` | As `point_light` |

Scene files, MCP calls and scripts that still use `intensity` on a point light
or `emissive` on a primitive or material fail with a message naming the
replacement. glTF emission is unitless and keeps its look (1.0 reads as
16 000 cd/m²). `dir_light.intensity` is unchanged.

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
