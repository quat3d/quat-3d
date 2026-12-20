# Prefabs (E3) — design

Status: **proposed** (design 2026-12-07; the owner's answers to §13 are
pending). Scope of record: ROADMAP **E3** (prefabs), on top of **E2**'s
`AssetRef` (docs/design/asset-db.md) and **E1**'s command stack. Serves the
RTS track (**G21**, docs/design/rts.md §10.2 unit definitions) and MCP editing
(**A14.3**). Nothing here is built yet. Where this doc and the ROADMAP
disagree, the ROADMAP wins until the owner accepts a change.

## 1. Goal

A **prefab** is a saved entity tree that scenes, scripts, remote clients and
other prefabs instantiate many times, and that stays linked to its source: edit
the prefab and every instance follows, except for the fields an instance
overrides on purpose.

The engine's focus is RTS games, so the design is judged against three jobs:

1. **Units and buildings.** One `rifleman.prefab.json` holds the presentation
   of a unit (model, materials, animation set, selection ring, audio) and
   links to its data definition by GUID. A tier (`rifleman_veteran`) is a
   *variant*: the base plus a handful of overrides. Placing 50 of them on a
   map costs one reference and a few overrides each.
2. **Mods.** A mod replaces a base prefab (same GUID, higher load order) or
   derives from it (a variant with its own GUID) and ships only the delta.
   A base prefab changing in a patch must not break the mod's overrides.
3. **Claude / MCP.** Every prefab operation is a remote method, a quat-mcp
   tool and a Lua call, with precise errors, and prefab files are plain JSON
   that Claude Code can read and write directly.

**Non-goals:** a visual blueprint graph (Unreal Blueprints bundle logic with
the actor; here logic lives in systems and Lua, CLAUDE.md "ECS / Component
Design"); live-linked *child actors* at runtime (§3 D9); prefab-specific
physics or render features; asset-db changes beyond one new kind; thumbnails
(E6); multi-user merge UI. Spawning **thousands of crowd units as entities** is
not the goal either: G21.4's crowd renderer reads a unit's *resolved prefab
data* once per type, not one entity per soldier (§3 D8).

## 2. What exists today

| Area | Today | Where |
|---|---|---|
| Entity trees on disk | Scene format 3: a flat `entities` array; each entry is the codec output of every component, plus `name`, `parent` (an **index** in the array) and `mesh` provenance. Assets are `AssetRef {guid, path}` (E2.3). | `src/scene/scene_io.cpp`, `scene_io_refs.hpp` |
| Component codecs | One registry entry per component: `encode`, `apply`, field tables, `snapshot` / `duplicate` hooks, a canonical `order` and `after` dependencies. A game module adds its own. Entry points `encode_components` / `apply_component` / `remove_component`. | `component_registry.hpp`, `src/scene/codec/*.cpp` |
| Copying | `scene.duplicate`, Lua `scene.clone`, Play/Stop and undo snapshots copy trees through the codecs' `duplicate` / `snapshot` hooks (physics handles, sounds, net ids made fresh). | `scene_snapshot.hpp`, remote-control.md |
| Model spawning | `asset.spawn_model(path)` / `scene.spawn_model` instantiate a glTF as an entity tree. A model is a *source*, not an editable tree. | `gltf_loader.hpp` |
| Identity of entities | An entity is an `entt::entity`; a file knows entities only by array position. **No stable per-entity id inside a file.** Replicated entities get a net id; the G21 sim has `SimId`. | `scene_io.cpp` |
| Assets | `AssetRef`, `.meta` sidecars, `AssetKind` table (no `prefab` kind), `asset.references`, a rebuilt index, hot reload through it. | asset-db.md |
| Undo | `core::CommandStack`: commands, merging, transactions, a byte budget. `EntityEditCommand` (one entity's name and components as JSON, before and after) and `SceneRestoreCommand` (whole scene snapshots). Remote `scene.*` calls record through a call filter; `scene.batch` is one step. | `command-stack.md`, `entity_edit.hpp` |
| Editor | Hierarchy, Inspector (generated from field tables), asset browser, one open `Scene`. No second scene, no stage concept. | `src/editor/` |
| RTS data | Planned in rts.md §10.2: `assets/units/<id>.json` read by `JsonFields`, strict; engine fields plus a game-validated `"game"` object. Starting units are `unit_spawn {def, team}` components. | rts.md §10.2, §11 |

Three conclusions shape the design:

1. **The scene codec output is already the serialisation of an entity.** A
   prefab node reuses it unchanged: no second component format, and every
   component a game module registers works in prefabs on day one.
2. **Entities lack stable ids across edits.** Overrides must survive a
   prefab edit that adds, removes or reorders children, so prefab nodes get
   stable *node ids* (§3 D2); array indices cannot be the key.
3. **Copying machinery exists.** Spawning can ride on the codecs' `duplicate`
   hooks (§3 D8), which already know how to give a copy fresh physics bodies
   and sounds.

## 3. Decisions

**D1. A prefab is its own asset kind, `prefab`, in a `*.prefab.json` file with
a `.meta` and a GUID.** Options and why:

- *A scene file subset (a `.scene.json` with one root).* Zero new format, but a
  scene's entity references are array indices, it carries render settings,
  environment and physics blocks that make no sense in a prefab, and it has no
  place for `base`, variants or overrides. Scene-ness leaks everywhere.
- *Own kind (chosen).* The node format reuses the scene's component JSON (so
  codecs are shared) but adds node ids, `base`, nested instances and a patch
  section. It gets an `AssetKind::prefab`, a `.meta` GUID (asset-db D3) and
  appears in `asset.list`, `asset.references`, packaging and hot reload with no
  special case. `import` is `{}` (no import settings yet).
- *Data-only definitions (unit JSON gains a `children` list).* Rejected: it
  turns every domain file into a half-prefab and gives mods nothing to patch
  uniformly. The unit definition stays a separate data asset (§3 D8).

**D2. Nodes have stable, prefab-local ids.** Each node has `id`: 8 lowercase
hex digits (32 random bits), minted at creation, unique within the file, never
reused, never rewritten by edits (a duplicate gets a new one). `parent` names
a node id (not an index), so reordering or inserting a child changes no other
line and git merges stay line-local. The root is the one node with
`parent: null`. A node's **path** inside an instance is its id chain through
nested prefabs: `"a1b2c3d4"` or `"3f00aa11/a1b2c3d4"` (instance node, then
inner node). 32 bits is plenty per file and is shown to humans in diagnostics;
collisions are checked on load (duplicate id = error naming both nodes).

**D3. An instance in a scene is a reference plus overrides, not an expanded
copy.** Options:

- *Expanded copy with markers* (Unity stores the full tree with
  modification records). Robust if the prefab file is lost; but a scene with
  2 000 units writes 2 000 full trees, a prefab edit rewrites every scene diff
  only when scenes are re-saved, and merging scene files conflicts on every
  nested component.
- *Reference + overrides (chosen; Godot's instanced scenes work this way).*
  The scene entry is `{ "prefab": <AssetRef>, "name", "parent", "transform",
  "overrides": {…} }`. Children are *not* written; they come from the
  prefab on load. A 2 000-unit map is 2 000 short entries. A missing prefab
  loads as a **placeholder entity** (`PrefabMissing`, red in the editor) that
  keeps its `overrides` verbatim, so nothing is lost and *Relink* (asset-db §6)
  repairs it. Scene format bumps 3 → 4 only for entries carrying `prefab`;
  files without them are unchanged (the reader accepts both).

The instance's **root transform is the instance's own placement** (stored as
`transform` on the entry), never an override: the prefab root's transform is
used only in the prefab editor. This makes `scene.spawn_prefab {position}`
and RTS placement trivial and keeps "move the instance" out of the override
list.

**D4. Overrides are structured deltas keyed by node path; live ECS state is the
truth while editing, and the delta is derived by diffing.**

```
overrides: {
  "<node path>": {                    // "" = the instance root
    "name": "Captain",                // optional
    "set":    { "<component>": { <field deltas> } },
    "add":    { "<component>": { <full component> } },   // absent in the prefab
    "remove": [ "<component>" ],
    "parent": "<node path>"           // re-parented inside the instance
  }
},
"added":   [ { "id", "parent": "<node path>", "name", "components": {} } ],
"removed": [ "<node path>" ]          // a prefab child deleted in this instance
```

- A **component delta** is a JSON object of changed fields. Objects merge
  recursively; arrays and scalars **replace**; `null` is a value, not a delete
  (revert removes the key). Granularity is therefore per field for flat
  components and per leaf for nested ones; an array edit overrides the whole
  array (documented limitation: a list reordered in the base and edited in the
  instance conflicts as one field).
- `added` nodes carry fresh ids from the *instance's* id space and are
  referred to by path like any node. `removed` removes a subtree; a node that
  holds added children cannot be removed without them (§3 D7).
- The Inspector never records an override as it edits. The live entity is
  edited as today (E1's `EntityEditCommand`), and the delta is **recomputed by
  diffing** the live node against its *resolved* prefab node when the instance is
  saved, applied or inspected (cached per scene-change generation). Options:
  tracking dirty fields at every edit was rejected: it threads prefab knowledge
  through every widget, remote handler and Lua setter, and a missed path
  silently drops an override. A diff is stateless and covers every writer.
- Diff cost is O(instance nodes × components) of JSON compare, only on
  save / inspect / apply, never per frame.

**D5. Nested prefabs and variants share one mechanism.**

- *Nested:* a prefab node may be an **instance node**:
  `{ "id", "parent", "prefab": <AssetRef>, "overrides": {…}, "transform" }`.
  Resolution is recursive (a building prefab contains a `turret` prefab
  instance), cycle-checked, depth ≤ 8, instance count ≤ 100 000 nodes total
  (limits are errors with the path, not silent truncation).
- *Variant:* a prefab file may declare `"base": <AssetRef>` plus the same
  `overrides` / `added` / `removed` sections instead of a `nodes` list. The
  resolved variant = resolved base, then its patch. A variant of a variant is
  allowed (≤ 8 levels). An RTS tier chain is `rifleman` → `rifleman_veteran` →
  `rifleman_elite`.
- Because both are "a reference plus a patch", the same code resolves scene
  instances, nested instances and variants: `resolve(ref, patch)`.
- A variant cannot change its base's root *transform* or reorder nodes; it can
  rename, override, add and remove like an instance.
- Alternatives: Godot's *inherited scenes* are the same idea (a scene based on
  another); Unity variants and nested prefabs are separate features that share
  the override store; Unreal builds variants out of Blueprint class
  inheritance and *child actors*, which are separate live actors with their
  own tick and weaker property sync (the reason for D9).

**D6. Apply and revert operate at four scopes and at any level of the chain.**

- Scopes: **field**, **component** (add / remove / all its deltas), **node**
  (added / removed / name / parent) and **all**.
- **Revert** deletes the matching entries from the instance's override set and
  re-resolves those nodes. **Apply** moves them *into* a target prefab:
  `target` defaults to the instance's prefab; for a variant instance it may be
  the variant or any base up the chain; for a nested instance it may be the
  inner prefab or the outer one that contains it. Applied entries are removed
  from the instance (it now matches), and every other instance of the target
  follows through propagation (D7).
- Applying to a *base* a delta whose component the base lacks writes it as an
  `add` to the base; applying a `removed` node deletes the node from the target.
  Apply that would make the target invalid (a removed node still parenting
  another, a cycle) is refused with the node path; nothing is written.
- **Undo (E1):** *Revert* is one `EntityEditCommand`-style transaction over the
  instance's entities (cheap, scene-local). *Apply* edits a file, so it is a
  new `PrefabApplyCommand`: `apply()` writes the target file (temp + rename via
  `write_confined`) and re-syncs instances; `revert()` restores the previous
  file bytes and re-syncs. It stores the before / after bytes of the target
  (`bytes()` reports them, so the stack budget counts them) and records the
  file's own-write stamp so the watcher does not echo the change as an
  external edit. Both are wrapped in one transaction with the instance edit.

**D7. When a prefab changes, instances rebuild by three-way reconciliation;
overrides always win; orphaned overrides are kept and reported.**

Trigger: the asset database reports the prefab (or any prefab in an instance's
chain) changed on disk, or an Apply / prefab-editor save wrote it. Edit mode
only: instances already in a running Play session keep the version they were
spawned from (a sim must not change under its feet; the next Play picks it up).

Algorithm per live instance: *old resolved prefab* (kept on the instance),
*live state*, *new resolved prefab*:

1. Compute the instance's overrides by diffing live against **old** (so
   unsaved live edits survive).
2. Resolve **new** and apply the overrides to it.
3. Reconcile node by node on stable id: a node present on both sides keeps its
   entity (selection, undo ids and physics handles survive); components whose
   resolved JSON did not change are not touched; a new node creates an entity;
   a node gone from the prefab is destroyed.
4. Added children that sat under a destroyed node are re-parented to the
   instance root and a diagnostic says so (nothing silently deleted).

Conflicts and missing fields:

| Case | Outcome |
|---|---|
| Override targets a field the prefab no longer has | **Orphaned**: ignored, kept in the file, listed by `prefab.overrides` and shown as a yellow row; *Clean orphans* deletes them. |
| Override value no longer valid for the new field type (codec rejects) | Field falls back to the prefab value, override kept as orphaned, diagnostic names node, component, field. |
| Override on a node the prefab removed | Orphaned (same). |
| Prefab adds a component the instance had added itself | The instance's `add` becomes a delta over the new base component. |
| Prefab adds a field with a default | Picked up everywhere; no override involved. |
| Prefab deleted or GUID missing | Placeholder entity (D3); overrides preserved. |
| Variant base missing | The variant file fails to resolve: error naming the base GUID and path; every instance becomes a placeholder. |

A file save while a prefab is **open in the prefab editor with unsaved changes**
is a conflict like any file: the editor offers *Keep mine / Reload* (as the
scene does for external edits).

**D8. Runtime spawning is template-based, and crowd units do not need entities.**

- **Resolved prefabs are cached per `(GUID, content hash of the chain)`** in a
  `PrefabLibrary` (immutable snapshots, swapped on change, asset-db D8). The
  resolve (JSON merge, validation through the codecs) happens once.
- **Spawn builds from a template.** The first spawn of a resolved prefab builds
  a *template tree* in a private registry (codecs' `apply`); later spawns copy
  it with the codecs' `duplicate` / `snapshot` machinery (fresh physics bodies,
  sounds, net ids) and then apply that spawn's override deltas only. Cost per
  spawn is a registry copy plus the deltas, not JSON decode. The target, to be
  measured in E3.4 and not assumed here: 1 000 spawns of a 10-node prefab with
  physics in well under one 60 Hz frame budget when batched; a failing
  measurement changes this decision before E3.4 lands.
- **Batch spawn**: `scene.spawn_prefab {count | positions[]}` and Lua
  `prefabs.spawn_many` create N instances in one call, one undo step, one
  scene-change notification (not N), and in Play mode reserve entity ids once.
- **RTS crowds.** G21.4 renders thousands of units through pose instancing; it
  must not instantiate 5 000 full entity trees. Prefabs serve it as **data**:
  `PrefabLibrary::resolved(guid)` exposes the resolved node list read-only
  (`find_component<T>(node)`), from which the crowd renderer extracts mesh,
  materials, LODs, clip set and selection radius once per unit *type*. Entity
  trees from prefabs are the editor's placement preview, the hero tier (≤ 64
  units, rts.md §8.2), buildings and vehicles (rigid parts, instanced), and
  every non-crowd game. This keeps D8 cheap and keeps prefabs out of the
  deterministic sim: **the sim reads unit definitions, never prefab entities**.
- **The unit definition stays a separate data asset** (rts.md §10.2), because it
  is hashed for lockstep and validated by the game module. The link is a field
  on a component, e.g. `unit_spawn { def: <AssetRef> }`; the prefab owns
  presentation and editor placement, the definition owns numbers. A unit
  definition may name its presentation prefab (`"prefab": <AssetRef>`) for the
  crowd renderer and the sim's spawn-by-def path. Prefab content hashes are
  folded into `assets.index`'s per-asset import hash (asset-db D9, "Lockstep
  data check") so a lobby comparing one index hash also catches a differing
  prefab.

**D9. No live "child actor" components, no per-instance prefab scripts.** A
nested prefab is expanded into ordinary entities at instantiation, so it ticks
in the same systems and pays the same cost as hand-built entities. A component
that wants to spawn a prefab later (a building producing a unit) does so
through the spawn API, by GUID.

**D10. Editor UX: stages, with E1 undo throughout.**

- **Create:** *right-click selection → Create Prefab…* picks a path, writes
  `<name>.prefab.json` plus its `.meta`, assigns node ids, and replaces the
  selection with an instance of it (one undo step: the prefab file is removed
  on undo only if this command created it). Dragging an entity into the asset
  browser does the same.
- **Instantiate:** drag from the asset browser into the viewport or hierarchy
  (ground-snapped via ground_placement); an instance shows a prefab icon and
  the Hierarchy marks children as prefab-owned (greyed name, cannot be
  re-parented out without becoming an override).
- **Open / edit in isolation:** a prefab *stage*: the editor opens the prefab
  in a second `Scene` with its own `CommandStack` (breadcrumb at the top of
  the viewport, "Back to scene"; the scene's stack is kept and restored).
  Nested instances show as locked prefab roots that open their own stage.
  Saving the stage writes the file and propagates to scene instances (D7).
  An *in-context* edit that leaves the scene visible is out of scope (§13, question 4).
- **Overrides highlighted in the Inspector:** a component or field that
  differs from the prefab gets a bold label and a blue left bar (as Unity
  does); an `add`ed component carries a "+" badge, a `remove`d one is
  struck through in a ghost row; the instance root header has
  *Overrides ▾*: a list of every override with per-row **Apply ▸** (target
  chosen from the chain) and **Revert**, plus *Apply All*, *Revert All*,
  *Unpack*, *Open Prefab*, *Clean orphans*. Right-click on a field offers
  *Revert* and *Apply to <prefab>*.
- **Everything is a command** (E1): field edits stay `EntityEditCommand`
  (merge-by-drag as today); revert is a transaction; apply is
  `PrefabApplyCommand`; add / remove child in an instance is the existing
  structural command. Dirty marker and Ctrl+Z / Ctrl+Y keep working across
  the instance ↔ prefab boundary because apply is one entry.
- **Unpack** (and **Unpack completely**) turn an instance into ordinary
  entities (the link components are dropped; one undo step).

**D11. MCP parity: every operation is a remote method, a quat-mcp tool and a Lua
call**, shipping in the PR that adds the operation (CLAUDE.md, asset-db D10).
Table in §8. Prefab edits are *typed operations*, not raw file writes, so an
agent gets codec validation and precise errors; `asset.write_text` also works
(the file is plain JSON) and the next scan validates it.

**D12. Versioning and migration.** `prefab` files carry `format: 1`. A newer
format is refused with a message saying so; unknown keys are errors naming the
known ones (JsonFields). Scenes: format 4 is written only when a scene holds an
instance, older readers refuse it with a clear message; migration is
`quat-assets migrate` extended with `--prefab-candidates` (§10) that **never
creates prefabs automatically**: existing scenes have no prefab concept to
migrate. `scene.spawn_model`'s output stays plain entities; *Create Prefab* from
a spawned model is the explicit path to a prefab of a glTF.

## 4. Formats

### 4.1 `<name>.prefab.json`

```json
{
  "format": 1,
  "nodes": [
    { "id": "a1b2c3d4", "parent": null, "name": "Rifleman",
      "components": {
        "transform": { "position": [0, 0, 0] },
        "mesh": { "gltf": { "guid": "5f0c3e9a4b7d4c2e8a1d6b93f27e40c1",
                            "path": "assets/units/infantry/rifleman.glb" } },
        "animator": { "clip": "Idle", "looping": true },
        "unit_spawn": { "def": { "guid": "c0de00117a8b4f60a6d1e90b3c2d5a77",
                                 "path": "assets/units/rifle_squad.json" },
                        "team": 0 },
        "selectable": { "radius": 0.8, "priority": 1 }
      } },
    { "id": "7e10aa02", "parent": "a1b2c3d4", "name": "SelectionRing",
      "components": { "decal": { "texture": { "path": "assets/ui/ring.png" } } } },
    { "id": "7e10aa03", "parent": "a1b2c3d4", "name": "FootstepAudio",
      "components": { "audio_source": { "clip": { "path": "assets/audio/boots.ogg" } } } },
    { "id": "d4b0be09", "parent": "a1b2c3d4", "name": "Weapon",
      "prefab": { "guid": "9a77e0ce2d6c4db18f3e0a5b7c8d9e10",
                  "path": "assets/units/props/rifle.prefab.json" },
      "transform": { "position": [0.2, 1.1, 0.3] },
      "overrides": {} }
  ]
}
```

- Each node is either a component node (`components`) or an instance node
  (`prefab` + optional `overrides`, `added`, `removed`, `transform`); never
  both.
- `name` is the entity's `Name`. `parent` is a node id; exactly one node has
  `null`. Node order is irrelevant to meaning (resolution orders by the
  codecs' canonical order and parent links); writers keep the author's order
  to keep diffs small.
- Component bodies are exactly the scene codec output for that component
  (assets as `AssetRef`, enums as strings), validated by the same
  `apply_component`. Unknown components fail the load naming the node and the
  component.
- Size caps: 4 MiB per file, 100 000 nodes, depth 64, read through
  `read_confined`, written through `write_confined`.

### 4.2 A variant

`rifleman_veteran.prefab.json`: the base plus a patch; no `nodes` key.

```json
{
  "format": 1,
  "base": { "guid": "e3a91b04d5c64f1abb207c1d9e0f3a52",
            "path": "assets/units/infantry/rifleman.prefab.json" },
  "overrides": {
    "": {
      "name": "Veteran Rifleman",
      "set": {
        "unit_spawn": { "def": { "guid": "c0de00227a8b4f60a6d1e90b3c2d5a88",
                                 "path": "assets/units/rifle_squad_vet.json" } }
      }
    },
    "7e10aa02": {
      "set": { "decal": { "color": [1.0, 0.85, 0.2, 1.0] } }
    }
  },
  "added": [
    { "id": "11ee00b1", "parent": "", "name": "RankChevron",
      "components": { "mesh": { "gltf": { "path": "assets/units/ranks/chevron.glb" } } } }
  ],
  "removed": []
}
```

`""` is the root's path; `parent: ""` parents an added node under it. The
`"set"` of the nested `unit_spawn.def` replaces the whole `def` reference (an
`AssetRef` is a leaf).

### 4.3 An instance in a scene (format 4)

```json
{ "name": "Alpha 1", "parent": -1,
  "prefab": { "guid": "e3a91b04d5c64f1abb207c1d9e0f3a52",
              "path": "assets/units/infantry/rifleman_veteran.prefab.json" },
  "transform": [ /* matrix, as today */ ],
  "overrides": {
    "": { "set": { "unit_spawn": { "team": 2 } } },
    "d4b0be09": { "remove": [ "audio_source" ] }
  } }
```

Expanded children are not in the file. Entities that sit under an instance and
belong to no prefab node are written in `added` of the instance entry.

### 4.4 Modded replacement and mod variant

A mod root (asset-db RTS notes) ships either:

- **replace**: `mods/ironclad/units/rifleman.prefab.json` plus a `.meta` with
  the **base GUID**: higher load order shadows the base (asset-db D5). Every
  scene and variant referencing the GUID gets the mod's version; or
- **derive**: a new GUID, `base` = the base prefab, a short `overrides` block.
  The base can then change in a patch while the mod's overrides still apply
  (D7: orphans are reported, never fatal).

Derive is recommended in mod docs; replace is for total conversions.

## 5. Engine changes

- **`AssetKind::prefab`** (`*.prefab.json`), a `.meta` kind, `asset.list`
  filter, the packager follows prefab references (instance nodes, `base`, asset
  refs inside component bodies) through `scene_references`, hot-reload through
  the index. Part of E3.1.
- **`engine_prefab`** (new library above `engine_scene`, no graphics):
  - `PrefabDoc` (parse / write, validate ids, limits; `JsonFields` throughout,
    no exceptions);
  - `resolve(ref, overrides) → ResolvedPrefab` (nodes in canonical order, with
    paths and per-node component JSON);
  - `diff(live, resolved) → Overrides`; `apply(resolved, overrides)`;
  - `PrefabLibrary`: cache of immutable resolved snapshots keyed by GUID and
    chain content hash, invalidated by asset-db events; diagnostics list;
  - spawn: `instantiate(scene, ResolvedPrefab, InstanceOptions)` using the
    template-copy path of D8;
  - sync: `reconcile(scene, instance_root, new_resolved)` of D7.
- **Components** (`components.hpp`, plain POD, registered codecs so snapshot,
  duplicate and undo cover them): `PrefabInstance` on an instance root
  (`AssetRef prefab`, the old-resolved handle `shared_ptr<const ResolvedPrefab>`,
  cached overrides + their generation), `PrefabNode` on every entity expanded
  from the prefab (`entt::entity root`, `uint32 node_id`, path interned in the
  instance), `PrefabMissing` tag. The codecs write none of them as ordinary
  components; scene I/O writes the instance entry (4.3) and skips expanded
  children.
- **`scene_io`**: save writes instance entries (diff, D4) and `added`; load
  expands instances before other entities so `parent` indices still resolve,
  warns per missing prefab. Format 4 only when needed. File-size rule: the new
  code lives in `scene_io_prefab.cpp`, not `scene_io.cpp`.
- **`edit_history` / `entity_edit`**: `PrefabApplyCommand`, `PrefabRevertCommand`
  (transaction wrapper), and `SceneRestoreCommand` snapshots already copy
  `PrefabInstance` through the codec hooks; instance ↔ resolved links are
  rebuilt after restore.
- **RTS**: `unit_spawn` (G21.1) references a unit def by `AssetRef`; a
  `prefab` field on the unit definition (rts.md §10.2) is added by the G21 item
  that reads it, not by E3.

## 6. Editor

Covered by D10. Implementation notes:

- The stage needs a second `Scene` and a swapped `CommandStack`. The editor
  today assumes one scene, so E3.5 first routes "the active scene" through one
  accessor, then adds the stage stack. Play mode refuses to start in a prefab
  stage (a prefab is not a map).
- The Inspector's override view is generated from the diff (D4) and the field
  tables, with no per-component code, so game-module components get it free.
- The asset browser shows prefab files with a prefab icon (E6 later adds a
  thumbnail); *Create Variant* in its context menu writes a variant file with
  an empty patch.
- All UI is built on E8's widget kit and command registry
  (`prefab.create`, `prefab.open`, `prefab.apply_all`, `prefab.revert_all`).

## 7. Spawning surface (runtime)

| Caller | Call |
|---|---|
| Remote | `scene.spawn_prefab {prefab, count?, positions?, parent?, name?, overrides?}` |
| Lua | `prefabs.spawn(ref, spec?)`, `prefabs.spawn_many(ref, positions, spec?)` returning entities; `ref` is a path, `"guid:<hex>"` or a table |
| Sim / game module | `spawn_prefab(scene, guid, transform, overrides)` through `PrefabLibrary`; the match-start spawner of G21 uses `unit_spawn` and the unit definitions, not entity trees (D8) |

Runtime overrides are the same format as §4's (`set`, `add`, `remove`, `name`),
validated once per call and shared by every instance of a batch.

## 8. Remote, Lua and MCP surface

| Remote method | Params | Result |
|---|---|---|
| `prefab.create` | `{entity, path, replace? = true}` | `{guid, path, nodes: [{id, entity}], instance?: id}` |
| `prefab.read` | `{prefab, resolved? = false}` | the document (or its resolved flattening) plus `guid`, `chain` |
| `prefab.update` | `{prefab, ops: [op…], dry_run?}` | `{applied, diagnostics, instances_rebuilt}`; ops: `add_node`, `remove_node`, `set_parent`, `rename`, `set_component`, `remove_component`, `add_override`, `remove_override`, `set_base`; atomic; each op names a node id or path |
| `prefab.create_variant` | `{base, path, overrides?}` | `{guid, path}` |
| `scene.spawn_prefab` | see §7 | `{roots: [ids], nodes?: {path: id}}` |
| `prefab.instance` | `{entity}` | `{prefab, chain, overrides, orphaned, nodes: {path: id}}` |
| `prefab.apply` | `{entity, scope: all \| node \| component \| field, node?, component?, field?, target?}` | `{applied: [...], target}` |
| `prefab.revert` | `{entity, scope, node?, component?, field?}` | `{reverted: [...]}` |
| `prefab.unpack` | `{entity, completely? = false}` | `{entities}` |
| `prefab.diagnostics` | `{prefab?}` | orphaned overrides, missing prefabs, invalid chains |
| `asset.list` / `asset.references` | existing, `kind = "prefab"` | rows carry `guid` |

Recorded in the edit history (one step each): `prefab.create`, `prefab.update`,
`scene.spawn_prefab`, `prefab.apply`, `prefab.revert`, `prefab.unpack`;
inside `scene.batch` they join the batch's single step. Read-only methods are
unrecorded. Parameters are validated and errors name the parameter, node path
and component, as the existing handlers do.

quat-mcp gets one tool per method (`prefab_create`, `prefab_read`,
`prefab_update`, `prefab_create_variant`, `prefab_spawn`, `prefab_instance`,
`prefab_apply`, `prefab_revert`, `prefab_unpack`, `prefab_diagnostics`),
descriptions in `tools/quat-mcp/content/tools/*.md`, a short "prefabs for RTS
units" guide in `content/`. Mutating and file-writing tools are classed as
such. Lua gets `prefabs.spawn / spawn_many / info / overrides / revert / apply /
unpack / create / update`; calls that write project files (`apply`, `create`,
`update`) fail with a clear error in a packaged player, where the project is
read-only (the reason is documented, as for `assets.move`).

## 9. Tests

GoogleTest, headless, `tests/prefab/*_test.cpp` (the resolver and diff need no
GPU):

- **Format:** truncation, duplicate node ids, two roots, a cycle, an unknown
  component, an oversize file, unknown keys, a newer `format`; a link out of the
  project root.
- **Resolve:** nested to depth 8 (and 9 refused), a variant chain, a variant
  of a missing base, instance count limit; golden JSON for the RTS unit and
  veteran variant.
- **Overrides:** field / component / node scopes; array replace; `add` /
  `remove` component; added and removed children; root name; `diff(apply(x)) ==
  x` property test over random override sets.
- **Propagation (D7):** prefab adds a node / removes a node / renames a field /
  changes a field's type; overrides survive; orphans reported and kept; entity
  ids and physics handles of untouched nodes unchanged; added children of a
  removed node re-parented.
- **Apply / revert / undo:** every scope, to every level of a chain, undo and
  redo restore the file bytes and the instances; the budget counts the bytes.
- **Scene I/O:** format 4 round trip; a 2 000-instance scene's file size
  (regression bound); a missing prefab loads as placeholder and re-saves
  unchanged; format 3 scenes unchanged; hot-reload during Play does nothing.
- **Spawn:** `spawn_many` equals N single spawns; fresh physics body per
  instance; overrides apply per spawn; a performance test with a recorded
  budget (E3.4) and the number printed in the PR.
- **Remote / MCP / Lua:** every method, including error messages; the
  atomicity of `prefab.update`; Rust tool schema tests; Lua parity.
- **Mods:** same-GUID shadowing resolves to the higher root; a derived variant
  keeps working after the base gains / loses a node.

## 10. Migration and versioning

No existing data needs converting (no prefab concept existed); older scenes
load unchanged and are written as format 3 until they hold an instance.
`scene.duplicate` and Lua `scene.clone` are unchanged for ordinary entities; on
an instance they duplicate the instance (reference + overrides), not an
expansion. `quat-assets migrate --prefab-candidates` only *reports* groups of
identical subtrees in a scene (what a human or Claude might turn into a
prefab); it never writes one. A format bump in a later engine adds a
migrating reader, as scene 2 → 3 did.

## 11. Risks

- **Diff-based overrides can hide intent.** A field set equal to the prefab's
  value is not an override; a value changed and changed back vanishes. Accepted:
  that is what "no override" means; documented.
- **Array fields override as a whole**, so two edits to different elements of a
  list collide. Accepted for v1; list-heavy components can later opt into keyed
  lists (a field-table flag) without a format change.
- **Entity id stability in D7** relies on node ids; a prefab file edited by hand
  with duplicated or rewritten ids loses override links (they orphan, loudly).
  Mitigation: `prefab.diagnostics`, and the editor never rewrites ids.
- **Stage editor touches the editor's single-scene assumption** (E3.5 is the
  riskiest stage; it is staged after the engine and remote work so Claude can
  use prefabs before the UI lands).
- **Apply writes a project file on every undo / redo**; file-watcher echo is
  suppressed with the own-write stamp, tested. A crash between a scene save and
  a prefab save is possible; scenes only hold references, so no scene data is
  lost.
- **Spawn speed** is a target, measured in E3.4 (D8); the crowd path avoids the
  problem for the RTS case.
- **Mods that replace by GUID can break scenes** that overrode removed nodes.
  Orphans are reported at load with the mod named.
- **Determinism:** prefab entities are presentation. If a game wires sim state
  to a prefab component by mistake, replays diverge; the lockstep data hash
  (D8) covers prefab bytes, and the G21 sim reads only definitions.

## 12. Staging

| Step | Contents | Size | Risk |
|---|---|---|---|
| **E3.0** | This doc | S | — |
| **E3.1** | `AssetKind::prefab`, `PrefabDoc` parse / write / validate, node ids, `resolve` for nested prefabs and variants (no scene use yet), `PrefabLibrary`, packager follows prefab refs; `prefab.read`, `prefab.create_variant`; tests incl. malformed files | M | low |
| **E3.2** | Overrides: `diff` / `apply`, `PrefabInstance` / `PrefabNode` components, scene format 4 load and save, `scene.spawn_prefab`, `prefab.instance`, `prefab.create`, `prefab.unpack`, Lua `prefabs.spawn / info / unpack`, quat-mcp tools | L | **high**: touches scene I/O, snapshots and codecs |
| **E3.3** | Propagation (D7): hot reload through asset-db, reconcile, orphans and diagnostics, `prefab.update` (typed ops), `prefab.diagnostics` | M | medium |
| **E3.4** | Apply / revert with E1 undo (`PrefabApplyCommand`), template spawning and batch spawn, the measured spawn budget, `prefab.apply` / `prefab.revert` over remote / Lua / MCP | M | medium: write-through undo, own-write stamps |
| **E3.5** | Editor: Create Prefab, instance display, Inspector override view, Apply / Revert menus, prefab stage with its own stack | L | **high**: single-scene editor assumption |
| **E3.6** | RTS fit: `prefab` on unit definitions, `PrefabLibrary::resolved` for the crowd renderer, mod shadowing and derived-variant tests, `assets.index` hash covers prefabs, docs for modders. *(needs G21.1 and asset-db mod roots)* | M | low |

Each stage ships its remote methods, quat-mcp tools and Lua calls (D11). E3.1–
E3.4 are independent of the editor, so Claude can drive prefabs through MCP
before E3.5 lands. E3.2 needs E2.3 (merged); E3.6 waits for G21.1.

## 13. Questions for the owner

1. **Is the unit definition a separate data asset or part of the prefab?**
   *Recommended:* separate (rts.md §10.2 file, hashed for lockstep, validated
   by the game module), linked by `AssetRef` from `unit_spawn`; the prefab
   holds presentation and placement. *Alternative:* put the sim stats in a
   `unit` component of the prefab so one file defines a unit (simpler for
   modders, but the deterministic data then lives inside the entity world and
   the lockstep hash must walk prefab chains).
2. **Mod replacement model.** *Recommended:* support both replace-by-GUID and
   derive-by-variant; document derive as the default. *Alternative:* derive
   only (safer, but total conversions must re-point every reference).
3. **Instance storage.** *Recommended:* reference + overrides, children not
   written (D3). *Alternative:* store the expanded tree with override markers
   (a scene stays loadable if a prefab goes missing, at the cost of large
   diffs and merge conflicts).
4. **Editing in the editor.** *Recommended:* an isolated prefab stage only
   (D10). *Alternative:* add in-context editing (the scene stays visible around
   the prefab) later, at the cost of a second render path and a harder undo
   story.
5. **Array overrides.** *Recommended:* whole-array replace in v1 (§11).
   *Alternative:* keyed-list merging from the start (the right model for
   weapon and ability lists, but every list field needs a key declared).

## References

- Unity manual, "Prefabs", "Nested prefabs" and "Prefab Variants" (the
  override model, apply / revert at instance and asset level, variants as
  prefabs based on prefabs, the Overrides dropdown): the model D4–D6 and D10
  follow.
- Godot docs, "Scene organization", "Inheritance" and "Instancing scenes"
  (`PackedScene` instances, inherited scenes, per-instance property
  overrides stored as a delta against the source): D3 and D5.
- Unreal Engine docs, "Blueprint Class Inheritance", "Child Actor Component"
  and "Level Instances / Packed Level Actors" (class-based variants, nested
  live actors and their costs): why D9 expands nested prefabs instead of
  keeping live children.
- RFC 7396, "JSON Merge Patch" (a recursive object merge; the override delta
  uses its object rules but treats `null` as a value, not a deletion).
