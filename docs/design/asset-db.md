# Project + asset database (E2) — design

Status: **accepted** (design 2026-12-05; the owner answered §12 on 2026-12-06). Scope of record:
ROADMAP **E2** (stable asset GUIDs instead of paths, import settings, the
project file), the base of **E3** (prefabs) and the asset half of **E1**
(undo). Nothing here is built yet. Where this doc and the ROADMAP disagree,
the ROADMAP wins until the owner accepts a change.

## 1. Goal

Today an asset is its path. Rename or move a file and every scene, script and
setting that names it breaks silently; `AssetId` (an xxHash64 of the path)
changes with it; import options are command-line flags nobody records. E2 makes
an asset an **identity that survives rename and move**, with **per-asset
import settings** that live next to the file, and one **project description**.
E3 prefabs reference assets and other prefabs, so references are GUID-based
from the start.

**Non-goals:** a binary "library" of imported data that replaces the files
(the source files stay the source of truth, as for games in git); remote asset
stores (the MCP `asset_import` tool stays what it is); per-platform import
variants (later, §4.4 leaves room); thumbnails (E6).

## 2. What exists today

| Area | Today | Where |
|---|---|---|
| Project file | `game.json` (format 1 or 2): name, reverse-DNS id, version, `engine` range, start scene, window, icon, `content` roots, native `modules`, `mcp`. Read by the player, `quat-pack`, the export dialog and `project.*` remote methods; strict, confined. | `engine/project/game_project.hpp`, `docs/game-packaging.md` |
| Identity | `AssetId` = xxHash64 of the canonical relative path (`canonical_asset_key`). `AssetManager` caches slots by `(type, AssetId)`; sub-assets of a glTF are `path#…` keys; `invalidate(path)` and `refresh_source` (size + mtime) re-read changed files. | `engine/asset/asset_manager.hpp` |
| Kinds | One extension table (`AssetKind`: model, animation, texture, hdri, audio, scene, data, shader, script, lut, font, text) and the roots `assets/`, `sample-assets/`, `scenes/`. | `engine/asset/asset_kind.hpp` |
| References in scenes | Component fields hold project-relative path strings: `mesh.gltf` (+ `node`), `instanced_mesh.gltf`, `audio_source.clip`, `anim_state_machine` clips, `script.path`, decal maps, terrain texture-set folders, `environment.hdri`. The packager's scanner (`scene_references`) decodes them through the codecs. | `src/scene/codec/*.cpp`, `engine/scene/scene_references.hpp` |
| Scripts and remote | Lua and `asset.*` / `scene.*` methods take paths: `scene.spawn_model(path)`, `asset.list`, `asset.list_models`, `asset.spawn_model`, `asset.reload`, `asset.read_text` / `write_text`. MCP `asset_import` records provenance next to imports. | `docs/remote-control.md`, `docs/scripting.md` |
| Import options | `quat-cook` flags (`--simplify`, `--lods`, `--normal-layout`, codecs, …); terrain sets keep a `terrain_set.json` and a `cook-stamp` (settings + input stamps decide staleness). Nothing per asset for models or textures. | `docs/DEVELOPMENT.md` "Cooking assets" |
| Editor browser | Lists, filters, previews, opens and drags files; it cannot rename, move or delete. | `src/editor/asset_browser.cpp` |
| Packaging | `quat-pack` collects only what a game uses by scanning scenes, glTF files and Lua. | `src/pack/dependencies.cpp` |

`game.json` already holds everything a "project file" needs. **E2 adds no
second project file** (§3 D1).

## 3. Decisions

**D1. The project file stays `game.json`.** Its name, version, engine range,
roots and start scene are what the editor, player and packager already read.
E2 adds nothing required to it. An optional `assets` block (format 3) is
reserved for ignore patterns and extra scan roots; it is added only when a
real need shows up (YAGNI). The asset database format has its own version in
each `.meta` (D3), not in `game.json`.

**D2. Sidecar `.meta` files are the authority; a central database is a
rebuildable cache.** Options and why:

- *Per-asset sidecar* (`crate.glb.meta` next to `crate.glb`; Unity's `.meta`,
  Godot's `.import`): travels with the file through git, copies and agents
  that edit files directly (Claude Code, MCP `asset.write_text`); one file per
  asset means merges conflict per asset, never on a shared table (LEARNINGS:
  central lists turn every merge into N conflicts); rename = move two files;
  orphans and duplicates are visible in a file listing.
- *Central database file* (one JSON/SQLite for the project): one merge hot
  spot, easy to desync from the files, invisible to tools that only move
  files.
- *Hybrid (chosen):* sidecars decide; an in-memory index (guid → path, path →
  guid) is built by scanning them, and cached in `<project>/.quat/assetdb.cache`
  (gitignored: path, size, mtime, guid) so a warm start only re-reads changed
  files. Deleting the cache loses nothing.

**D3. GUID: 128 random bits, 32 lowercase hex digits, minted at first sight.**
Random, not a content hash: content changes on every edit and two identical
copies must be two assets. Sub-assets (a glTF's meshes, materials, textures,
skeletons, clips) have no GUID of their own: they are `(file guid, sub key)`,
the sub key being the `#` fragment the loaders already use, stable as long as
the source names are.

**D4. References are `AssetRef = {guid, path hint}`; scenes store both,
resolution prefers the GUID.** Scene JSON writes
`{"guid": "5f0c…", "path": "assets/meshes/crate.glb"}`; the reader also accepts
a bare string (a path, or `"guid:<hex>"`), so hand-written scenes, Lua and
remote requests keep working. Resolution: GUID in the index → its current
path; else the hint, if a file with a `.meta` is there (adopt its GUID,
warn once "stale hint"); else the asset is **missing**: the type's default
asset is used and the diagnostic names the owner (as a failed load does
today). Saving rewrites hints to the current paths, so a rename costs no scene
edit and the diff on the next save is one line per stale hint.

**D5. `AssetId` becomes the hash of `guid` (+ `#sub`).** `AssetManager` keeps
its API; `asset_id_from_path(path)` resolves through the database when one is
attached and falls back to the path hash for files outside it (engine data
shipped without metas, `dynamic/<id>#<version>` generated meshes), so
existing loaders and tests keep working during the migration. Cooked outputs
and caches key on the GUID. The engine's own data root ships committed
`.meta` files with fixed GUIDs, so built-in references are stable across
versions; a project asset at the same path as a built-in one shadows it, and
a GUID collision between roots is a load error naming both files.

**D6. Import settings live in the `.meta`, as overrides of per-kind defaults.**
`import: {}` means defaults; only changed keys are stored, so a default
changing in a later engine is picked up. Each kind owns a schema read through
`core::JsonFields` (unknown keys are errors naming the known ones). Cook
inputs = file bytes + import settings + cook version; the same stamp rule as
the terrain sets' `cook-stamp` decides re-cooking.

**D7. Rename, move and delete go through the database.** Moving a file moves
its `.meta` with it (both or neither, with rollback); because references are
GUIDs nothing else is rewritten. Delete refuses while the asset is referenced
(unless forced) and lists the referrers. A copied file brings a copied
`.meta`: at scan the duplicate GUID is detected and the one **not** at its
cached path (else the later in path order) gets a fresh GUID, deterministically,
with a warning.

**D8. The database is a read-mostly snapshot.** Scans build an immutable index
swapped in atomically (`shared_ptr<const Index>`); loaders on worker threads
read their snapshot without locks (CLAUDE.md: no mutexes on hot paths).
Mutations (mint, move, set_import) run on the main thread and publish a new
snapshot.

**D9. Packaged games carry an index, not `.meta` files.** `quat-pack` writes
`assets.index` (guid → packaged path, kind, import-settings hash) and never
ships `.meta`. The player builds the database from it, with no scan.

**D10. Parity: every operation is a remote method, a quat-mcp tool and a Lua
call** (CLAUDE.md MCP parity), each shipping in the PR that adds the feature.

## 4. Formats

### 4.1 `<file>.meta`

```json
{
  "format": 1,
  "guid": "5f0c3e9a4b7d4c2e8a1d6b93f27e40c1",
  "kind": "model",
  "import": { "simplify": 0.5, "lods": 3 }
}
```

- `format` is the meta format (this doc defines 1; a newer one is refused
  with a message saying so). `kind` is `asset_kind_name`; it must match the
  extension's kind (a mismatch is an error: the file was replaced by another
  type). Unknown keys are errors.
- Size cap 64 KiB; read through `read_confined`, written through
  `write_confined` (temp file + rename).
- Folders that are assets (a terrain texture set) get `<folder>.meta` beside
  them; organisational folders get none.
- Hidden files, `.meta` files and `.quat/` are never assets.

### 4.2 `AssetRef` in scene JSON

`{"guid": "<32 hex>", "path": "<project-relative>"}` (both optional on read,
at least one required). Component fields that name assets today become
`AssetRef` (the `gltf` field of `mesh` and `instanced_mesh` with `node` kept as
is, `audio_source.clip`, animation-state clips, decal maps, `environment.hdri`,
terrain texture sets, `script.path`). A scene's top-level `version` is bumped
(2→3) when migrated; older versions load as before.

### 4.3 `assets.index` (packages)

Sorted records `{guid, path, kind, import_hash}`, JSON with a trailing xxhash64
of the body. Parsed defensively (counts against bytes, order and duplicate
checks), as the `.rtsmap` is.

### 4.4 Import settings by kind (first set; each is added by the stage that
cooks that kind)

| Kind | Settings (defaults in italics) |
|---|---|
| texture | `color_space` (*srgb* / linear / normal), `normal_layout` (*xy* / rgb), `mips` (*true*), `max_size` (*8192*), `codec` (*etc1s* / uastc) |
| model | `scale` (*1*), `up_axis` (*y*), `simplify` (*1*), `lods` (*1*), `lod_ratio`, `blend_to_mask` (*off*), `colliders` (*none* / convex / mesh) |
| hdri | `max_width`, `extract_sun` (*true*) |
| audio | `stream` (*auto*), `loop` (*false*), `gain_db` (*0*) |
| lut, font, script, scene, data, text, shader | none yet (`import` must be empty) |

A later `platform` override (`"import_ios": {…}`) fits beside `import` without
a format change.

**As built (E2.4).** The schemas are `engine/asset_db/import_settings.hpp`
(typed structs read through `JsonFields`; a `.meta` whose `import` breaks its
kind's schema does not parse, like any other broken meta; a glTF with only
animations, kind `animation`, uses the model schema). A writer stores overrides
only (`canonical_import`). The cook stamp is `engine/asset_db/cook_stamp.hpp`:
`cooked/<asset path>` plus `<file>.cook-stamp` holding the cook version, the
source's content hash, the hashes of the buffers and images a `.gltf` names,
the effective settings and any quat-cook flags that are not settings. Today
only models are cooked, so only models have a stamp and a `stale` flag;
texture, HDRI and audio settings are validated, stored and shown, and their
cookers read them when they exist. `colliders` is likewise stored and stamped
but not yet consumed (it chooses what the spawn builds). `asset.set_import
{recook}` runs `quat-cook` as a child process on a worker thread and answers a
job (`asset.cook_job`), the shape of `rts.map.bake{async}`.

## 5. Engine changes

**`engine_asset_db`** (a new library below `engine_asset`'s consumers; no
graphics): `AssetDatabase` with `scan(roots)`, `resolve(AssetRef)`,
`guid_of(path)`, `path_of(guid)`, `mint(path)`, `move(from, to)`,
`set_import(guid, json)`, `references(guid)` (through the generalised scene
reference scanner), `diagnostics()`. Needs one new confined primitive,
`core::rename_confined` (confined read/write/remove exist; rename is missing).

**`AssetManager`**: slots key on the GUID-derived id (D5); `invalidate` and
`refresh_source` take a GUID or a path. A file watcher event (editor builds
already watch assets) updates the index first, then invalidates.

**Cooker (`quat-cook`)**: reads settings from the `.meta` when given a project
file (`--asset <path>`); flags still override, and a flag that overrides
a stored setting is logged. The cook stamp covers the settings. `quat-cook
--check` reports stale cooks.

**Packager (`quat-pack`)**: `dependencies.cpp` follows GUID references through
the database, ships the packaged paths, writes `assets.index`, excludes
`.meta`.

**Scene I/O**: codecs read and write `AssetRef` through one helper
(`asset_ref_field` in `component_json_internal.hpp`), so no codec parses a path
by hand. `scene_references` reports GUID and path.

## 6. Editor

- **Asset browser**: rename, move (drag between folders), delete and duplicate
  call `AssetDatabase`; each is one undoable command when E1 lands (inverse =
  move back / restore the previous `.meta`). Duplicate mints a fresh GUID.
  A "References" tab lists referrers; deleting a referenced asset asks first.
- **Inspector**: an *Import* section for the selected asset (the kind's
  settings, a Reimport button, a stale badge as the RTS map's Simulation section
  does); changes write the `.meta` and enqueue a re-cook off the frame
  (the async job pattern of G21.0b.3).
- **Scenes**: a missing reference shows as a red field with its last path;
  *Relink* picks a replacement and rewrites the reference.

**As built (E2.5).** `AssetDatabase::move / trash / restore / duplicate`
(`asset_ops.cpp`) work file by file through `core::rename_confined` (a folder
move lists its files, creates the target folders, renames each, undoes the
renames on a failure and removes the emptied source folders); delete is a move
into `.quat/trash/<id>/`, which is what makes it undoable, and the trash is
emptied at the next start. `engine/asset_db/asset_commands.hpp` wraps each as a
`core::Command`. A move also records the old path as an alias of the GUID for
the session, so a scene loaded before the move saves a GUID, not a dead path.
The referrer check for delete lives in the scene layer
(`engine/scene/asset_ops_api.hpp`), beside `asset.references`.

## 7. Remote, Lua and MCP surface

| Remote method | Params | Result |
|---|---|---|
| `asset.info` | `{path \| guid}` | `{guid, path, kind, import, referenced_by?}` |
| `asset.resolve` | `{refs: [ref…]}` | per ref `{guid, path, state: ok \| stale_hint \| missing}` |
| `asset.set_import` | `{path \| guid, import}` | `{guid, import, stale}` |
| `asset.move` | `{from, to}` (file or folder) | `{moved: [{guid, from, to}]}` |
| `asset.delete` | `{path \| guid, force?}` | `{deleted}` or the referrers |
| `asset.references` | `{path \| guid}` | `{scenes: [...], scripts: [...]}` |
| `asset.migrate` | `{dry_run? = true}` | what would be minted / rewritten, then the same applied |
| `asset.list` (extended) | as today | rows gain `guid`; `include_meta` adds `import` |

`asset.spawn_model`, `scene.*` path parameters, `audio` and every Lua call
that takes an asset path also accept a GUID. Results always carry both. quat-mcp
gets one tool per method (descriptions in `content/tools/*.md`) and Lua gets
`assets.info / resolve / move / delete / references / set_import`. Mutating
tools are `destroy`-class where they move or delete. Long operations
(`migrate`, `set_import` re-cook) return a job like `rts.map.bake{async}`.

## 8. Migration

`quat-assets migrate [--check]` (also `asset.migrate`): (1) mint `.meta` for
every asset file under the roots, (2) rewrite scene files to `AssetRef`
objects (bumping `version`), (3) leave scripts' string paths alone (a script
that builds a path string at run time cannot be rewritten; the path fallback
keeps it working and `asset.resolve` reports it). Idempotent; `--check` exits
non-zero when anything would change, for CI. A project with no `.meta` files
still runs: the editor mints them on first open (logged), the player and
packager treat a missing meta as "mint in memory, path identity" so old
games keep packaging.

## 9. Staging

| Step | Contents | Size | Risk |
|---|---|---|---|
| **E2.0** | This doc | S | — |
| **E2.1** | `engine_asset_db`: `.meta` format and parse, GUID, scan + index + cache, `mint`, duplicate handling, `core::rename_confined`; `asset.info`, `asset.resolve`, `asset.list` guid; tests incl. malformed metas | M | medium: scan speed on 50k files (target < 1 s warm) |
| **E2.2** | `AssetId` from GUID; manager `invalidate` by GUID; built-in data-root metas; hot-reload through the index | M | medium: every loader's key |
| **E2.3** | `AssetRef` in codecs, scene `version` 3, reference scanner, `quat-pack` index, `asset.migrate` / `quat-assets`, `asset.references` | L | **high**: touches every asset-naming codec; golden scenes |
| **E2.4** | Import settings: per-kind schemas, cooker reads them, cook stamp, `asset.set_import` | M | low |
| **E2.5** | Editor: browser rename / move / delete / duplicate, Import inspector, Relink; `asset.move`, `asset.delete` | M | medium: atomic moves across folders |
| **E3** | Prefabs on `AssetRef` | — | after E2.3 |

Each stage ships its remote methods, quat-mcp tools and Lua calls (D10).

## 10. Tests

GoogleTest, headless. `.meta` parse: truncation, bad GUIDs, unknown keys, a
kind that does not match the extension, an oversize file, a link out of the
root. Index: duplicate GUIDs (deterministic winner), a copied file, a moved
file and folder, a deleted asset with referrers, scan of 50 000 generated
entries (time budget). References: a scene saved, its asset moved, the scene
loaded (resolves by GUID, one stale hint); the same with a missing asset.
Migration: idempotent, `--check` exit code, old scenes still load. Cross-OS:
case-insensitive file systems (two paths differing only in case), `\\` in
paths, and a golden hash of an index built from a fixed tree.

## 11. Risks

- **Meta noise in git** (one extra file per asset). Accepted: it is the
  industry norm; `.meta` files are small and rarely change.
- **Forgotten metas** (an agent or tool adds a file without one). Minted at the
  next scan; the file is usable at once by path.
- **Scripts that build paths** are not rewritten (§8). Documented; `resolve`
  flags them.
- **Case-insensitive volumes** can make two paths one file; the index keys on
  the canonical key and rejects a case-only collision with an error.
- **Scale**: 100k assets. The cache and the snapshot index are for that; E2.1
  measures before E2.2 depends on it.

## 12. Owner decisions (2026-12-06)

The owner chose the recommended answer to each question:

1. **Visible `.meta` files next to every asset** (not a hidden `.quat/` tree):
   they move, copy and zip with the file, so mods shipped as folders keep
   their identities.
2. **Folders as assets only where a feature references them** (terrain
   texture sets today). A folder becomes an asset by gaining a `.meta` when a
   feature needs it; RTS faction, map-pack and mod folders are declared that
   way when those features land.
3. **Scene format 3 with inline `AssetRef {guid, path}` objects** (not bare
   strings plus a side table). If very large maps ever need it, a per-scene
   asset list referenced by index (as glTF does) can be added later without
   breaking this format.
4. **Committed `.meta` files with fixed GUIDs for built-in assets** (not
   generated at build time), so replays, saves and mods that name built-ins
   survive engine upgrades.

### RTS notes for later stages (not yet scheduled)

RTS games are the engine's edge (owner, 2026-12-01, reaffirmed 2026-12-06).
Points for the stages that touch them; each becomes a ROADMAP item before it
is built:

- **Mods as asset roots.** A mod is a root that can override base assets by
  GUID; D5's shadowing rule extends to a mod load order.
- **Lockstep data check.** `assets.index` carries an import hash per asset; a
  lobby can compare one hash of it so every player in a deterministic match
  runs identical unit data, or is told which file differs.
- **Data assets are first-class.** Unit, building and tech-tree JSON get GUIDs
  and import validation like meshes; E3 unit prefabs reference them by GUID.

## References

- Unity manual, "Asset Metadata" (`.meta` files and GUIDs) and "Importing
  assets": the sidecar model and import settings in metadata.
- Godot docs, "Import process" (`.import` sidecars and the `.godot/imported`
  cache): sidecar authority plus a rebuildable cache.
- Unreal Engine docs, "Asset Registry": the registry is derived data, assets
  carry their own identity.
