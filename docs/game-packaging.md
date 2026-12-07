# Game packaging

How a game made with quat-3d (scenes, Lua scripts, assets) becomes something
a player double-clicks on Linux, Windows or macOS (ROADMAP P4, with the
editor's Build & Export dialog from E7).

```
games/coin-collector/          quat-pack            coin-collector-<version>-linux-x64.tar.gz
  game.json          ───────►  validate      ───►     coin-collector-<version>-linux-x64/
  assets/scenes/...            collect                  coin-collector      (the player)
  assets/scripts/...           cook                     lib/                (libc++)
  assets/icons/...             manifest                 game.json, manifest.json
                               lay out + archive        assets/  (only what the game uses)
                               smoke test               cooked/shaders/
```

## The game project

A game is a directory with a `game.json` at its root. Everything the game
ships lives under that directory, in the same layout as the engine's own data
root, so the runtime treats both alike:

```
games/coin-collector/
  game.json
  assets/scenes/coin_collector.json     start scene (and any others)
  assets/scripts/coin_collector/*.lua   Lua scripts (G7), relative to assets/scripts/
  assets/icons/coin-collector.png       window / app icon (PNG)
  assets/meshes, textures, audio ...    whatever the scenes reference
```

`game.json` (format 1 or 2) is strictly validated: unknown keys, wrong types, bad
paths and a format newer than the engine reads are errors that name the
field. Read through `engine/core/json_fields.hpp`
(`engine::project::load_game_project`).

| Field | Required | Meaning |
|---|---|---|
| `format` | yes | Project format version: `1`, or `2` for the keys marked *(2)*. A newer value asks for a newer engine. |
| `name` | yes | Display name: window title default, macOS bundle name. |
| `id` | yes | Reverse-DNS identifier (`dev.quat3d.coin-collector`): macOS `CFBundleIdentifier`; its last segment, lower-cased, names the executable and the package. |
| `version` | yes | `MAJOR.MINOR.PATCH` with an optional `-prerelease` (`0.1.0`, `1.2.0-rc.1`). |
| `start_scene` | yes | Project-relative scene file the player loads at boot. |
| `window` | no | `{title, width, height, fullscreen}`; defaults: the name, 1280×720, windowed. |
| `icon` | no | Project-relative `.png`: window icon everywhere, `.icns` in the macOS bundle. |
| `content` | no | Project-relative files or directories always shipped whole (see below). |
| `debug_free_camera` | no | `false` (default): the game owns its camera — the engine's free-fly camera never moves or writes a camera the scene authors, and arrows / WASD reach only the game's input actions. `true`: the free-fly camera renders the view instead (the game's camera keeps running, untouched). For development; `QUAT_FREE_CAMERA=1` does the same without editing the file, and shipping packages ignore both. |
| `modules` *(2)* | no | Native game modules the game needs ([`game-modules.md`](game-modules.md)); a player built without one of them refuses the game. Such a game ships with its own player (`quat-pack --player <game>`), not `quat-player`. |
| `mcp` *(2)* | no | Project-relative folder of game MCP tools and skills (G17.2). |
| `engine` *(2)* | no | Engine versions the game was built for, e.g. `">=0.1,<0.5"`; another engine refuses to load it with "this game needs engine …". |

Every path is project-relative with `/` separators, may not be absolute or
contain `..`, and is confined to the project root again on disk (symlinks
included).

## Runtime player vs editor build

One build tree produces all three executables from the same engine libraries
and the same application layer (`src/app/`):

| | `game` (editor build) | `quat-player` | `quat-player-shipping` |
|---|---|---|---|
| Editor UI (ImGui, `ENGINE_EDITOR`) | yes | no | no |
| Starts in | the editor, a demo scene | `game.json`'s start scene, playing | the same |
| Shader hot reload | on | off | off |
| Remote control / MCP | `QUAT_REMOTE=<port>` | `QUAT_REMOTE`, unless the policy below says shipping | compiled out (`QUAT_SHIPPING`): no endpoint, no remote screenshots, not linked against `engine_remote` |
| Finds its data | source tree, or next to the executable | next to the executable (`game.json` there), or `QUAT_GAME=<project dir>` | next to the executable only (`QUAT_GAME` ignored) |
| Packaged by | — | `quat-pack --config development` | `quat-pack --config shipping` (the default) |

Shipping is a property of the binary: a shipping package contains
`quat-player-shipping`, which has no remote-control code at all (the
`quat_player_shipping_has_no_remote` test checks its symbol table).
`quat-player` itself fails closed too: a data root holding `game.json` is a
package, and only its `manifest.json` saying `development` allows remote
control — a missing or invalid manifest means shipping — and `QUAT_GAME` can
lower that policy but never raise it.

`ENGINE_EDITOR` is defined per target, not for the whole build: the editor
build still compiles `quat-player` without it. The player's entry point
(`src/player/main.cpp`) stays thin; `GameBoot` (`src/app/game_boot.hpp`)
finds and validates the project and turns it into the application config
(window, icon, start scene, remote policy). The working directory is set to
the project root, so project-relative paths in scene files resolve the same
in the editor, a development run and a package. Engine-owned data (shader
sources, editor fonts) keeps coming from the engine's data root. On Windows
the player is a GUI-subsystem program: double-clicking it opens no console
(redirect its output to read the log).

## What `quat-pack` produces

```
quat-pack <project dir | game.json> --player <quat-player> --out <dir>
          [--config shipping|development] [--build-id <id>] [--cook auto|off]
          [--quat-cook <exe>] [--shaders <dir>] [--engine-root <dir>]
          [--terrain-sets auto|off] [--stage-only] [--smoke-test]
```

`quat-pack` (C++, `tools/quat-pack`) does the engine-aware half: it
validates the project, collects the game's files through the engine's own
loaders, cooks them, stages the data root and writes the manifest. It then
hands the staged data and the player to `scripts/package-release.sh` — the
release packaging from P6 — for the per-OS layout and archive, and
optionally to `scripts/smoke-test-package.sh`. The layout half stays a shell
script because it is a sequence of platform tools (`ldd`/`patchelf`,
`dumpbin`/`7z`, `install_name_tool`/`codesign`/`ditto`) that CI already
exercises for the engine's own releases; one script lays out both, so the
game packages inherit every fix to it. On Windows it runs under Git Bash.

| Target | Package |
|---|---|
| `linux-x64` | `<slug>-<version>-linux-x64/` + `.tar.gz`: the player (RUNPATH `$ORIGIN/lib`), `lib/` libc++ runtime, data |
| `windows-x64` | `<slug>-<version>-windows-x64/` + `.zip`: `<slug>.exe`, vcpkg + MSVC runtime DLLs, data |
| `macos-arm64` | `<slug>-<version>-macos-arm64/<Name>.app` + `.zip`: Vulkan loader + MoltenVK in `Frameworks/`, data in `Resources/`, `Info.plist` from `game.json` (name, id, version, icon), ad-hoc signed |

Packages are built for the host OS: each needs that OS's player binary and
its tools. CI builds all three.

### Licences

A game package bundles the engine and its third-party libraries, so it
ships their licences: `LICENSE` (quat-3d, MIT) and `THIRD_PARTY_NOTICES.md`
next to the player (on macOS next to the `.app` and inside it, in
`Contents/Resources`). The notices are the engine build's, not regenerated
per game: the summary plus the licence text of every vcpkg port,
FetchContent package, font and bundled runtime, without quat-mcp's Rust
crates, which games do not ship. They are not part of `manifest.json`.

`scripts/package-release.sh` (`find_game_notices`) takes them from, in
order, the first that holds the licence texts (a `## Licence texts`
section):

1. `--notices <file>`, else `QUAT_THIRD_PARTY_NOTICES=<file>` (exactly that
   file; anything else is an error);
2. `<player dir>/THIRD_PARTY_NOTICES.md`, next to the player binaries. The
   engine's own packaging writes it there for its build directory, as the
   release workflow does before packaging the sample game;
3. `<engine root>/THIRD_PARTY_NOTICES.md`, the engine root `quat-pack` gets
   (`--engine-root` / `QUAT_ENGINE_ROOT`): an engine install. In a source
   checkout that file is the summary only and is skipped.

`LICENSE` is `<engine root>/LICENSE`. Without both, packaging fails with the
paths it tried and the command that generates the notices for a build:

```sh
scripts/third-party-notices.sh --no-rust --runtimes <build>/quat-player <build> <build>/THIRD_PARTY_NOTICES.md
```

Output is deterministic: files are staged and listed in sorted order, the
manifest has no timestamps, and archives are written with fixed ordering,
owners and modification times (`SOURCE_DATE_EPOCH`, default 2000-01-01).
Packaging the same inputs twice gives byte-identical data and Linux archives.

## Which files ship, and cooking

Only what the game uses, found by following references rather than by
globbing the project:

- **Scenes**: the start scene, plus every scene file under a `content` root.
  Each is decoded with the scene codec (`engine::scene::scene_references`),
  which reports the glTF models (`mesh`, `instanced_mesh`), audio clips
  (`audio_source`) and scripts (`script`) it names. A reference by GUID
  (`{"guid": ..., "path": ...}`, scene format 3) is followed through the
  project's asset database, so a stale path hint ships the file where it is
  now.
- **Asset identity**: `.meta` files are never shipped. The staged data root
  carries `assets.index` instead (GUID, path, kind and a hash of the import
  settings of every shipped asset that has a `.meta`; sorted, with a trailing
  XXH64, parsed defensively), and the player builds its asset database from it
  without scanning. A project without any `.meta` ships no index and keeps
  path identity.
- **Models**: a `.gltf`'s external buffers and images (`uri`s) come along.
- **Scripts**: Lua sources are scanned for `require("mod.name")` and for
  string literals naming a script (`"coin_collector/coin.lua"`) or a project
  file (`"assets/meshes/crate.glb"`), so a script that spawns another
  scripted entity pulls it in.
- **`content` roots**: shipped whole — for files only a running script finds
  (computed names).
- **Every other path `game.json` names**: the icon, and format 2's `mcp`
  folder, shipped whole. The packager and the player's boot check read the
  same list (`engine::project::project_paths`), so a path the player requires
  is always in the package (#261).
- **The engine's cooked shaders** (`.spv` + reflection `.json`).
- **The engine's runtime data** (#260): the files the engine loads from
  `assets/` whatever the game is — the bright star catalogue
  (`assets/sky/bright_stars.qsc`) with its licence record
  (`assets/sky/README.md`), the thunder clip and the default window icon.
  The `runtime_data_coverage` test fails when the player's code loads an
  engine asset that is not on the list. The one list is
  `cmake/Quat3dRuntimeData.cmake`; `quat-pack` stages them from its engine
  root (the source tree, or the SDK's `share/quat3d`) and records them as
  `engine_data` in the manifest. A game file at the same path wins. The
  smoke test requires the log line `[info] star field:`. The default window
  icon (`assets/branding/png/quat-3d-256.png`) is in the list too, for games
  that name no `icon`.

**Terrain texture sets** (#187, #295) ship with the scenes that use them.
`quat-pack` reads every terrain's material, including the preset a terrain
without a `material` field gets, and stages each texture set it names as
`terrain_set` files:

- A **built-in set** (`grass`, `rock`, ...) ships as
  `assets/terrain/sets/<set>/{albedo,normal,packed}.ktx2` and its
  `LICENSE.md`. It comes from the game's own copy at that path if it has
  one, else from the engine root: the source tree after
  `python3 scripts/fetch-polyhaven.py assets/terrain/layers.json --cook-with
  <quat-cook>`, or the SDK's `share/quat3d`, which carries them.
- A **project set** (a folder such as `assets/imported/ambientcg/rock023`)
  ships its cooked maps, plus its `LICENSE.md` and `provenance.json` when
  present. The source images do not ship. When `quat-cook` is available and
  the folder's cook is missing or stale, the set is cooked into the package.
  Without `quat-cook`, the folder's own cooked files are copied.

A set that cannot be staged fails the build and names the scene and entity
that use it. Examples: a missing project folder, an uncooked set with no
`quat-cook`, or a built-in set with no cooked copy or `LICENSE.md`.
`--terrain-sets off` builds anyway, and those layers then draw their
untextured fallback colour. Sets that only a Lua script names at runtime are
not found: put them in a `content` root.

Not shipped: shader sources, editor fonts, hidden files, anything outside the
project. A reference that leaves the project, or a referenced file that does
not exist, fails the build with the scene and entity that named it. Scenes
saved with absolute paths inside the project (models spawned over MCP) are
rewritten to project-relative paths in the package.

When `quat-cook` (R17) is available, every glTF is cooked on the way in —
KTX2/Basis textures, meshoptimizer-compressed, quantised meshes — and the
manifest marks it cooked. Without it (or with `--cook off`) models are copied
as authored.

**Bought assets (#338).** An `asset_import` under a declared commercial
licence has `"redistributable": false` in its `provenance.json`
(`engine/pack/import_licence.hpp` reads it; a file it cannot parse counts as
restricted). Such a folder contributes only runtime formats to a package,
even through a `content` root. Its source files are withheld, with one
warning per import: FBX, the pack's TGA / PSD textures, `provenance.json`,
`LICENSE.md` and readmes. Its models ship only as `quat-cook`'s output, so
staging without `quat-cook` fails and names the model. Textures and audio
that the game uses directly (a PNG on a UI element, a WAV a script plays)
ship byte for byte in that runtime format, inside the package, as store
licences allow for assets incorporated in a game: those files are the pack's
own files, so a package is still not a place to redistribute the pack from.
See [asset-import.md](asset-import.md).

`manifest.json` at the data root lists every shipped data file with its
size, SHA-256 and kind, plus the game's id/name/version, the package config,
the target and the build id.

## Versioning

- The **game version** comes from `game.json` and names the package
  (`coin-collector-<version>-linux-x64`). The bundled sample game tracks the
  engine version: the release bump sets it (docs/RELEASING.md), and
  `version_consistency` fails when it does not match. macOS gets it as
  `CFBundleShortVersionString`, and its numeric core as `CFBundleVersion`.
- `--build-id` (CI passes the commit) is recorded in the manifest and
  appended to the package name (`coin-collector-<version>-dev.abc1234-linux-x64`).
- `game.json` and `manifest.json` carry a **format** number. The engine
  rejects a newer format with an error that says so, instead of misreading
  it.

## How CI and MCP trigger it

- **CI**: the release workflow's `game` job builds coin-collector's own
  players (`coin-collector` and the `coin-collector-shipping` that
  `--config shipping`, the default, packages; G17.1 `quat_add_game`) and
  `quat-pack`, packages `games/coin-collector` on Linux, Windows and macOS,
  smoke-tests each package (unpacked under a non-ASCII path, launched
  headless for 30 frames, start scene loaded, screenshot written) and uploads
  it as a workflow artifact — a playable test build per OS.
- **Editor**: File → Build & Export… (Ctrl+B) picks the target (the host
  OS), the output folder and the config, runs `quat-pack` in the background
  with progress and its log, and raises a toast with "Show in folder" when
  done (a failed build's toast reopens the log).
- **MCP**: `project.info` describes the open game project; `project.build
  {target?, output?, config?}` starts the same background job and
  `project.build_status` reports its state, progress, log tail and archive
  path (quat-mcp tools `project_info`, `project_build`,
  `project_build_status`).

## Signing (P7)

Packages are not signed for distribution yet. The macOS bundle is ad-hoc
signed (Apple Silicon refuses unsigned code), so a downloaded copy needs
"Open Anyway" once; the Windows build may meet SmartScreen. P7 adds
Developer ID signing + notarization of the `.app` and Authenticode signing of
the `.exe`, with the credentials as CI secrets. The hand-off point is the
layout step: the bundle is complete and its contents final before
`codesign --sign -`, so P7 replaces that identity (and adds `notarytool` +
`stapler`) without touching `quat-pack`.

## Not yet

- Packaging for another OS than the host's (each OS needs its own player
  build and tools).
- An `.exe` icon resource on Windows (the window icon is set at runtime).
- Packaging from a downloaded editor release (it would need to ship
  `quat-player`, `quat-pack` and the layout scripts).
