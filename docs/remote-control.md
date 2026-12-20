# Remote control & MCP

AI assistants drive quat-3d through two pieces:

```
AI client (Claude Code, Claude Desktop, ...)
   │  Model Context Protocol over stdio
   ▼
quat-mcp  (Rust, tools/quat-mcp — planned, ROADMAP A4)
   │  JSON-RPC 2.0 over loopback TCP
   ▼
engine_remote inside the running engine (src/remote/)
```

The engine side exists today: the transport (ROADMAP A1) and the
world-building commands (A2, A3). The Rust MCP server (A4) is next. This page documents the engine
protocol so either side can be built and tested independently.

## Starting the endpoint

```sh
QUAT_REMOTE=7878 ./build/release/game                          # or QUAT_REMOTE=1 for port 7878
QUAT_REMOTE=7878 QUAT_REMOTE_TOKEN=secret ./build/release/game  # choose the token yourself
```

The endpoint listens on `127.0.0.1` only and always requires a session token
(see [Session token](#session-token)); the engine prints where it wrote it:

```
[remote] listening on 127.0.0.1:7878; session token in /run/user/1000/quat-3d/remote-7878.token
```

Requests are processed once per frame on the engine's main thread, before the
scene updates, so a command sees and changes the same state the editor does.

## Wire format

One JSON-RPC 2.0 message per line (`\n`-terminated, compact JSON). Requests
must be objects with `"jsonrpc": "2.0"`, a string `method`, optional object
`params`, and an `id` (string or integer). A request without `id` is a
notification: it runs, and no reply is sent. Batch arrays are not supported —
use the engine's own batch command (A2) instead.

The first line that is not such a request — invalid JSON, a JSON value that is
not an object, an object without `"jsonrpc": "2.0"` and a string `method` —
gets one error reply (`-32700` or `-32600`) and the engine closes the
connection; nothing after it is read. A line of an HTTP message (a request
line such as `POST / HTTP/1.1`, a status line, or a header such as `Host: …`)
closes the connection at once, without a reply. Bad *parameters* (`-32602`)
on an authenticated connection do not close it.

```json
→ {"jsonrpc":"2.0","id":1,"method":"session.hello","params":{"token":"secret"}}
← {"jsonrpc":"2.0","id":1,"result":{"protocol":1,"server":"quat-3d","methods":4}}
→ {"jsonrpc":"2.0","id":2,"method":"engine.info"}
← {"jsonrpc":"2.0","id":2,"result":{"engine":"quat-3d","frame":812,"entities":14,"playing":false,"editor":true}}
```

Try it by hand: `nc 127.0.0.1 7878`, then type a `session.hello` line with
the token from the token file (`cat` the path the engine printed), then
requests.

## Authentication

The first call on every connection must be `session.hello` with the session
token; any other first call, a missing token or a wrong one gets an
`unauthorized` error (`-32001`) and the connection is closed. The comparison
is constant-time. A connection that has not authenticated within 5 s of
connecting gets the same error and is closed, and before `session.hello` a
client may send at most 4 KiB (a longer first line is refused with
`-32600`), so idle local processes cannot hold the four client slots.

### Session token

There is no unauthenticated mode. The engine's token is, in order:

1. `QUAT_REMOTE_TOKEN`, when set and non-empty;
2. otherwise a fresh random token for this run: 256 bits from OpenSSL's
   CSPRNG (`RAND_bytes`), written as 64 hex digits.

Either way the engine publishes the token in a **token file** that only the
user running the engine can read, and deletes it on exit. quat-mcp reads the
same file when it has no explicit token, so `QUAT_REMOTE=1` plus an MCP client
needs no configuration. The file is read again on every new connection, so
restarting the engine (new token) needs no quat-mcp restart.

| Platform | Token file |
|---|---|
| Linux / other POSIX | `$XDG_RUNTIME_DIR/quat-3d/remote-<port>.token`; without `XDG_RUNTIME_DIR`, `$XDG_STATE_HOME/quat-3d/…` (default `~/.local/state/quat-3d/…`) |
| macOS | `~/Library/Application Support/quat-3d/remote-<port>.token` |
| Windows | `%LOCALAPPDATA%\quat-3d\remote-<port>.token` |

`QUAT_REMOTE_TOKEN_FILE=<path>` overrides the location; set it to the same
value for the engine and quat-mcp. The file holds the token on one line.

Why a per-user directory and not the project directory: the token belongs to
the user, not the repository (it can't be committed by accident, and a project
on a shared or network drive doesn't expose it), and the path depends only on
the port, so quat-mcp finds it whatever directory the MCP client starts it in.
`$XDG_RUNTIME_DIR` is a per-user `0700` tmpfs on systemd systems, cleared at
logout.

How the file is written (`src/remote/private_file_*.cpp`): on POSIX the
`quat-3d` directory is created `0700`; an existing directory must belong to
the user (or root) and must not be writable by others unless sticky. The token
goes to a temporary file opened `O_CREAT | O_EXCL | O_NOFOLLOW` with mode
`0600` (re-applied with `fchmod`, whatever the umask) that is then renamed over
the target, so a stale file with looser permissions, or a symlink planted at
the path, is replaced and never written through. On Windows the temporary
file is created with `CREATE_NEW` and `FILE_FLAG_OPEN_REPARSE_POINT` under an
explicit protected DACL granting only the current user's SID — so an explicit
`QUAT_REMOTE_TOKEN_FILE` in a shared directory is still user-only — then moved
over the target with `MoveFileExW(MOVEFILE_REPLACE_EXISTING)`. If a generated token can't be published, the
endpoint is not opened (nobody could use it); with `QUAT_REMOTE_TOKEN` it opens
and warns.

**Why this matters (issue #56).** A browser may send a cross-origin `POST`
to `127.0.0.1` without a CORS preflight (`fetch(..., {mode: "no-cors"})` with a
`text/plain` body), and an HTTP request is a sequence of lines. Before this
was fixed, the request line and headers each got a parse error and the body
line ran as an RPC call on an unauthenticated connection — any web page could
clear and overwrite scenes. Now the request line closes the connection before
the body is read, and the body could not authenticate anyway.

## Methods (implemented)

Everything in the v1 contract below is implemented (`src/remote/world/`,
wired into the game by `src/app/remote_bridge.cpp`), plus:

| Method | Params | Result |
|---|---|---|
| `session.hello` | `{token}` — required first call on every connection | `{protocol, server, methods}` |
| `rpc.methods` | — | `[{name, summary, deferred, params_schema?, result_schema?}]` (schemas: game-module methods, G17.1) |
| `engine.info` | — | `{engine, frame, entities, playing, paused, editor}` |

`rpc.methods` lists every registered method with a one-line summary.
Details the contract leaves open, as implemented:

- **Entity ids** are entt identifiers including the version bits, so an id
  of a destroyed entity never refers to a later one (`not_found`).
- **Atomic edits.** `scene.create` / `scene.update` validate every component
  on a scratch copy first: any bad field fails the whole call and changes
  nothing. Edits update world transforms immediately (a following
  `scene.get` / `camera.frame` in the same frame sees them).
- **`scene.batch`**: `"@N"` is 0-based (the index in `commands`) and resolves
  to that command's `id` (or the single entry of `asset.spawn_model`'s
  `roots`); it is substituted in the top-level `entity` / `parent` params
  only. The batch's shape is validated before anything runs. `results` always
  has one entry per command; with `stop_on_error` the commands after the
  first failure are reported as `{ok:false, error:{code:-32004, message:"not
  run: ..."}}`. Batches cannot nest. A plain batch keeps the edits made
  before a failure.
- **Atomic `scene.batch`** (`atomic: true`, issue #334) is all or nothing.
  - **Allowed methods:** only the methods a scene snapshot can undo:
    `scene.create`, `scene.update`, `scene.remove_components`,
    `scene.destroy`, `scene.set_parent`, `scene.duplicate` and `scene.clear`.
    Any other method is `invalid_params` naming the command, and the batch
    always stops at the first failure.
  - **How it runs:** the engine captures the scene (the codec snapshot hooks
    of S9.7.2, as Play/Stop does) and runs the batch on a scratch copy with
    no application services. It applies the batch to the live scene only
    when every command succeeded there.
  - **On failure:** the reply is `{atomic: true, applied: false,
    failed_command, error, results}`. Successful commands read `{ok: true,
    applied: false}`, because their ids never existed.
  - **On success:** the reply is `{atomic: true, applied: true, results}`.
  - **Divergence:** should the live run still fail (it ran the same commands
    on the same state, so this means an engine bug), the snapshot restores
    the scene with its entity ids, and the reply adds `rolled_back: true`.
    The restore is exact, session state included (a playing audio preview
    keeps playing), and the scene change log goes back to its pre-batch
    state, so `events.poll` and resource subscribers see nothing of a batch
    that was not applied (and no `scene_loaded`). A committed batch reports
    its edits as usual.
  - **Cost:** an atomic batch copies the scene twice (the snapshot, then
    the scratch copy it dry-runs on) and runs its commands twice, which is
    O(scene) per batch. Prefer plain batches for bulk edits of very large
    scenes when atomicity does not matter.
  - **Play mode:** the runtime owns physics bodies there, so a divergence is
    not restored: the call fails with `failed`, saying which commands stayed
    applied.
  - **Undo:** once E1 lands, an atomic batch becomes one undo step.
- **`scene.clear`** with `keep_lights` keeps entities carrying `dir_light` or
  `point_light`, detached to the root at their world placement.
- **`scene.duplicate`** (issue #275) copies an entity and, unless
  `recursive: false`, its descendants (at most 10000) through every
  component codec's `duplicate` hook, as the editor's Duplicate does: rigid
  bodies, characters, joints and dynamic meshes get their own physics
  handles, audio sources their own sounds, replicated entities a new network
  id. The copy is named "<name> copy" (descendants keep their names) and goes
  under the source's parent unless `parent` is given (`null`: the root),
  keeping its world placement; `position` then sets its world position. The
  source tree is read before anything is created, so a parent inside the
  source's own subtree is fine. A joint whose `target` is in the copied
  tree (a door hinged to its frame, a chain) is retargeted to the copy of
  that entity; joints to entities outside the tree (a wall) keep their
  target. Allowed in `scene.batch` (`"@N"`).
- **`environment.get`**: `sun` is `null` when the scene has no directional
  light (`environment.set {sun}` then creates one named `sun`); `clouds` is
  `null` when the engine has no renderer settings (tests, headless tools). The
  clouds are the `clouds` group of the render settings (same fields, ranges
  and errors as `render.settings.*`).
  `atmosphere` and `fog` (R27.4) are likewise the render settings' groups of
  those names: the air's medium (Rayleigh and Mie density and scale height,
  Mie anisotropy, ozone, the world origin's altitude, aerial perspective on
  or off) and the exponential height fog. `environment.set` decodes every
  group before changing anything; an out-of-range or unknown field is an
  `invalid_params` error naming it, and nothing changes.
  `sun.color` accepts linear `[r,g,b]` (may exceed 1) or `"#rrggbb"`.
- **HDRI environment** (R21): `environment.set {sky: "hdri", hdri: {path}}`
  loads a Radiance `.hdr` panorama. The path is project-relative and checked
  against the texture limits before decoding. A failed load changes nothing
  and returns the decoder's error. `hdri.path` of `""` (or `null`) clears it.
  `hdri.{intensity, rotation_deg, sun}` and `sky` are the render settings'
  `environment` group (`hdri_intensity`, `hdri_rotation_deg`, `hdri_sun`,
  `source`). With `sun` on, the panorama's sun drives the shadowed
  directional light instead of the scene's `dir_light` (and instead of the
  world clock's sun: see "Who owns the sun" below). Scene files save the
  path under `"environment": {"hdri": ...}`. `environment.get` reports
  `hdri: {path, loaded, width, height, sun_found, error?, intensity,
  rotation_deg, sun}` and `sky`.
- **Camera angles**: `yaw_deg` is the heading in the XZ plane from +X toward
  +Z (forward = `(cos p cos y, sin p, cos p sin y)`), `pitch_deg` is positive
  looking up, clamped to ±89. `camera.set` takes `look_at` *or*
  yaw/pitch. `camera.frame` keeps the heading, looks down at least 20° and
  backs off until the bounding sphere of what the entity (and its children)
  draws fits the vertical field of view.
- **Clip planes** (issue #37). The view camera's planes are derived from the
  scene every frame (`engine/scene/view_clip.hpp`): the far plane reaches the
  farthest corner of the drawables' bounds (refreshed twice a second) and of
  the terrain — the whole streaming window around the camera, or the single
  tile — plus 10%, within [500 m, 200 km]; the near plane is far / 50000
  within [0.1, 2] m, which bounds the far/near ratio of the standard-Z D32F
  depth buffer. `camera.set` `near` (0.001..10000) / `far` (1..1000000)
  override either plane; `null` returns it to the derived value; `near_auto` /
  `far_auto` report which are derived. Builds without the editor apply them
  to the camera entity the fly camera drives.
- **Cuts.** `camera.set` `cut: true` marks the move as a teleport: the frame
  restarts temporal history (TAA) instead of blending across the jump;
  `false` is continuous motion (a fly-through of many small calls). Without
  `cut`, a move is a cut when the camera jumps more than 10% of the far plane,
  turns more than 30° or changes its field of view by more than 30°.
  `camera.frame` is always a cut. The flag reaches the frame loop as
  `FrameInputs::camera_cut`, which invalidates the TAA history.
- **A game that owns its camera** (issue #179, `src/app/view_owner.hpp`): in
  builds without the editor, while a game's own camera is the view (a game
  project, or a camera with a script, camera rig, follow rig or parent), `camera.set` and
  `camera.frame` fail with `unavailable` and change nothing, and `camera.get`
  reports that camera (its pose, lens and authored clip planes). Run with
  `QUAT_FREE_CAMERA=1` (or `"debug_free_camera": true` in `game.json`) to fly
  a debug view, or pass a `camera` to `render.screenshot`.
- **Camera lens** (R20): the view's physical lens — `aperture_f` [0.7, 64],
  `shutter_s` [1/16000, 30] s, `iso` [25, 409600], `sensor_height_mm`
  [1, 100], `focal_length_mm` 0 or [1, 2000] (0 = `fov_deg` applies; otherwise it
  sets the field of view from the sensor) and `focus_distance_m`
  [0.05, 100000]. It drives depth of field (`dof`), the motion-blur shutter
  and, with `exposure.physical`, the exposure. In the editor it belongs to
  the fly camera (Renderer panel, "View camera lens"); in play through a
  scene camera, and in non-editor builds, the active `camera` component's
  lens fields are used.
- **`render.screenshot`** captures the scene view (the editor viewport
  without UI, else the window), copied on the GPU into a per-frame readback
  buffer that is read after that frame's fence — no stall — then downscaled
  (area filter in linear light) and PNG-encoded off the main thread. At most
  8 may be in flight.
- **Screenshots from an explicit camera** (issue #41). `render.screenshot
  {camera:{...}}` takes the `camera.set` placement fields (`position`,
  `look_at` | `yaw_deg`/`pitch_deg`, `fov_deg`, `near`, `far`; omitted ones
  keep the viewport camera's values) or `frame` (an entity to fit in view, as
  `camera.frame` does). The application renders the next frame from that
  camera (`RemoteBridge::screenshot_view()`), captures exactly that frame and
  goes back to the viewport camera: the viewport camera's state is never
  written, so `camera.get` is unchanged. The renderer has one view, so this
  is a one-frame camera swap rather than a second view: the viewport shows
  the shot for one frame, TAA history restarts on the shot frame and the
  frame after it (both are cuts), auto-exposure keeps adapting to the
  viewport, and terrain keeps streaming around the viewport camera (a shot
  far from it may show missing tiles). Shots with different cameras take a
  frame each; the oldest goes first.
- **Paths** (`scene.save/load`, `asset.spawn_model`) must be relative to the
  project root; absolute paths, `..` escapes and symlinks leading out are
  refused. `scene.save` writes only `.json` and refuses to overwrite a file
  that is not a scene file; save and load refuse while playing. The buffer
  and image files a glTF names (`uri`) must also stay in the project: a
  spawned or scene-loaded model fails with `glTF buffers[i]` / `images[i]`
  and the URI when one is absolute or leads out of the project (`..`, a
  symlink) (#363); `../Textures/x.png` from a sibling folder in the project
  is fine. quat-cook and the path-only SDK loaders confine to the game
  project holding the file (its `game.json`), else its own folder;
  quat-cook's `--asset-root` widens that.
- **Prefabs (ROADMAP E3.1, `design/prefabs.md`).** A prefab is a `*.prefab.json` asset
  (kind `prefab`, with a `.meta` and a GUID): a tree of nodes with stable 8-hex ids (each a
  component node `{id, parent, name, components}` or an instance node of another prefab
  `{id, parent, name, prefab, overrides?, added?, removed?, transform?}`), or a **variant**:
  `{base, overrides?, added?, removed?}`. Caps: 4 MiB, 100 000 nodes, 64 parent levels, 8
  levels of nesting and variant bases. `prefab.read {prefab, resolved? = false}` answers
  `{guid, path, variant, document, base?, chain: [{guid, path}], diagnostics?, resolved?}`
  (`prefab` is a path, `"guid:<hex>"` or `{guid, path}`; the GUID wins over a stale path;
  `resolved` flattens nested prefabs and bases into `{nodes: [{path, parent?, name,
  components, origin}], node_count, hash}`; node **paths**: the root is `""`, a child its id,
  a node inside a nested prefab `"<instance id>/<inner id>"`). `prefab.create_variant {base,
  path, overrides?: {overrides?, added?, removed?}}` writes a variant and its `.meta`
  (`{guid, path, base}`); the patch is resolved against the base first and nothing is written
  for one that does not apply. A component delta merges objects field by field; arrays and
  scalars replace (whole-array replace, design §13 Q5). An override on a node, component or
  field the base lacks is kept and reported as an orphan in `diagnostics`. quat-mcp:
  `prefab_read`, `prefab_create_variant`; Lua: `prefabs.read`, `prefabs.create_variant`
  (writes project files: not in a packaged player). `quat-pack` follows prefab references
  (nested prefabs, variant bases, asset references in component bodies and patches).
- **Asset database (ROADMAP E2.1, [`design/asset-db.md`](design/asset-db.md)).**
  An asset is a file plus a `<file>.meta` sidecar holding a 128-bit **GUID**
  (32 lowercase hex digits), the kind and import settings; the GUID survives
  rename and move. `asset.info {path | guid}` answers `{guid, path, kind,
  managed, import, folder?, warnings?}` (a file with no `.meta` is
  `{managed: false, guid: null}`; reading never writes). `asset.mint {path}`
  writes the `.meta` (`{guid, path, kind, created}`, idempotent; a folder
  with a `<folder>.meta` is an asset folder). `asset.resolve {refs}` turns
  references (`"assets/a.png"`, `"guid:<hex>"` or `{guid?, path?}`) into
  `{guid, path, state: ok | stale_hint | missing, managed, kind?}`: the GUID
  wins, a path hint that no longer matches is `stale_hint` with the current
  path, and an unknown asset is `missing`. `asset.list` rows carry `guid`
  when the asset has a `.meta`. Each call re-scans the asset folders and **writes nothing** (no `.meta`, no
  `.quat/assetdb.cache`; only `asset.mint` writes). A GUID found on two assets
  (a copied file brings its `.meta`) stays with the asset at the path the cache
  knew, else the earliest path in byte order (so after a lost cache the copy
  may be the one that keeps it; file mtimes are no tiebreak, git resets them);
  the other is reported under a deterministic provisional GUID with a warning,
  and `asset.mint` on it stores a fresh one. Paths that differ only in case
  are an error for the later one. Broken metas (truncated, bad GUID, unknown key, kind that does not
  match the extension, over 64 KiB, a link out of the project) are reported
  in `warnings` and never overwritten. The same calls are the quat-mcp tools
  `asset_info`, `asset_mint`, `asset_resolve` and the Lua `assets` table.
  **Moving and deleting (E2.5).** `asset.move {from, to}` moves or renames a
  file or folder (`{moved: [{guid?, from, to}], moved_total}`): each file and
  its `.meta` travel together, both or neither (a failure puts back what was
  moved), and since scenes hold GUIDs nothing else is rewritten. A file keeps
  its kind (the extension), nothing is overwritten, and a `.gltf` that names
  external buffers or images cannot leave their folder (move the folder).
  Within a session an old path still resolves to the moved asset
  (`stale_hint`), so a scene loaded before the move saves its GUID.
  `asset.duplicate {from, to}` copies with fresh GUIDs and the same import
  settings (`{created: [...]}`). `asset.delete {path | guid, force?}` refuses
  while scenes or scripts reference the asset and answers `{deleted: false,
  referenced_by: {scenes: [{scene, sites}], scripts}}` with nothing touched;
  `force: true` deletes anyway (`{deleted: true, assets, trash}`). Deleted files
  wait in `.quat/trash/<trash>/` until the engine next starts (they feed the
  editor's undo). quat-mcp: `asset_move` and `asset_delete` are destroy-class
  tools, `asset_duplicate` a write; Lua: `assets.move`, `assets.duplicate`,
  `assets.delete`. The editor's asset browser offers the same as undoable
  steps ([`editor-ux.md`](editor-ux.md)).
  **Import settings (E2.4).** The `.meta`'s `import` holds per-kind overrides of
  defaults (only keys that differ are stored); `asset.info` also answers
  `settings` (every setting, defaults filled in) and, for a model, `cook`
  (`uncooked | cooked | stale`) and `stale`. `asset.set_import {path | guid,
  import, recook?}` replaces the overrides (`{}` restores the defaults) and
  answers `{guid, path, kind, import, changed, settings, cook?, stale, job?}`;
  unknown keys and bad values are errors naming the field and the known keys,
  and kinds without settings accept only `{}`. Texture: `color_space`
  (srgb/linear/normal), `normal_layout` (xy/rgb), `mips`, `max_size`, `codec`
  (etc1s/uastc). Model: `scale`, `up_axis` (y/z), `simplify`, `lods`,
  `lod_ratio`, `blend_to_mask` ("off" or a cutoff), `colliders`
  (none/convex/mesh). HDRI: `max_width`, `extract_sun`. Audio: `stream`
  (auto/always/never), `loop`, `gain_db`. Models cook with these settings
  (`quat-cook --project`, `quat-pack`); `stale` means the file under
  `cooked/` no longer matches the source or the settings. `recook: true`
  starts the re-cook as a job (`quat-cook` found by `QUAT_COOK`, beside the
  engine or on PATH) and `asset.cook_job {id?, cancel?}` reports on it
  (`running | done | failed | cancelled`). Quat-mcp: `asset_set_import`,
  `asset_cook_job`; Lua: `assets.set_import`, `assets.cook_job`.
  `asset.references {path | guid}` lists the scene fields (by entity and field)
  and scripts that name an asset; `asset.migrate {dry_run? = true}` gives every
  asset a `.meta` and rewrites scene files to format 3 (the `quat-assets
  migrate [--check]` command line does the same; `--check` exits 1 while
  anything would change, for CI), leaving scripts' string paths alone.
  **Identity in the engine (E2.2):** the asset manager keys a loaded asset by
  the hash of its GUID (`#sub` for a glTF's parts), so a move or rename keeps
  its id and cache slot; files without a `.meta` and generated keys
  (`dynamic/<id>#<version>`) keep the path hash. The engine's own `assets/`
  carries committed `.meta` files with fixed GUIDs (frozen; new assets get one
  from `scripts/gen-builtin-asset-metas.py`), scanned read-only next to the
  project's: a project asset at a built-in's path shadows it, and a GUID used
  by both a project asset and a built-in is an error naming both files (the
  built-in is left out).
  **Scene references (E2.3).** A component field that names an asset
  (`mesh.gltf`, `model_node.gltf`, `instanced_mesh.gltf`, `audio_source.clip`,
  `decal` maps, `particle_emitter.texture`, `terrain` layer texture sets,
  `script.path`, a scene's `environment.hdri`) reads a path string,
  `"guid:<hex>"` or `{"guid": "<hex>", "path": "<path>"}`. Scene files are
  written as **format 3** with `{guid, path}` for every asset that has a
  `.meta` (a bare path for one that has none; versions 1 and 2 still load), and
  saving rewrites each path hint to the asset's current path, so moving or
  renaming a file costs no scene edit. On load the GUID wins; a stale hint is
  followed and reported once per asset in `scene.load`'s `warnings` (naming the
  entity and field); a GUID no asset has keeps its hint, the default asset
  draws, and the warning says so. Remote edits (`scene.create` / `update`) read
  the same forms but `scene.get` keeps returning plain paths. (`anim_state_machine`
  states name clips of the entity's animator, not asset files.)
- **`asset.list_models`** lists `.gltf`/`.glb` under `assets/`.
  **`asset.list`** (issue #278) lists every kind of asset under the asset
  folders (`assets`, `sample-assets`, `scenes`; `under` picks one folder of
  the project, confined like other paths), sorted by path. The kind comes
  from the extension table the editor's asset browser uses
  (`engine/asset/asset_kind.hpp`), refined by content: a `.json` holding
  `{"entities": [...]}` is a `scene`, other JSON is `data`; each glTF reports
  its `animations` count and is an `animation` when it has animations and no
  meshes. `kind: "model"` returns every glTF, `kind: "animation"` every glTF
  with an animation. `glob` matches file names when it has no `/`, else
  project-relative paths (`*` and `?` within a folder, `**` across, `**/`
  also matching no folder). Hidden entries and symlinks leading out of the
  project are skipped. The content checks run on the frame thread, so they
  are bounded: each reads at most the first 1 MiB of a file (a .glb's JSON
  chunk) with a SAX parse that stops once the answer is known, and one call
  reads at most 32 MiB in all; a file the check cannot settle keeps its
  extension kind (`data`, `model` without `animations`) and is counted in
  `unchecked`. Matches are taken in path order, so a `truncated` listing
  (more than `limit` matched, or the walk hit 200000 entries) is the first
  `limit` by path on every machine.
- **`input.inject_device`** (issue #276) drives the raw device state that
  scripts read (`input.key`, `input.mouse_delta`, `input.gamepad_axis`, ...)
  and the action bindings evaluate. `keyboard` takes a `key` name; `mouse` a
  `button` (left, middle, right, x1, x2) or an `axis`: `delta` ([dx, dy]
  added each frame), `position` ([x, y] window coordinates) or `wheel`
  (steps per frame); `gamepad` a `button` or an `axis` (sticks in [-1, 1],
  triggers in [0, 1]) and reads as connected while injected. Buttons and
  keys take `value` true (held, the default) or false (held released,
  overriding the real device). The frame overlays the injection on the
  sampled state after remote requests and before actions and scripts, and
  the state's previous-frame copy keeps it, so the first frame reads
  "pressed", later ones held and the frame after the last "released" — as
  for real input. Re-injecting the same key or axis replaces it; `clear`
  drops every injection (of one `device` when given) and the next frame
  reads the real devices. While a keyboard (mouse) injection is live the
  frame's `keyboard_blocked` (`pointer_blocked`) is cleared, so editor UI
  focus does not swallow it. Names are those of [`input.md`](input.md).
  **`asset.spawn_model`**: a model with several root nodes is grouped under a
  new entity (named `name`, else the file stem) when it is animated or when
  `name`, `parent` or `components` are given, so they apply to the model as a
  whole. An animated model has one `animator`, on its root: it plays the
  clips on every skin and every animated node of the model (rigid parts,
  bones that carry attachments), and the result names it (`animator`) and
  its `clips`.
- **`sim.play` / `sim.stop`** toggle play mode (the transition runs later
  that frame), in the editor and in the non-editor game alike (which starts
  playing for a `QUAT_SCENE` / `QUAT_PLAY` run); `unavailable` in the physics
  / character demo modes, which own their physics world. `scene.save` /
  `scene.load` are refused (`failed`) while playing.
- **Terrain material** (R26.1): `scene.update` with `{"terrain": {"material":
  "alpine"}}` switches the ground to a preset; an object (`preset`,
  `blend_depth`, `triplanar_slope`, `stochastic`, `macro_*`, `far_*`,
  `layers` with texture set, tint, tiling and slope / altitude / concavity /
  flow / paint rules) tweaks it. Shading only: nothing regenerates. Errors
  name the field (`terrain.material: layers[1].texture: expected one of
  ...`). The full field list is in quat-mcp's `components.md`.
- **Terrain queries** (issue #39) use the terrain the runtime drives: the
  first entity with a `terrain` component. The runtime samples its tiles
  relative to the terrain's anchor; `world.ground_height` places the anchor
  from the entity's current world transform, so a command later in a
  `scene.batch` sees an earlier move of the terrain (or of a parent). A shape
  edit not yet picked up by the runtime (`regenerate` pending) answers null
  heights with `generating: true` rather than stale ones. Without a terrain
  entity it is `not_found`. **`terrain.status`** tells a client when it can
  place objects or take screenshots: `generating` is true while a tile is
  being generated or uploaded, or the streaming window (`tiles_wanted` =
  (2·`stream_radius`+1)²) is not full; `bounds` covers the loaded tiles.
- **Bounds** (issue #40). `world_bounds` (`{min, max}` or null) is the
  world-space AABB around what the entity and its descendants draw: mesh
  bounds (skinned meshes through their armature), primitives (their unit
  shape before the mesh resolves), every instance of an instanced mesh, and
  the loaded tiles for the terrain entity — each box transformed exactly
  (`engine/scene/bounds.hpp`) through world matrices composed from the local
  transforms, so batch edits count. `local_bounds` (scene.get) is the same
  box in the entity's own frame, terrain excluded: a model's size and where
  its origin sits. Null while nothing draws (lights, empties, a model whose
  mesh is still loading).
- **`world.place_on_ground`** moves the entity (with its subtree) to `at`
  if given, then — with `align_to_normal` — rotates it about its origin so
  its up axis turns toward the surface normal under its bounds' centre (at
  most `max_tilt_deg`; idempotent, the heading is kept), then translates it
  vertically: upright, the bounds' bottom rests on the surfaces sampled at a
  3×3 grid over the footprint (the lowest ground sample or the highest object
  sample, whichever is higher); aligned, the bottom centre of `local_bounds`
  rests on the surface under it. `offset` is added along world up. Surfaces:
  the terrain (analytic heights, normal by central differences) and, below
  the top of the entity's bounds, other entities' non-sensor colliders —
  analytically in edit mode (box, sphere, capsule, with world scale baked in
  as the physics system builds them), or the running physics world's bodies
  and characters in play mode (ownerless bodies such as streamed terrain
  count as ground). The entity's own colliders are skipped. Nothing below is
  `failed`; placing the terrain (or an ancestor of it) is `invalid_params`.
  A failure restores the entity's transform (`at` and the tilt included).
  While a single terrain tile regenerates its old heights are not used
  (`world.ground_height` answers null, placement on it fails). Known gaps
  while a physics world runs: colliders created earlier in the same batch
  are not bodies yet (only the physics world is consulted), and a placed
  dynamic body is pulled back by the simulation.

## Methods (v1 contract, ROADMAP A2/A3)

This is the agreed contract between the engine (`src/remote/`) and the MCP
server (`tools/quat-mcp`). Change it here first if either side needs a
change.

**Entity references.** Wherever a parameter is called `entity` or `parent`
it accepts the entity's integer `id` (as returned by the engine) or a string
name, which must match exactly one entity (otherwise `not_found` or
`invalid_params` listing the ambiguity). `parent: null` means "root".

**Components** are JSON objects keyed by the component names of the shared
codec (`engine/scene/component_json.hpp`): `transform` (`position`,
`rotation` in Euler degrees YXZ, `scale` number or `[x,y,z]`, `look_at`),
`primitive` (`shape`: cube/sphere/plane/cylinder/cone/capsule, `color`
`"#rrggbb"` or linear `[r,g,b,a]`, `metallic`, `roughness`, `emissive_nits`
(emitted luminance, linear `[r,g,b]` in cd/m²), `shader`: a material shader name or `"standard"`, `shader_params`: up to 8
numbers — see [Material shaders](#material-shaders-roadmap-a6)),
`instanced_mesh` (many copies of one model in one entity, drawn instanced:
`gltf` path relative to the project root + optional `node`, or — with `gltf`
empty — the `primitive` fields `shape` / `color` / `metallic` / `roughness` /
`emissive_nits`; `cast_shadows`; `shadow_distance` (metres from the camera
beyond which placements cast no sun shadow, fading out with a dither over
its last 10 %, at least 1 m; 0 = no limit); `lod_bias` [-8, 8]
(level-of-detail bias: each unit halves the projected size the selection
sees, positive = coarser sooner; render settings `lod`); `wind_scale` [0, 4]
(R14.2: scale on how far the model's foliage bends in the weather's wind,
default 1, 0 = still; render settings `foliage`); `instances`: `[{position, rotation (Euler degrees
YXZ), scale (number or [x,y,z])}, ...]` or bare `[x,y,z]` positions, at most
100000, entity-local; read-only `instance_count`. `instances` is omitted —
and cannot be written — while a `scatter` generates them),
`scatter` (seeded placement of the instanced mesh on the terrain around the
entity: `seed`, `area` rect/circle, `size` [x,z] m, `radius` m, `density`
per m², `min_spacing` m, `pattern` poisson/jittered_grid, `scale` [min,max],
`random_yaw`, `align_to_normal` 0..1, `base_offset` (× scale, 0.5 seats a
unit primitive), `mirror` 0..1 (fraction of placements mirrored), `slope`
[min,max] degrees, `height` [min,max] m,
`max_instances`; regenerates when these, the entity position or the terrain
change; removing it keeps the placements),
`material` (per-entity overrides of the PBR factors the entity's material is
drawn with — see "Look tuning" below; `null` drops one override),
`grass` (GPU grass around the camera, one field per scene — the first
`grass` entity's: `seed`, `density` blades per m² (0..1000), `radius` m
(0..500), `blade_height` / `blade_width` [min,max] m, `base_color` /
`tip_color` `"#rrggbb"` or linear `[r,g,b]`, `wind_strength` 0..4,
`wind_direction` [x,z] (normalised; superseded by the `weather` wind
while the scene has weather), `wind_frequency` Hz 0..10, `slope`
[min,max] degrees, `height` [min,max] ground height m, `terrain_only` (false:
also flat ground at `ground_y` where no terrain is loaded), `lod_start`
0..1 × radius where blades start thinning, `far_density` 0..1 kept at the
radius, `min_blade_px` 0..8 projected width below which blades thin out and
widen (0 = off); grass v2 look: `clump_size` m 0..8 (0 = no clumps),
`clump_strength` 0..0.9, `color_variation` 0..1, `dry_color`, `dry_fraction`
0..1, `root_tint` 0..1, `translucency` 0..1, `receive_decals` (bool, default true: decals paint the blades standing in their box; false: only the ground, R24.3), `ground_cover_color`, `ground_cover` 0..1 near the
camera and `far_ground_cover` 0..1 from the thinning start outwards; seasons
(R25.2, while the scene has a `season`): `season_dryness` [spring, summer,
autumn, winter] 0..1 (how far the field has dried at the middle of each
season: the dry share of clumps rises toward 1), `spring_freshness` 0..1
(lighter, fresher spring growth)),
`weather` (the scene's weather, one entity at most — see "Weather" below),
`point_light` (`color` tint, `radius` m, `lumens`: luminous power, ~800 for a
60 W-equivalent bulb; it replaced the unitless `intensity` in R22.2.1),
`dir_light`, `camera`, `collider`, `rigidbody`, `character`,
`nav_agent`, `behavior`, `patrol`, `terrain` (only an edit that changes the
generated heights — `seed`, `resolution`, `tile_size`, `height`, `octaves`,
`warp`, `erosion`, `droplets`, `erosion_steps`, `erosion_relax` — regenerates it; `snowline` is
shading, `stream_radius` resizes the streaming window keeping loaded tiles,
`gpu` picks the generator of the next tile), `net_replicated`,
`fog_volume` (a local fog volume placed by the transform: `shape` box/ellipsoid,
`density` 0..1 /m, `albedo`, `edge_fade` 0..1, `height_falloff` 0..20),
`decal` (a deferred box-projected decal placed by the transform; see "Decals" below),
`ocean` (the scene's FFT ocean, one per scene; see "Ocean" below),
`buoyancy` (floats the entity's dynamic rigid body on the ocean; see "Ocean"
below: `hull` collider/box, `half_extents` (the box hull), `resolution_m`
0.02..50, `volume_scale` 0..4, `pressure_drag` / `suction_drag` /
`skin_friction` 0..10, `added_mass` 0..2, `linear_drag` / `angular_drag`
0..50 /s, `wave_relative` (drag through the waves' moving water), `slamming`
0..4 and `slam_accel_max` 1..10000 m/s²),
`audio_source` (`clip`: a project-relative file — absolute paths, `..`
escapes, symlinks leading out of the project and non-regular files are
refused, and clips decoded into memory (sfx/ui) are capped at 64 MiB;
`bus`: master/music/sfx/ui/ambience, `volume`,
`pitch`, `loop`, `play_on_start`, `spatial`, `min_distance`, `max_distance`,
`rolloff`, `doppler`, plus write-only `command`: play/stop/pause/resume and
read-only `state`: `{playing, paused, position_s}` — reported by `scene.get`,
ignored when written, left out of scene files),
`audio_listener` (`active`), `visibility` (`visible`, `enabled`, inherited by the entity's children; absent means both true; set it with `scene.update`, no extra method. The flags are recorded now; the draw paths and the simulation honour them in the E8.4b2 / b3 follow-ups, so setting them does not yet change what is rendered), `script` (`path` relative to `assets/scripts/`,
`enabled`, `properties`: `{name: number | bool | string | [x,y,z]}`, merged
per name, `null` removes one; see [scripting.md](scripting.md)), `animator`
(edit only, on an animated model's root: `clip` switches by name among
read-only `clips`, `blend` inertialize/crossfade, `blend_time`, `time`,
`speed`, `looping`), `foot_ik` (on a skinned entity or the model root:
`enabled`, `pelvis` / `left_foot` / `right_foot` joint names, empty = auto,
`ray_up`, `ray_down`, `max_adjust`, `max_foot_angle`, `smoothing`), `mesh`
(read only), `model_node` (read only: `gltf`, `node`, `model_root`, the
glTF node an entity was spawned from), `morph_weights` (`weights`: one per
morph target of the entity's mesh, in [-100, 100]; on a spawned glTF
primitive with targets, from the file's defaults; a clip with weights
channels drives it, so set it on models that are not playing one). Updates merge: omitted fields keep their
values. Unknown fields are errors (they name the known fields).

| Method | Params | Result |
|---|---|---|
| `scene.components` | — | `[{name, summary, addable, writable, schema?}]` (`schema`: the JSON Schema of field-table components, e.g. game modules', G17.1) |
| `scene.list` | `{name_contains?, component?, limit?=100, offset?=0}` | `{total, entities:[{id, name, parent, components:[names], world_position, world_bounds}]}` |
| `scene.query` | `{all?, any?, none?, name?, name_contains?, where?, near?, box?, sort?, cursor? \| offset?, limit?=100, fields?, components?}` — see [Entity queries](#entity-queries-a142) | `{total, scanned, next_cursor, next_offset, entities:[{id, name, world_position, distance?, components?, values?}], warnings?}` |
| `scene.get` | `{entity}` | `{id, name, parent, children:[ids], world_bounds, local_bounds, components:{...}}` |
| `scene.create` | `{name?, parent?, components?:{...}}` | `{id, name}` |
| `scene.update` | `{entity, name?, components?:{...}}` | `{id}`. A `transform` edit also moves the entity's (and its subtree's) rigid bodies and character controllers there whenever a physics world runs (play mode, physics demos), as Lua's `e:set_position` does; so do `world.place_on_ground` and `scene.set_parent {keep_world: false}` (#305) |
| `scene.remove_components` | `{entity, components:[names]}` | `{removed:[names]}` |
| `scene.destroy` | `{entity}` (recursive) | `{destroyed: n}` |
| `scene.set_parent` | `{entity, parent, keep_world?=true}` | `{id}` |
| `scene.duplicate` | `{entity, parent? (null = root), name?, position?: [x,y,z] (world), recursive?=true}` | `{id, name, ids}` — `ids` lists every copy, the root first, then breadth-first |
| `scene.clear` | `{keep_lights?=true}` | `{destroyed: n}` |
| `scene.batch` | `{commands:[{method, params}], stop_on_error?=true, atomic?=false}` | `{results:[{ok:true, result} \| {ok:false, error:{code,message}}]}` — a string `"@N"` in an `entity`/`parent` field means the `id` returned by command N of this batch. Deferred methods cannot be batched. `atomic` adds `{atomic, applied, failed_command?, error?, rolled_back?}` (see above). |
| `environment.get` | — | `{sun:{azimuth_deg, elevation_deg, intensity, color, source, driven_by_clock}, clouds:{enabled, coverage, density, bottom_km, thickness_km, size_km, detail, wind_speed, wind_dir_deg, shadows}, atmosphere:{aerial_perspective, rayleigh_density, rayleigh_scale_height_km, mie_density, mie_scale_height_km, mie_anisotropy, ozone_density, ground_albedo_r, ground_albedo_g, ground_albedo_b, world_origin_altitude_m}, fog:{enabled, density, height_falloff, base_height_m, albedo, anisotropy, max_distance_m}, sky, hdri:{path, loaded, width, height, sun_found, error?, intensity, rotation_deg, sun}}` |
| `environment.set` | same shape, every field optional; `sky: "procedural" \| "hdri"`, `hdri.path` loads a file | `environment.get` result |
| `world.ground_height` | `{points:[[x,z],...]}` (≤ 1024) | `{heights:[y \| null], generating}` — null where no tile is loaded; `not_found` without terrain |
| `terrain.status` | — | `{present, entity, streaming, generating, tiles_loaded, tiles_wanted, anchor, tile_size, bounds:{min,max} \| null}` (`{present:false}` without terrain) |
| `net.status` | — | `{role: "offline" \| "host" \| "client", character: id \| null}` plus, host: `{peers, authenticated, player_owner: client id \| null}` (null: the host plays the character); client: `{in_session, end_reason, end_reason_name \| null, replicated_targets}`. The networked session started by `QUAT_HOST` / `QUAT_JOIN` (see README "Networking") |
| `terrain.get` / `terrain.set` | — / `{fields}` | see [Terrain shape](#terrain-shape-roadmap-r261) |
| `terrain.texture_sets` | — | `{builtin:[names], project:[{name, builtin, state, error?}]}`; see [Terrain shape](#terrain-shape-roadmap-r261) |
| `world.place_on_ground` | `{entity, at?:[x,z], align_to_normal?=false, max_tilt_deg?=30, offset?=0}` | `{id, position, world_bounds, moved_y, tilt_deg, surface:{kind, entity, y, normal} \| null}` |
| `camera.get` | — | `{position, yaw_deg, pitch_deg, fov_deg, near, far, near_auto, far_auto, lens: {aperture_f, shutter_s, iso, sensor_height_mm, focal_length_mm, focus_distance_m}}` |
| `camera.set` | `{position?, look_at?, yaw_deg?, pitch_deg?, fov_deg?, near?, far?, cut?, lens?}` (`lens` merges: omitted fields keep their values) | `camera.get` result |
| `camera.frame` | `{entity?}` (whole scene when omitted) | `camera.get` result |
| `camera.rig.get` | `{entity?}` (the active camera's rig, or the only one) | `{entity, camera_rig:{...targets, limits, bounds, current:{focus, yaw_deg, pitch_deg, distance, eye}}, camera_rig_input?}` — see [`camera-rig.md`](camera-rig.md) |
| `camera.rig.set` | `{entity?, immediate?=false, ...camera_rig fields}` | `camera.rig.get` result; `immediate` snaps the damped pose and places the entity |
| `camera.rig.frame` | `{entity?, target?, margin?=0.1, immediate?=false}` | `camera.rig.get` result: focus at the content's centre, distance (and pitch) fitted at the rig's yaw |
| `camera.follow.get` | `{entity?}` (the active camera's follow rig, or the only one) | `{entity, follow_rig:{target, ...framing, targets, limits, half-lives, look-ahead, collision, target_entity, current:{pivot, yaw_deg, pitch_deg, distance, shoulder, eye, aim, collision_distance, blocked}}, follow_rig_input?}` — see [`follow-rig.md`](follow-rig.md) |
| `camera.follow.set` | `{entity?, immediate?=false, input?:{follow_rig_input fields}, ...follow_rig fields}` (adds a rig to `entity` when it has none; `target` is a unique name or an id) | `camera.follow.get` result; `immediate` cuts to the pose (collision included) and places the camera |
| `camera.active.get` | — | `{entity \| null, name, view, viewing, playing}`: the scene's active (game) camera; `view` is the editor's *Game camera* box (true without the editor); `viewing` is true when the view renders through the active camera now |
| `camera.active.set` | `{entity?, view?}` (at least one) | `camera.active.get` result. `entity` makes that camera the active one (as Lua `camera.set_active`); `view: true` makes the editor's Play view, and so `render.screenshot`, look through it (`false` fails without the editor, whose view always follows the game) |
| `spline.get` | `{entity}` | `{entity, spline:{kind, closed, follow_ground, ground_offset, network, id, points}, valid, length, segments, bounds:{min,max}}` (`error` instead when invalid) — see [`splines.md`](splines.md) |
| `spline.set` | `{entity, kind?, points?, closed?, follow_ground?, ground_offset?, network?, id?}` (adds the spline when absent; `points` replaces all; validated whole) | `spline.get` result |
| `spline.sample` | `{entity, spacing?=1, phase?=0, fit_to_ends?=false, frames?: "up_locked" \| "rotation_minimising", ground?}` (at most 4096 samples) | `{entity, length, samples:[{position, tangent, width, height, tags, distance, up?, right?}], missing_ground}`; `unavailable` when draping without terrain |
| `spline.closest` | `{entity, point:[x,y,z], xz?=false}` | `{param, distance, position, tangent, width, gap, length}` |
| `spline.crossings` | `{entity, other?}` (self-crossings without `other`) | `{crossings:[{param_a, param_b, position_a, position_b}]}` (XZ) |
| `spline.offset` | `{entity, distance?, width_factor?, spacing?=0.25, trim?=true}` | `{closed, points:[[x,y,z]]}` |
| `spline.network` | `{network, snap_radius?=0.25, straight_deg?=15}` | `{network, nodes:[{id, kind, position, ends:[{edge, at_start, direction:[x,z]}]}], edges:[{id, entity, spline_id, t0, t1, length, from, to}]}`; ids are 16 hex digits |
| `spline.fit` | `{points:[[x,y,z] \| {position, straight?}], entity?, output?: "catmull_rom" \| "cubic_bezier", fit_tolerance?=0.1, jitter_tolerance?=0.05, sample_spacing?=0.25, corner_cos?=0.5, close_radius?=0.75, min_length?=0.25, width?=1, ground?=false}` | `{spline, closed, pieces}`, or with `entity` (written there, entity-local; network / id kept) the `spline.get` result plus `pieces` |
| `scatter.stroke` | `{entity, centre:[x,z] (world), op?: "add" \| "erase", radius?=2, density?=0.5, strength?=1, seed?}` (adds a `scatter_brush` when absent; the centre is stored relative to the entity) | `{entity, strokes, seed}` — see [`scatter.md`](scatter.md) |
| `scatter.undo` | `{entity, count?=1}` | `{entity, removed, strokes}` |
| `scatter.info` | `{entity}` | `{entity, instances, generation, from_scatter, after_brush, masks, strokes, recent_strokes?, warning?}` (the last frame's generation) |
| `biome.status` | `{}` | `{active, jobs, placed, dropped, instances, chunks, budget_chunks, chunk_instances, counting, writing, arena_capacity, arena_limit, arena_error?, arena_used, arena_waiting, unresolved, wind_records, wind_dropped}`: the GPU biome placement around the camera (R14.4: 128 m block × recipe jobs within each recipe's `range`; `dropped` is over the instance or draw-arena budget); the draw arena's records (placements × model parts) used and its capacity (render setting `biome.arena_instances`, clamped to the device's `arena_limit`; `arena_error` when it could not be allocated, capacity 0 until a retry succeeds), placed jobs waiting for arena space, enabled recipes whose model has no drawable parts, bending records whose wind was evaluated this frame (`wind_records`), and bending recipe parts left still over the per-frame wind budget (`wind_dropped`) |
| `biome.preview` | `{entity?, recipe? (index or name), region?: {min: [x, z], max: [x, z]}, samples?=32 (≤ 512)}` | `{entity, seed, tiles, area_m2, kept, recipes: [{index, name, enabled, candidates, kept, suppressed, pending, per_hectare}], samples: [{recipe, position, rotation, scale}], warning?}`: the CPU reference placement of a `biome` (ROADMAP R14.4) over the resident terrain tiles. `suppressed`: cleared by a higher-priority recipe's clearance; `pending`: a competitor stands on a tile that is not resident. Refused above about 2^20 candidate and competitor cells (narrow `region` or `recipe`) |
| `input.mouse` | `{release?: bool}` | `{captured, released}`: whether the window holds the mouse (the editor's right-drag fly look hides and captures it); `release` hands it back as releasing the button does (#305). `unavailable` without a window |
| `input.actions` | `{action?}` | `{contexts:[{name, on_stack, exclusive, consume}], stack:[names], actions:[{name, type, context, trigger, bindings, value:[x,y], active, actuated, held_s}]}` — see [`input.md`](input.md) |
| `input.inject` | `{action, value: bool \| number \| [x,y], frames?=1}` or `{action, clear:true}` | `{action, value, frames}`; the value replaces the bindings' for those frames and goes through the trigger |
| `input.inject_device` | `{device: keyboard\|mouse\|gamepad, key? \| button? \| axis?, value?, frames?=1}` or `{clear:true, device?}` | `{device, key\|button\|axis, value, frames, active}` or `{cleared, active, device?}`; raw device input, see below |
| `input.bind` | `{action, bindings:[...] \| null, save?=true}` | the action (as in `input.actions`) + `saved`; null restores the map's bindings; `save` writes the user's rebinding file |
| `input.context` | `{push: name}` or `{pop: name}` | `{contexts, stack}` |
| `edit.undo` | `{steps?=1 (1..100)}` | `{done: [labels], can_undo, can_redo, undo_label, redo_label, clean, recording}`: takes back up to `steps` edits of the history shared with the editor (the person's included); `failed` when there is nothing to undo or the scene is playing; `unavailable` without a history |
| `edit.redo` | `{steps?=1}` | as `edit.undo`, for the steps it took back |
| `edit.history` | `{limit?=50}` | `{can_undo, can_redo, undo_label, redo_label, clean, recording, undo: [labels, newest first], redo: [labels, next first], undo_count, redo_count, bytes}`. Recorded: `scene.create`, `update`, `remove_components`, `destroy`, `set_parent`, `duplicate`, `clear`, `asset.spawn_model` and `terrain.set` (one step each) and `scene.batch` (one step per batch). Not recorded: every other method, and anything while the scene plays; a `scene.load` clears the history. `create` / `destroy` / `set_parent` / `duplicate` / `spawn_model` undo only the entities they touched, so other edits survive; `clear` and `scene.batch` snapshot the whole scene, and in a scene over 20 000 entities they forget the history instead. Other methods (`material.set`, render and environment settings, `terrain.edit.*`, `physics.*`) are not recorded and not undone. A call that changed nothing (a rolled-back or no-op batch, `scene.clear` on an empty scene) records nothing, and one that fails after partly changing the scene is not recorded either. `scene.save` (any path, as in the editor) marks the history clean; `edit.*` cannot run inside `scene.batch` |
| `editor.selection.get` | — | `{entity: id \| null, name?}`: what the person has selected in the editor (editor builds only; elsewhere `unavailable` "unavailable in this build") |
| `editor.select` | `{entity: id \| name \| null, frame?=false}` | `{entity, name?, camera?}`: selects it (null deselects); `frame` moves the viewport camera as `camera.frame` does and returns it; a camera that cannot move fails the call and keeps the old selection (editor builds only) |
| `render.screenshot` *(deferred)* | `{max_size?=1024, camera?:{position?, look_at? \| yaw_deg?/pitch_deg?, frame?, fov_deg?, near?, far?}, overlays?:[colliders \| navmesh \| joints \| routes]}` | `{mime:"image/png", width, height, data:<base64>}` |
| `view.record` *(deferred)* | `{count, stride?=1, directory, prefix?="frame_", format?="png"\|"ppm"}` | `{directory, files:["<directory>/<prefix>00000.png", ...], count, stride, first_frame, width, height, format, bytes}` (see "Recording frames") |
| `view.record_cancel` | — | `{cancelled}`: ends the running or waiting `view.record` (which answers with a "cancelled" error); `false` when none ran |
| `asset.list` | `{kind?: model\|animation\|texture\|hdri\|audio\|scene\|data\|shader\|script\|lut\|font\|text\|map\|prefab\|other\|any, under?, glob?, limit?=1000}` | `{assets:[{path, kind, bytes, guid?, animations?}], searched:[folders], truncated?, unchecked?}` |
| `asset.info` | `{path \| guid}` | `{guid, path, kind, managed, import, settings?, cook?, stale?, folder?, warnings?}`; no `.meta`: `{managed:false, guid:null}` |
| `asset.mint` | `{path}` | `{guid, path, kind, created}`; writes the `.meta` (idempotent) |
| `asset.move` | `{from, to}` | `{moved:[{guid?, from, to}], moved_total}`; file or folder, `.meta` carried along, nothing overwritten |
| `asset.duplicate` | `{from, to}` | `{created:[{guid, from, to}], created_total}`; fresh GUIDs, same import settings |
| `asset.delete` | `{path \| guid, force?}` | `{deleted:true, path, assets:[{guid?, path}], trash}`, or `{deleted:false, referenced_by:{scenes, scripts}}` while referenced (nothing touched) |
| `asset.set_import` | `{path \| guid, import, recook?}` | `{guid, path, kind, import, changed, settings?, cook?, stale, job?, recook_error?}`; replaces the stored import overrides (validated per kind); `recook` re-cooks a model as a job |
| `asset.cook_job` | `{id?, cancel?}` | `{id, path, state: running\|done\|failed\|cancelled, error?, output?}`; no `id`: `{jobs:[...]}` |
| `prefab.read` | `{prefab, resolved? = false}` | `{guid, path, variant, document, base?, chain:[{guid, path}], diagnostics?, resolved?:{nodes:[{path, parent?, name, components, origin}], node_count, hash}}` |
| `prefab.create_variant` | `{base, path, overrides?:{overrides?, added?, removed?}}` | `{guid, path, base}`; writes `<path>.prefab.json` and its `.meta` |
| `asset.references` | `{path \| guid}` | `{guid?, path, scenes:[{scene, sites:[...]}], scripts:[...], truncated?}` |
| `asset.migrate` | `{dry_run? = true}` | `{dry_run, changed, minted, minted_total, scenes:[{path, version_from, references}], scenes_total, warnings}`; false writes `.meta` files and format-3 scenes (idempotent) |
| `asset.resolve` | `{refs:[path \| "guid:<hex>" \| {guid?, path?}]}` | `{resolved:[{guid, path, state: ok\|stale_hint\|missing, managed, kind?}]}` |
| `asset.missing` | — | `{manifests:[{manifest, fetch, referenced, missing:[{asset, path}]}], missing_total, referenced_total}`: the files the loaded scene names that an `assets.json` manifest produces (the CC0 Poly Haven showcases) and that are not on disk, with each manifest's fetch command (#667). Read-only; a fetch run since the load is seen at once |
| `asset.list_models` | — | `{models:[project-relative paths of .gltf/.glb]}` (the models-only form of `asset.list`) |
| `asset.spawn_model` | `{path, name?, parent?, components?}` | `{roots:[ids], animator?: id, clips?: [names]}` |
| `asset.reload` | `{path \| guid}` (a `.gltf` / `.glb`; the path project-relative, the GUID from `asset.list` / `asset.info`: found wherever the file is now) | `{path, guid?, dropped}`: the asset index is refreshed first, then the model's cached meshes, textures, materials, skeletons and clips are forgotten, so the next spawn or scene load reads the file again. Loads already notice a file overwritten since its last load (size or modification time) and reload it on their own (#305); entities spawned earlier keep the old data until respawned |
| `sim.play` / `sim.stop` | — | `{playing}` |
| `scene.save` / `scene.load` | `{path}` (project-relative; `..` escapes refused) | `{path}`; `scene.load` adds `warnings:[string]` when the file names assets outside the project (`mesh.gltf` / `model_node.gltf` that climb out with `..`, are absolute elsewhere or reach out through a symlink): each names the entity and the field, and that entity loads without the mesh / model node (#363). A referenced glTF that fails to load (e.g. its own buffer or image URI leads out of the project) is reported the same way for each entity using it |
| `nav.bake` | — | `{polygons}` |

Sun convention (same as the editor's Renderer panel): the light's travel
direction `d` gives `azimuth_deg = atan2(d.z, d.x)` and `elevation_deg =
asin(-d.y)`. This azimuth is a world-space angle (from +X toward +Z), not a
compass bearing: a scene has no compass until it has a world clock.
`time.get`'s `sun.azimuth_deg` is the compass bearing (0 = north = −Z by
default, 90 = east = +X), so the same light reads differently in the two
(e.g. the Sun due south at noon: `time.get` 180, `environment.get` −90).

**Who owns the sun.** Exactly one thing positions the light the frame is lit
with, and `sun.source` names it (`engine/scene/sun_source.hpp`; the renderer,
`environment.*` and the editor share the decision):

| `source` | When | `environment.set` sun edits |
|---|---|---|
| `"hdri"` | `sky` is `"hdri"`, a panorama is loaded and `hdri.sun` is on | all refused (angles, intensity, colour): turn it with `hdri.rotation_deg`, scale it with `hdri.intensity`, or set `hdri.sun` false |
| `"clock"` | otherwise, while a world clock is `enabled` with `drive_sun` | angles and intensity refused (use `time.set` / `time.skip`, `sun_intensity`); colour allowed |
| `"manual"` | otherwise | all allowed |

`environment.get`'s `sun` is the lit one: under `"hdri"` the panorama's sun
as the environment's rotation and intensity place it (intensity 0 when the
panorama has no sun), whether or not the scene has a `dir_light`. A request
is judged by the owner it leaves: `{hdri: {sun: false}, sun: {...}}` is
checked against the clock or the scene, not the HDRI. `driven_by_clock` is
`source == "clock"`. Under an HDRI the world clock keeps running — its sky
(Sun and Moon positions, stars) advances and it keeps the `dir_light`
current — but that light does not reach the frame, so turning the HDRI or
its sun off hands the sun back to the clock without a jump.

Methods that need something only the full application has (camera,
screenshot, clouds, glTF spawn, play/stop, save/load, nav bake, and the
debugging services: log, clock, physics world, navmesh) return
`unavailable` when the engine runs without it (e.g. in tests).

## Recording frames (A14, #545)

`view.record` writes a run of rendered frames as numbered image files: the
remote counterpart of `QUAT_SCREENSHOT_SEQUENCE` (`src/app/capture_sequence.hpp`),
for motion a single screenshot cannot show (an animation, a fall, wind, a
camera move). The images are the scene view that `render.screenshot` captures
without a camera (the editor viewport without UI, else the window), at the
viewport's size, not downscaled; enabled `debug.overlays` are drawn.

| Param | Meaning |
|---|---|
| `count` | Frames to write, 1..3600 (required; the same limit as `QUAT_SCREENSHOT_SEQUENCE`). |
| `stride` | Capture every nth rendered frame, 1..600 (default 1). `count * stride` may span at most 216000 rendered frames (an hour at 60 fps). |
| `directory` | Required. Relative to the project root, like every request path: an absolute path, a `..` escape or a symlink leading out is refused. Created if missing (by the first confined write); an existing file of that name is refused. `"."` (the root itself) is refused. |
| `prefix` | File-name start, 1..64 characters of `[A-Za-z0-9_.-]`, not starting with `.` (default `frame_`). |
| `format` | `"png"` (default, 8-bit RGB) or `"ppm"` (binary P6, as `QUAT_SCREENSHOT`). |

Files are `<prefix>NNNNN.<ext>` (five digits), numbered from 0 by position in
the recording; with a `stride` the numbers stay consecutive, so a video
encoder reads them as they are (`ffmpeg -framerate 30 -i frame_%05d.png
out.mp4`). Existing files of the same names are overwritten.

**The reply is deferred.** A recording spans frames, and handlers run once per
frame, so `view.record` parks its responder as `render.screenshot` and
`debug.step` do and answers when the last file is written: `files` (project
relative paths, in order), `count`, `stride`, `first_frame` (the engine's frame
counter when the first frame was captured), `width`, `height`, `format` and
`bytes` (the sum of the files' sizes). A client therefore waits `count * stride`
frames: quat-mcp's `view_record` sizes its wait to the recording (at least
`count * stride` frames at 10 fps), and a raw client needs a read timeout past
that. There is no progress method; the files appear as the frames land.

Behaviour worth knowing:

- **Confinement holds at write time.** The request's directory is confined when
  it is read, and every file is also written through `core::write_confined`
  (#385): the walk from the project root follows no link out of it and creates
  missing folders itself, so a folder swapped for a symlink after the request,
  or a link already in the folder, never sends a file outside the root (a link
  at a file's own name is replaced, not written through), and Windows reserved
  names are refused. A refused write fails the recording (see Failures).
- **It cannot wedge the endpoint.** A recording ends with an error reply when no
  viewport frame renders for 10 s (a minimised window, a stalled loop; also for
  one still waiting for its first frame), when it outlives its deadline (30 s
  plus one second per rendered frame it spans), when the view is resized (the
  images would differ in size), when a write fails, or on `view.record_cancel`.
  When the requesting client disconnects the recording is dropped and the
  endpoint freed (files written so far stay). Copies still in flight are
  collected by the frames that follow before their buffers are released.
- **The frame loop never waits for the files.** The file writes run on worker
  threads; the frame that captures the last frame does not join them. The
  reply goes out from the first frame after the last write finished (the
  recorder polls them once per frame), and an aborted recording's writes are
  collected the same way.
- **A recording the disk cannot hold is refused** when it arms (before the first
  copy), using the free space of the nearest existing folder at 3 bytes per
  pixel per frame; a frame format other than 8-bit RGBA/BGRA is refused too.
  Frames rendered for a screenshot's own camera or overlays are not viewport
  frames: they are neither captured nor counted.
- **One recording at a time.** A request while one waits for its first frame
  or runs is refused at once (`failed`: "a recording is already running").
- **Live frames.** The recording starts on the next rendered viewport frame and
  captures at the engine's own pace; pause, `debug.step` and `debug.time_scale`
  apply. Frame k is not guaranteed identical to a single capture of that frame
  (that needs the fixed-dt `QUAT_SCREENSHOT_SEQUENCE` run). Pair it with
  `debug.pause` and `debug.step` for reproducible frames. A frame rendered for
  a `render.screenshot` with its own camera or overlays is skipped and not
  counted.
- **No GPU stall.** It reuses `CaptureSequenceWriter`: each frame-in-flight slot
  owns a readback buffer that is read after the slot's fence, and the file is
  converted and written on a worker thread (at most 4 in flight). The last
  frame is collected when the frames after it wait their fences, so the reply
  comes about two frames after the last captured one.
- **Checks when the first frame arrives:** the frame must be 8-bit RGBA/BGRA
  and the disk must have room (in the nearest existing folder) for
  `count` x width x height x 3 bytes (a PPM; a noisy PNG is no smaller). A
  recording that fails then replies with the reason and leaves the recorder free.
- **Failures:** a frame that cannot be written (disk full, file locked) is
  counted; the reply is an error naming how many of the frames were written,
  and the log has the reasons. The files that were written stay.
- If the engine shuts down first, the request is answered with an error.

quat-mcp: `view_record` takes the same fields and returns the reply as JSON.

## Viewport picking (A14.1)

`render.pick {x, y}` says what the view shows at a viewport point (issue
#333). `x` and `y` are fractions of the view, origin top-left: the view
`render.screenshot` captures without a camera. The method is deferred: the
reply comes when the next rendered frame's readback lands, a few frames
later.

| Method | Params | Result |
|---|---|---|
| `render.pick` | `{x, y}` in [0, 1] | `{hit: false}` or `{hit: true, kind: "mesh" \| "instance" \| "biome" \| "terrain", entity, name, instance?, biome?, point, normal, distance}` |

`kind: "instance"` is a placement of an `instanced_mesh` (`instance`: its
index in the component's `instances`). `kind: "biome"` is a placement of the
GPU biome placement (R14.4): `entity` is the biome entity, and `biome` is
`{recipe, recipe_name, block: [x, z], placement, part}`, the recipe, its
128 m block, the placement's index among the block's placements in lattice
order (stable while the recipe and the ground stay unchanged), and the part
of the recipe's model under the pixel.

How it works (`engine/renderer/pick.hpp`, `pick_pass.hpp`):

- **Scope:** on a frame with a pending pick, the opaque geometry is redrawn
  into a pick target covering only the picked pixel. The projection is the
  camera's, unjittered and cropped to that pixel (`pick_view_proj`). Each
  program's pick entry point writes an R32 id, the surface normal and the
  eye-space depth (the clip position's `w`).
- **Precision:** the point is placed on the pixel's ray at that eye-space
  depth, in double precision on the CPU. Unprojecting a D32 depth through a
  float inverse is off by decimetres far from the origin (0.4 m at 50 m with
  the camera at (4000, 250, -3000)); this stays within a centimetre there.
  An orthographic view, whose `w` is constant, unprojects the depth, which
  is linear and exact there.
- **Coverage matches the frame:** the pass reuses the GBuffer's programs,
  instances, GPU cull, levels of detail, alpha tests (hashed alpha included)
  and LOD crossfade.
  - A cut-out leaf is not hit.
  - A skinned mesh is hit where its skinned vertices are.
  - The terrain is drawn from the frame's own CDLOD selection.
- **Ids:** an id is an instance of the frame's instanced draw list. The list
  carries an owner per instance (`InstancedDrawList::owners`: the entity,
  and the placement of an `instanced_mesh`). The terrain has a reserved id.
- **Cost:** frames without a pending pick add nothing: no pass, and no owner
  list (`batch_draws(…, with_owners)` records owners only on pick frames).
  The pick pipelines are created on the first pick, so players that never
  pick never build them. A pick frame adds one 1x1 draw of the visible
  instances, and nothing waits on the GPU.
- **Not pickable:** grass blades and the ocean surface (the pick goes
  through them), and translucent (blended) materials.
- **Screenshot frames:** a frame rendered from a screenshot's own camera
  never answers a pick; the next frame does.
- **Rectangles:** the pass already takes a rectangular region of up to
  `pick_max_extent` pixels per side. `distinct_pick_ids` reduces such a
  readback to the visible instances, which is G21.1's occlusion-aware box
  selection. Only the point form is exposed over remote for now.
- **Errors:** without a renderer, `render.pick` returns `unavailable`. At
  most 16 picks can wait at once; beyond that the call fails with `failed`.
  A pick no frame answers within 5 s fails with `failed`, saying why: the
  view draws no frames (window minimised or hidden), or the renderer is
  stalled. A pick pipeline that cannot be created fails that pick.
- **Not yet:** the `camera` parameter (picking through another camera) is
  refused for now; picks use the view.

## Entity queries (A14.2)

`scene.query` finds entities by component set, field values and position
(issue #326). The language lives in `engine/scene/scene_query.hpp` and is
shared with Lua's `scene.query(spec)`, which returns the matching entities
(and, when a predicate looks misspelt, the warnings as a second value).
Every filter is optional; all given filters must hold.

| Key | Meaning |
|---|---|
| `all` / `any` / `none` | Component names (as `scene.components` lists them): all present / at least one / none present (at most 32 each). |
| `name` / `name_contains` | Exact name / case-sensitive substring. |
| `where` | Array of predicates, all of which hold (below). |
| `near` | `{point: [x,y,z], radius}`: world position inside the sphere. |
| `box` | `{min, max}`: world position inside the axis-aligned box (bounds inclusive). |
| `sort` | `"id"` (default), `"name"` or `"distance"` (needs `near`). Ties fall back to the id. |
| `cursor`, `limit` | Keyset paging: `limit` 1..1000 (default 100). The reply's `next_cursor` (null on the last page) is the next page's `cursor`, with the same query. It continues strictly after the last entity returned, in (sort key, id) order, so entities added or removed between pages never make a page skip or repeat one. A changed entity can move across the cursor: one renamed or moved past it shows up later, or not again. The cursor is opaque, and it fails with a different `sort`. |
| `offset` | Positional paging (`next_offset` in the reply). Not with `cursor`. An entity added or removed between pages shifts what later pages hold, so entities can be skipped or repeated. Prefer `cursor`. |
| `fields` | Up to 32 values to return per entity: a component (`"health"`) or a path in one (`"transform.position.y"`); `values` maps each to its value, or null when absent. |
| `components` | `true` adds each entity's component names. |

A predicate is a small JSON tree (at most 64 nodes, nested at most 8 deep):

- `{component, field?, op, value?}` compares one field of one component.
  `field` is a dotted path into the component's JSON as `scene.get` shows it:
  object keys, array indices, or `x` / `y` / `z` / `w` for indices 0..3. No
  `field` means the whole component. `op` is `eq`, `ne`, `lt`, `le`, `gt`,
  `ge` (numbers, or strings in byte order), `in` (`value` is an array of at most
  256), `contains` (substring of a string field, an element of an array field,
  or a key of an object field) or `exists` (no `value`; the field is present
  and not null). An integer field (entity ids, counts) compares exactly with
  any number; a float field compares with float precision (`0.1` equals the
  stored `0.1f`). Arrays and objects compare deeply. A field whose type
  cannot be compared with `value` (a string against a number, `lt` on an
  array, `contains` on a number) is `invalid_params`. The message names the
  predicate, the entity and both types. A null field just does not match. An entity without the component
  or without the field fails the predicate, so `{not: …}` of it matches
  entities that lack it.
- `{and: [...]}`, `{or: [...]}`, `{not: {...}}` combine predicates.

World positions are exact (local transforms composed up the parent chain),
so edits made this frame are seen. Evaluation walks the smallest entt pool
among `transform` and the components every match must carry (`all`, and
leaves at the top level of `where`); `scanned` reports how many entities were
examined. `warnings` names leaves whose `field` no examined entity with that
component has (a likely misspelling). Every error names the parameter:
`where[1].or[0].op: unknown operator 'gte' (known: eq, ne, …)`,
`all[0]: unknown component 'lamp' (known: …)`.

```json
{"all": ["unit"],
 "where": [{"component": "health", "field": "hp", "op": "lt", "value": 10},
           {"or": [{"component": "team", "field": "side", "op": "eq", "value": "red"},
                   {"not": {"component": "ai", "op": "exists"}}]}],
 "near": {"point": [0, 0, 0], "radius": 50}, "sort": "distance", "limit": 20,
 "fields": ["health.hp", "transform.position"]}
```

## Animation (A14.1)

`animation.pose` reads a skinned model's skeleton as the animation system
last posed it (issue #333), so a model can check an animation without a
screenshot.

| Method | Params | Result |
|---|---|---|
| `animation.pose` | `{entity, joints?: [names] (at most 256), space?: "world" \| "local"}` | `{entity, space, skins:[{entity, name, joint_count, posed, joints:[{index, name, parent, position, rotation, quaternion, scale}]}], truncated?}` |

- `entity` is a model root (the entity with the `animator`) or one skinned
  mesh; every skinned mesh in its subtree is reported (at most 32).
- Joints come in skeleton order. `parent` is the parent joint's index, or -1
  for a root.
- In `"local"` space a joint is relative to its parent joint, and a root
  joint is relative to the model's frame: the skinned entity's
  `Transform.world` times its import offset (`SkinnedMesh::root_transform`),
  the frame the animation system poses it in. Armature nodes above the root
  joint are therefore part of the root's local transform.
- `rotation` is Euler degrees in the transform component's convention
  (YXZ); `quaternion` is the same rotation as `[x, y, z, w]`.
- `posed: false` (with no joints) means the animation system has not posed
  that skin yet.

### Animation state machines and the audio mix (A14.3, #336)

An `anim_state_machine` component (on a model root, beside its `animator`)
is authored like any component, through `scene.update`; its format is in
the components reference (quat-mcp `content/components.md`). In play mode
it switches the animator's clips when its transitions' conditions over
named parameters hold; entering a state starts its clip from the beginning,
also when a self-transition or `animation.set_params {state}` names the state
already running (a hard restart: the blend applies to a change of clip). These
methods are the gameplay-time reads and
writes, as Lua's `e:set_anim_param` does them. The audio mix is scene data
(a versioned `"audio_mix"` block in scene files, reverted on Stop like the
rest of the scene) that the audio system applies every frame.

| Method | Params | Result |
|---|---|---|
| `animation.params` | `{entity}` | `{entity, current (null before play), state_time, parameters: {name: value}, states: [names], clip?}` |
| `animation.set_params` | `{entity, parameters?: {name: number\|boolean}, state?}` (at least one) | as `animation.params` |
| `audio.mix` | `{}` | `{buses: {master\|music\|sfx\|ui\|ambience: {volume, muted}}}` |
| `audio.set_mix` | `{buses: {<bus>: {volume? (0..4, linear), muted?}}}` | `{buses}` |

- `animation.set_params` validates everything first: an undeclared
  parameter (the error lists the declared ones), a non-numeric value or an
  unknown state changes nothing. Booleans are stored as 1 / 0. A `state`
  is entered on the machine's next update.
- `scene.update` refuses an inconsistent machine with `invalid_params`
  naming the field: transitions to unknown states, conditions over
  undeclared parameters, duplicate state names, and clips the animator
  does not have. Scene files load leniently (clips may still be loading).
- The machine fires the first transition (in order) whose conditions all
  hold and whose `exit_time` (fraction of the clip played) has passed; an
  any-state transition (`from: "*"`) never re-enters its own target. The
  transition's `duration` and `blend` become the animator's clip-switch
  blend.
- `joints` names are deduplicated. A name that no skin in the subtree has is
  `invalid_params`; the message names each skin with a sample of its joints.
  Names are checked against the skeletons before anything is collected, so
  the joint budget never turns into a false unknown-name error. An entity
  without a skinned mesh below it is `invalid_params` too.
- At most 4096 joints come back per call. Past that, `truncated: true` is set
  on the reply and on each skin that was cut short (query that skin alone).
- Scripts read the same data with `e:joint(name, space?)`
  ([scripting.md](scripting.md#skeleton)); the shared helper is
  `engine/scene/skeleton_pose.hpp`.

## Debugging methods (ROADMAP A5)

Methods that let a model diagnose a running game. Contract first: the
engine (`src/remote/world/debug_*.cpp`, services wired by
`src/app/remote_bridge.cpp`) and quat-mcp's `debug_*` tools follow this table.

| Method | Params | Result |
|---|---|---|
| `debug.log` | `{since_seq?, level?, category?, contains?, entity?, limit?=100}` (limit 1..1000) | `{lines:[{seq, t, level, category, message, entity?}], cursor, more, missed, oldest_seq, capacity}` |
| `debug.trace` | `{entity, since?:{log?, scene?, physics?}, sources?:["log"\|"scene"\|"physics"], max?=200}` (max 1..2000) | `{entity, name?, destroyed?, timeline:[{source, seq, t, kind, ...}], cursors:{log, scene, physics}, dropped:{...}, more}` |
| `debug.stats` | — | `{frame, frame_time_ms:{last, avg, worst, samples}, fps, draws, memory:{resident_bytes}, resolution:{render:[w,h], output:[w,h], render_scale}, entities, physics:{bodies, active_bodies, characters}, nav:{agents, moving, failed, navmesh_polygons}, sim:<clock>, log:{last_seq, warnings, errors, last_error_seq}}` |
| `debug.pause` / `debug.resume` | — | `<clock>` |
| `debug.step` *(deferred)* | `{frames?=1, dt?=1/60}` (frames 1..10000, dt in [0.0001, 1/15] s) | `<clock>` once the steps have run |
| `debug.time_scale` | `{scale}` in [0.01, 10] | `<clock>` |
| `debug.watch` | `{entity}` or `{entities:[...]}` (≤ 64), `components?:[names]` | `{entities:[{id, name, world_position, components:{...}, missing?:[names], nav_agent_state?}], frame?, sim_time_s?}` |
| `debug.raycast` | `{origin, direction, max_distance?=1000, include_sensors?=false}` | `{hit:false}` or `{hit:true, entity, name, kind, point, normal, distance, sensor}` |
| `debug.nav_path` | `{from, to}` | `{points:[[x,y,z]...], partial, length}` |

`<clock>` is `{paused, time_scale, pending_steps, steps_run, sim_frames,
sim_time_s}`. `engine.info` also reports `paused`.

- **Log.** The engine keeps the most recent 4096 log lines in a ring
  (`engine/core/log.hpp`): lines written through `core::log()` (category as
  given; Vulkan validation messages arrive as category `vulkan`) and — when
  the endpoint is enabled — everything the process writes to stderr, tee'd
  through a pipe (`QUAT_LOG_CAPTURE=0` disables the capture). Captured lines
  are parsed for leading tags: `[warn] x` is level `warn`, category `stderr`;
  `[nav] x` is level `info`, category `nav`; `[vulkan][ERROR] x` is `error` /
  `vulkan`. `level` is the minimum level (`trace` < `debug` < `info` <
  `warn` < `error`), `category` an exact match, `contains` a case-sensitive
  substring. Without `since_seq` the call returns the newest `limit`
  matching lines (oldest first); with it, the lines after `since_seq`.
  Either way pass `cursor` back as the next `since_seq` to tail the log;
  `more` means `limit` cut the read short, `missed` counts lines after
  `since_seq` that the ring overwrote before they were read. A `since_seq`
  beyond the newest line (a cursor from before an engine restart) reads from
  the oldest retained line. `t` is seconds since the log started.
- **Stats.** Frame times are real (wall-clock) frame times over the last 240
  frames; `draws` counts the previous frame's scene draws after instancing
  (opaque + shadow batches, InstancedMesh batches included, plus one per
  transparent item); `memory` is the process resident set (Linux; `null`
  elsewhere); `physics` is `null` while
  no physics world runs (edit mode). `nav.moving` counts active agents that
  have not arrived, `nav.failed` agents that gave up on their target. Fields
  the running engine cannot provide are `null`.
- **Simulation clock.** The frame loop feeds the simulation (physics,
  characters, behaviour trees, navigation agents, animation) a clock dt:
  real dt × `time_scale` while running, 0 while paused. The camera, editor,
  audio, networking and rendering keep running in real time, so a paused
  scene can still be inspected, screenshotted and flown around.
  `debug.step` pauses (if running) and queues `frames` single steps, each
  advancing the simulation by exactly `dt` (unscaled) on one rendered frame
  (one loop iteration while the window is minimised);
  the reply comes after the last step ran, so a following `debug.watch`
  sees the result. Further requests queue behind pending steps, each keeping
  its own `dt`; at most 100000 steps, 64 runs of differing `dt` and 64
  waiting requests are accepted (beyond that a request fails with `failed`
  and queues nothing).
  `debug.resume` drops pending steps (their `debug.step`
  replies then complete), and so does a script breakpoint or watch stop:
  a run that ended with fewer steps than requested replies with
  `cut_short: true` and `steps_missed` (how many never ran) next to the
  clock state (#511). Every simulation system advances by the same
  simulated time: real frame time beyond 0.25 s (a hitch) is dropped for
  all of them, a step's `dt` is at most 1/15 s (what one physics update —
  8 fixed 1/120 s substeps — simulates exactly; `debug.step` refuses a
  larger `dt` with `invalid_params` naming `dt` and queues nothing, rather
  than silently clamping it, so a stepped trace never runs with a dt the
  caller did not ask for), and a frame above 1/15 s (a slow
  frame, or any frame at a high time scale) runs the simulation in equal
  slices of at most 1/15 s, so physics
  keeps up with agents, characters and animation at any time scale. The
  clock state survives play/stop: a paused clock stays paused when play
  starts.
- **Watch** reuses the component codec (same shapes as `scene.get`);
  `components` restricts the snapshot (unknown names are `invalid_params`,
  names the entity lacks are listed in `missing`). Entities with a nav agent
  also get `nav_agent_state` — the system-managed state the codec does not
  expose: `active, paused, arrived, failed, commanded, plan_failures,
  path_partial, waypoint, path, retry_s, stuck_s`.
- **Raycast** runs against the physics world being simulated — it exists
  only in play mode (or the physics/character demo modes); otherwise
  `unavailable`. It hits rigid bodies, static colliders, terrain height
  fields and character capsules; sensors only with `include_sensors`.
  `direction` need not be normalized (zero is `invalid_params`). `kind` is
  `body` (owned by `entity`), `character`, or `static_world` (a body no
  entity owns: streamed terrain, demo floors — `entity` is null).
- **Nav path** snaps both ends to the baked navmesh (within ±4 m
  horizontally, ±16 m vertically) and returns the string-pulled path from
  the snapped start; `partial` means the target is unreachable and the path
  ends at the closest reachable point. No baked navmesh is `unavailable`
  (call `nav.bake`); an end off the mesh is `failed`.
- **Entity-tagged log lines** (A14.2, #330): a script's `print` / `log`
  output and the error that stops it carry the instance's entity
  (`LogLine::entity`), which `debug.log` reports as `entity` and filters
  with `entity` (an id, also of a destroyed entity, or a live name).
- **Trace** merges one entity's story into a timeline, in recording order:
  - its tagged log lines (`source: "log"`, `{level, category, message}`);
  - its scene events (`source: "scene"`: `component_changed`, `bt_status`,
    `script_error`, `entity_created` / `entity_destroyed`);
  - its physics events (`source: "physics"`: contacts and triggers, either
    side).
  Each entry also has `source`, its `seq` in that source, and `t`, seconds
  on the log ring's clock: events are stamped with it when pushed
  (`Event::log_time_s`), so the three merge in order. Each source has its
  own cursor; pass `cursors` back as `since` to read only what is new.
  `max` keeps the oldest entries, with each cursor stopping at its last
  kept entry. `dropped` counts entries a ring overwrote before the read.
  An id traces a destroyed entity too (`destroyed: true`).

### Snapshots and diffs (A14.2)

`scene.snapshot` records the world, and `scene.diff` reports what changed
between two snapshots, or between one and the live scene (issue #328).
quat-mcp exposes them as `scene_snapshot`, `scene_snapshots` and
`scene_diff`.

| Method | Params | Result |
|---|---|---|
| `scene.snapshot` | `{label?}` (≤ 64 chars, not `"now"`) | `{id, label, entities, bytes, frame?, sim_time_s?, expires_in_s, evicted:[ids]}` |
| `scene.snapshots` | `{delete?: id \| "all"}` | `{snapshots:[{id, label, entities, bytes, frame?, sim_time_s?, expires_in_s}], bytes, limits:{count, bytes, ttl_s}}` |
| `scene.diff` | `{a, b?="now", entities?:[ids or names] (≤ 256), components?:[names] (≤ 64), epsilon?=0, max_changes?=500}` (max_changes 1..5000) | `{a, b, added:[{entity, name}], removed:[{entity, name}], changed:[{entity, name, name_change?:{old,new}, parent_change?:{old,new}, components:[{component, op, path, old?, new?, length?}]}], counts:{added, removed, changed, field_changes}, truncated}` |

- **What a snapshot holds:** every entity's id, name, parent and components,
  encoded as `scene.get` shows them. The components are stored as compact
  JSON text, so a diff compares entities with a string compare and only
  walks the ones that differ.
- **Limits:** at most 16 snapshots and 256 MiB of records, each kept for 30
  minutes. A new snapshot evicts the oldest when it needs room (`evicted`).
  A scene whose record alone is over the byte budget is `failed`.
  Snapshots belong to the endpoint and are shared by every client on it.
- **Sides:** `a` and `b` are a snapshot id, a label (the newest snapshot
  with it), or `"now"`. An unknown or expired snapshot is `invalid_params`,
  and the message lists the live snapshots.
- **Identity:** entities are matched by their full id, version included. A
  destroyed entity whose slot was reused shows as removed plus added, never
  as changed.
- **Field changes:** objects are walked key by key, and other lists index
  by index (`lights[2].color`). Short numeric lists (up to four numbers:
  vectors, colours, quaternions) are compared as a whole. `op` is
  `changed`, `added` or `removed`; an empty `path` means the whole
  component was added or removed. Numbers within `epsilon` of each other
  are equal.
- **Lists that grew or shrank:** one `{op: "resized", path, length: {old,
  new}}` entry, then per-index changes over the common prefix and one
  `added` or `removed` entry per extra index (`points[4000]`), never both
  lists whole.
- **Large values:** an `old` or `new` value over ~4 KiB serialized is
  elided as `{elided: "array" | "object" | "string", length}`; read it
  whole with `scene.get`.
- **Filters:** `entities` takes ids as given (including entities that exist
  on one side only) and resolves names against the live scene. With a
  `components` filter, name and parent changes are not reported.
- **Truncation:** detail entries (added, removed and field changes) stop at
  `max_changes` or at ~256 KiB of reply, whichever comes first, and either
  sets `truncated`; the detail is then a prefix of the full diff. `counts`
  always covers everything.

### Debug overlays (A14.1, #277)

The renderer draws debug overlays over the frame: collider wireframes, the
baked navmesh, skeleton bones and patrol routes. They are drawn after
tonemapping, into the image the editor viewport shows and
`render.screenshot` captures, so they appear in screenshots and in games
without the editor alike. quat-mcp exposes them as `debug_overlays`,
`debug_shapes` and the `overlays` list of `screenshot`.

| Method | Params | Result |
|---|---|---|
| `debug.overlays` | `{colliders?, static_bodies?, dynamic_bodies?, sensors?, navmesh?, joints?, routes?}` (booleans; omitted keep their value) | every toggle |
| `debug.shapes` | `{entity?, kinds?:[colliders \| navmesh \| joints \| routes] (default all), max?=1000}` (max 1..20000) | `{segments:[{a, b, kind, color, entity?}], count, truncated}` |

- **What is drawn:**
  - colliders as their shapes' wireframes (box: 12 edges, sphere: three
    24-segment rings, capsule: two spheres joined by four lines), coloured
    static green `#5ADC5AC8`, dynamic or kinematic blue `#50AAFFC8`, sensors
    yellow `#FFDC28C8`;
  - navmesh edges 5 cm above the surface in cyan `#3CDCDCC8`;
  - skeleton bones (parent to child joint) in amber `#FFC420DC`, with a
    white cross at each joint;
  - patrol routes 15 cm above their points in magenta `#E650E6DC`, with a
    cross at each point.
- **Occlusion:** each line fragment compares its view depth with the scene
  depth; hidden parts are drawn at 30 % opacity, so colliders inside meshes
  stay readable. The comparison is in linear view depth with a small
  relative bias, so a line lying on a surface does not flicker.
- **The toggles:** one set, shared by the editor (viewport overlay menu,
  Physics and Animation panels) and `debug.overlays`. The editor starts
  with colliders, the navmesh and routes on; a game without the editor UI
  starts with every overlay off.
- **Screenshots:** `render.screenshot {overlays}` draws exactly the listed
  overlays (with every collider kind) on the captured frame instead of the
  toggles; `[]` captures without any. Like a screenshot camera, the
  viewport shows that one frame too.
- **`debug.shapes`** returns the geometry whatever the toggles say. `color`
  is the overlay colour as `#RRGGBBAA`; `entity` is the owner (absent for
  navmesh edges). `entity` limits the result to one entity (the navmesh is
  then left out); `max` caps the segments and sets `truncated`.
- **Cost:** with every overlay off, nothing is collected or drawn. Otherwise
  the segments are collected on the CPU each frame (at most 262144 drawn).

## Look tuning (ROADMAP A8)

Every tunable renderer parameter, and the PBR factors an entity is drawn
with, are readable and writable remotely — the same values the editor's
Renderer panel and Material inspector show, because all of them go through
one descriptor table each (`engine/renderer/render_settings.hpp`,
`engine/scene/material_override.hpp`).

| Method | Params | Result |
|---|---|---|
| `render.settings.get` | `{group?}` | `{<group>: {<field>: value}}` — every group, or only `group` |
| `render.settings.set` | `{<group>: {<field>: value}, ...}` | every group's new values |
| `render.settings.reset` | `{group?}` (every group when omitted) | every group's values |
| `render.gi.status` | — | `{enabled, probe_spacing: "auto" \| "manual", spacing_m, free_height_m \| null, frozen, spacing_limited, wanted_spacing_m, probes_per_cascade, rays_per_frame, probes_xz, probes_y, cascades}`: the diffuse GI's probe spacing the cache runs with and how it was chosen (`free_height_m`: the room height behind an auto pick, null when nothing was measured or the spacing is manual; `frozen`: a reproducible run chose it once; `spacing_limited`: the probe budget made `spacing_m` coarser than the room's own pick `wanted_spacing_m`; `probes_per_cascade` and `rays_per_frame` are the cost of what runs). MCP: `render_gi_status` (#442) |
| `render.gi.presets` | — | `{current, current_rays_per_frame, current_relative_cost, presets:[{name, probes_xz, probes_y, rays_per_probe, cascades, update_period, probes_per_cascade, rays_per_frame, relative_cost}]}`: the GI quality presets with what each fixes and its rays per frame relative to `high`, and the one in use; choose with `render.settings.set {gi:{quality}}`, see "GI quality presets". MCP: `render_gi_presets` (#670) |
| `render.settings.schema` | — | `{groups: [{name, label, hint, fields: [{name, label, type, min?, max?, enum?, default, unit?, hint}], deprecated?: [{name, note}]}], material: [{name, label, kind, min, max, hint, primitive_field}]}` |
| `material.get` | `{entity}` | `{id, name, source: "primitive"\|"mesh", material: {...}, overridden: [fields], textures: [slots], transparent, shared_by?}` |
| `material.set` | `{entity, material: {<field>: value \| null}}` | `material.get` result |

Settings groups (the renderer implements exactly these):

| Group | Fields |
|---|---|
| `exposure` | `auto` (histogram auto exposure; off = fixed exposure 2^EV), `compensation_ev` [-10, 10] EV (applies in every mode), `key` [0.01, 1], `min_ev100` / `max_ev100` [-20, 30] (the scene brightness range auto exposure follows, default -14 .. 20: a moonless night is ~-11, sunlit snow ~16), `adaptive_key` (dim scenes are shown dimmer, Krawczyk et al. 2005; default on), `dusk_compensation_ev` [-3, 0] EV (golden hour and dusk are exposed this much darker than noon, as photographers expose them: an Unreal-style exposure compensation over the estimated ambient illuminance on open ground (direct sun through the atmosphere plus skylight, for the `atmosphere` settings' medium): full from the reference sun's sunset (~1 klux) to the end of civil twilight (~6.7 lux), 0 from the start of golden hour (~7.8 klux), below ~0.87 lux and without a sun, so a bright authored low sun is not compensated; it eases in over `adaptation_s` like the meter when the time of day jumps; default -0.75, 0 = off), `center_weight` [0, 1] (centre-weighted metering, default 0.75; 0 = even), a camera cut or scene load restarts the meter from the new shot, `adaptation_s` [0.05, 10] s, `physical` (exposure from the active camera's aperture / shutter / ISO: 1 / (1.2 · 2^EV100) in cd/m², one HDR unit being 16 000 cd/m²; overrides `auto`). `min_exposure` / `max_exposure` were replaced by `min_ev100` / `max_ev100` and are rejected with a message naming the replacement |
| `bloom` | `enabled`, `threshold` [0, 8], `knee` [0, 1], `intensity` [0, 1], `radius` [0.2, 2] |
| `taa` | `enabled` (off: no jitter, no history — the frame passes through — and native resolution), `feedback` [0, 0.98] (history weight; the resolve caps a pixel's accumulated sample weight at 1 / (1 − feedback)) |
| `upscaler` | `mode` `"auto"` \| `"native_aa"` \| `"quality"` \| `"balanced"` \| `"performance"` (render scale 1, 1/1.5, 1/1.7, 1/2 per axis; needs TAA on; the default `auto` is `quality` when the window's pixel density is 1.5 or more — Retina, scaled Wayland — else `native_aa`; Windows / X11 report density 1 at any scaling), `render_scale` [0, 1] (overrides the mode when > 0, min 0.25), `sharpness` [0, 1], `backend` `"taau"` \| `"fsr2"` (FSR 2 is not built yet: falls back to `taau`) |
| `shadows` | cascaded sun shadows: `enabled` (off: no shadow passes), `max_distance` [5, 5000] m (where shadows end), `cascades` integer [1, 4], `split_lambda` [0, 1] (0 linear, 1 logarithmic splits), `fit_to_depth` (fit the cascades to the frame's depth range on the GPU), `blend_band` [0, 0.5], `pcf_radius` [0, 8] texels, `sun_size_deg` [0, 10] (PCSS penumbra; 0 = fixed filter), `normal_bias_texels` / `depth_bias_texels` [0, 8], `caster_distance` [1, 10000] m, `gpu_culling` (cull casters per cascade on the GPU), `caster_min_texels` [0, 16] (casters narrower than this many texels of a cascade skip it; 0 = off), `lod_bias` [-2, 4] (coarser caster levels of detail: each unit halves the size their selection sees; 0 = a caster spanning N texels takes the level an object spanning N pixels takes; shadow levels switch in one frame, without the camera's crossfade — hysteresis keeps them from flickering, but a positive bias moves the switch closer to the camera), `debug_cascades`. Deprecated (accepted, ignored): `extent_m`, `depth_bias`, `slope_bias` |
| `lod` | instance levels of detail (ROADMAP R9.4.2; meshes cooked with `quat-cook --lods`): `enabled` (off: full detail everywhere), `screen_threshold_1` / `_2` / `_3` [0, 4] (screen size — bounding diameter over screen height — below which LOD 1 / 2 / 3 is drawn; kept descending), `hysteresis` [0, 0.5] (relative band a size must cross past a threshold to change level), `crossfade_frames` integer [0, 64] (frames a camera-view level change dithers over; 0 = switch at once; shadow views always switch at once). Per model: `instanced_mesh.lod_bias` |
| `ao` | GTAO: `enabled`, `radius` [0.05, 10] m, `strength` [0.5, 5], `falloff_range` [0, 1], `sample_distribution_power` [1, 4], `thin_occluder_compensation` [0, 0.7], `depth_mip_offset` [0, 8], `slices` integer [1, 9], `steps_per_slice` integer [1, 8], `denoise_passes` integer [0, 3], `denoise_blur_beta` [0.1, 10], `bent_normals`, `specular_occlusion`, `multi_bounce` |
| `contact_shadows` | `enabled`, `length` [0.01, 4] m, `steps` integer [2, 64], `thickness` [0.01, 4] m, `intensity` [0, 1] |
| `parallax` | `enabled` (default on): parallax occlusion relief (R28) of materials with a height map and `height_scale` > 0, in the GBuffer, the shadow cascades and the relief self-shadow; off draws them flat (their normal map only), a quality switch and an A/B comparison |
| `ibl` | `intensity` [0, 4] — scales image-based ambient light and reflections |
| `gi` | diffuse global illumination (ROADMAP R15.1: a DDGI-style probe volume around the camera, traced through a voxel scene; specular stays with `ibl` / `ssr`): `enabled` (default off), `probe_spacing_m` 0 or [0.25, 8] m (**0 = auto, the default**: the engine picks the spacing from the free height around the camera, measured over a neighbourhood of columns from the opaque draws' floors and ceilings: one of 0.5, 0.75, 1.0 and 1.5 m, at least five probe rows between floor and ceiling, so a 4 m room gets 0.75 m and open air 1.5 m; a finer pick widens `probes_xz` and `probes_y` (never lowers them) so the finest volume still holds about 18 m across and 8 m up around the camera, and costs more: per cascade 1.5 m is 16 x 8 x 16 = 2048 probes (the default), 1.0 m 18 x 8 x 18 = 2592, 0.75 m 24 x 11 x 24 = 6336 and 0.5 m 36 -> 32 x 16 x 32 = 16384; at the default 3 cascades, 128 rays and update period 4 that is 0.2, 0.25, 0.61 and 1.6 million rays a frame (the auto pick is held to 6400 probes per cascade, so a room that wants 0.5 m gets 0.75 m, with a one-time `[warn]` and `spacing_limited` in `render.gi.status`); the pick changes only after three agreeing measurements, and a reproducible run, one with a fixed frame time such as `QUAT_MAX_FRAMES` captures, chooses once and keeps it (it freezes once two measurements in a row agree on a loaded scene, or after ten measure periods of an unchanged draw count where nothing can be measured). A pick that changes the lattice builds the new atlases alongside and retires the old ones with the frames in flight (no GPU stall); the cache starts again from black; `render.gi.status` reports it. A value in [0.25, 8] is a manual override used as is: keep **at least four probe rows between floor and ceiling**; coarser probes read 1.2 to 1.9 times too bright between them in small rooms, #442, and the engine logs one `[warn] gi: probe_spacing_m …` per manual spacing that breaks the rule. The MCP tool takes `probe_spacing`: `"auto"` or metres), `probes_xz` integer [4, 32] and `probes_y` integer [2, 16] (the volume is counts × spacing, centred on the camera; outside it the IBL / flat ambient lights), `cascades` integer [1, 3] (each further volume doubles the spacing and the extent: 24, 48 and 96 m across at the defaults; the finest covering a point lights it), `rays_per_probe` integer [32, 256] (cost grows with probes × rays × cascades), `hysteresis` [0.5, 0.995] (history kept per frame), `update_period` integer [1, 8] (default 4: each frame traces and blends 1/N of the probes, round robin, with hysteresis^N per update so the light follows changes as fast; probes scrolling in, and every probe after a restart, wait for their turn like any other, skipped by lookups until their first update, so no frame traces more than 1/N of the probes, #670), `intensity` [0, 4], `normal_bias` / `view_bias` [0, 1] probe spacings (DDGI's surface bias: more = less leaking through thin walls, less contact), `relocation` (move probes out of walls), `classification` (switch off probes inside geometry or with nothing near). Where it covers a point, its indirect light replaces the IBL / flat ambient's diffuse irradiance, and the environment's specular reflection is scaled by the cache's irradiance over the IBL's (environment-map normalisation, at most 1: rooms do not reflect the open sky; screen-space reflections are unaffected); GTAO still darkens contact detail below the probe spacing. The transparents, the ocean and precipitation read the cache the same way; the froxel fog and lit particles read each probe's mean radiance as their ambient, each probe weighted by its visibility from the point as the surfaces weight it (R15.2). Per-pass GPU times: `profile_capture` zones `gi_voxelize`, `gi_voxel_resolve`, `gi_probe_trace`, `gi_probe_relocate`, `gi_probe_blend_irradiance`, `gi_probe_blend_visibility`, `gi_probe_blend_ambient` (the cache lookups themselves are part of `lighting` and the passes that read it) |
| `clouds` | as `environment.*`: `enabled`, `coverage` [0, 1], `density` [0, 128] /km, `bottom_km` [0.2, 15], `thickness_km` [0.2, 10], `size_km` [1, 80], `detail` [0, 1], `wind_speed` [0, 100] m/s, `wind_dir_deg` [-180, 180], `shadows` (with weather: clouds shadow the sun on the ground). While the scene has a weather, its `cloud_cover` replaces `coverage` and its wind drives the drift |
| `ocean` | how the scene's FFT ocean is drawn (R16.1; its sea state is the `ocean` component): `enabled`, `reflections` (screen-space reflections of the scene on the water; off = sky only), `view_distance_m` [500, 100000] (the farthest water drawn), `grid_m` [0.05, 4] (finest vertex spacing near the camera) |
| `foliage` | foliage wind (ROADMAP R14.2; needs weather, whose wind it follows): `wind` (off: nothing bends), `bend_scale` [0, 4] (scale on every model's main bend and sway), `detail_scale` [0, 4], default 0 (scale on branch motion and leaf flutter; off until per-card phases land, #584, as their per-vertex phases shear leaf and needle cards). Models bend by their foliage materials (glTF extras `quat_foliage`, or the `material.set` foliage fields `foliage`, `foliage_scatter`, `foliage_wrap`, `canopy_extinction`, `leaf_flutter`, `leaf_flutter_hz`, `wind_bend`, `wind_branch`, `wind_sway`, `wind_frequency`); per model: `instanced_mesh.wind_scale` |
| `biome` | the GPU biome placement (ROADMAP R14.4): `arena_instances` [0, 4194304], default 524288 (draw records, one per placement and part of its recipe's model, 112 bytes each; when the placements around the camera need more, the farthest blocks and lowest-priority recipes are dropped; clamped to the device's limit, `biome.status` `arena_limit`; out-of-range values are refused) |
| `night_sky` | `stars` (the bright star catalogue over the world clock's sky; needs an enabled world clock and the atmosphere sky), `scintillation` [0, 4] (twinkle strength, growing toward the horizon; 0 = steady) |
| `dof` | depth of field from the active camera's lens (`camera` component: `aperture_f`, `focal_length_mm`, `focus_distance_m`, `sensor_height_mm`): `enabled` (default off), `max_radius_px` [4, 64], `rings` integer [2, 6] |
| `motion_blur` | `enabled` (default off), `max_radius_px` [8, 64] (also the tile size), `samples` integer [4, 32], `scale` [0, 2] × the camera's shutter fraction (`shutter_s` / frame time, at most 1) |
| `tonemap` | `operator` `"pbr_neutral"` (default) \| `"aces"` \| `"agx"` |
| `grading` | `temperature_k` [1500, 15000] K and `tint` [-1, 1] (white balance; 6500 / 0 neutral), `contrast` [0, 2], `saturation` [0, 2], `lift_r/g/b` [-0.5, 0.5], `gamma_r/g/b` [0.2, 5], `gain_r/g/b` [0, 4] (in ACEScct), `lut` (project-relative `.cube` path, `""` = none; checked on set — a missing or malformed file is rejected with the parser's error), `lut_contribution` [0, 1] |
| `film` | `vignette_natural` [0, 1] (cos⁴ falloff of the camera's field of view), `vignette_intensity` [0, 1], `vignette_smoothness` [0.05, 1], `grain_intensity` [0, 1], `grain_size_px` [0.5, 4], `chromatic_aberration` [0, 1] |

**GI quality presets (`gi.quality`, #670).** `custom` (the default) uses the
other `gi` fields as set. `low`, `medium`, `high` and `apple` fix the five
fields that set the cache's cost, whatever those hold (they stay stored, and
come back with `custom`); `intensity`, the biases, `hysteresis`,
`probe_spacing_m`, `relocation` and `classification` are never touched:

| preset | probes (x z, y) per cascade | rays per probe | cascades | update period | rays per frame | vs `high` |
|---|---|---|---|---|---|---|
| `low` | 10 x 6 x 10 = 600 | 48 | 1 | 8 | 3600 | 1.8% |
| `medium` | 16 x 8 x 16 = 2048 | 96 | 2 | 6 | 65536 | 33% |
| `high` | 16 x 8 x 16 = 2048 | 128 | 3 | 4 | 196608 | 100% (the engine's defaults) |
| `apple` | 12 x 6 x 12 = 864 | 64 | 2 | 6 | 18432 | 9.4% (aimed at Apple silicon laptops, #670) |

Under a preset an auto probe spacing does not widen the lattice for a small
room (a finer spacing covers a smaller volume instead of costing more). In
scene files: `"gi": {"quality": "apple"}`; the editor's Renderer panel lists
it as the first GI row; Lua has no access to render settings. The Apple
silicon figures are a model, not an M2 measurement.

The renderer has no fog or debug views, so neither is listed. The sun is
scene data: `environment.*`. Field types in the schema: `boolean`, `number`,
`integer`, `string` with `enum` (a choice) or with `format: "path"` and an
`extension` (a project file).

- **Set** merges: absent groups and fields (and fields given as `null`) keep
  their values. Every value is type- and range-checked and the call is all or
  nothing; errors name the field and its range, e.g.
  `exposure.compensation_ev: expected a number in [-10, 10] (EV)`, and unknown
  groups / fields list the known ones. Changes apply from the next frame.
  Without the renderer's settings (tests, headless tools) get / set / reset
  are `unavailable`; the schema is static and always available.
- **Materials.** Fields: `base_color` (linear `[r, g, b(, a)]` in [0, 1] or
  `"#rrggbb"` / `"#rrggbbaa"` sRGB), `emissive_nits` (emitted luminance in cd/m², linear `[r, g, b]` in
  [0, 1e6] or `"#rrggbb"`; replaced `emissive` in R22.2.1), `metallic`, `roughness`, `occlusion_strength`,
  `alpha_cutoff`, `transmission`, `clearcoat`, `clearcoat_roughness` [0, 1],
  `normal_scale` [0, 4], `ior` [1, 3], `attenuation_color` [0, 1] RGB,
  `attenuation_distance` and `thickness` [0, 10000], `diffuse_transmission`
  [0, 1], and parallax occlusion (R28) `height_scale` [0, 0.25] (relief depth
  in texture units; 0 = off; drawn only when the material has a height map,
  listed as `"height"` in `textures`) and `height_reference` [0, 1] (the
  height-map value on the surface), and `decal_receiver` [0, 1] (R24.3: 1,
  the default, takes decals; 0 skips them, for characters and foliage; stored
  as the material's `no_decals` flag). On a primitive,
  `base_color`, `metallic`, `roughness` and `emissive_nits` write the `primitive`
  component itself (and drop a `material` override of that field); every
  other field — and every field of a glTF / code-created material — is stored
  in the entity's `material` component, an override applied on top of the
  shared material asset, which itself never changes (`shared_by` counts the
  entities drawing it). `null` reverts one override. A `transmission` above 0
  routes the material to the forward glass pass. The derived material is
  each entity's own copy of its base material with the overrides applied, drawn
  from the next frame; a replaced copy (every edit makes one) is destroyed
  once the frames in flight that may read it have completed, so tuning never
  accumulates materials. Instanced meshes keep their material in
  `instanced_mesh`
  (`invalid_params`); an entity without a primitive or mesh has no material
  (`invalid_params`).
- **Scene files** carry the settings in an optional, versioned
  `"render_settings"` block (`{"version": 1, "<group>": {...}}`) and material
  overrides as the `material` component. A file without the block loads with
  the default settings. Files decode leniently: unknown groups / fields are
  ignored and out-of-range numbers clamped (in the block and in `material`
  overrides). A block whose `version` is newer than the build reads, or a
  malformed one, fails the load and leaves the scene and settings untouched.

## Weather (ROADMAP R13.1, R13.2)

The scene's weather is one `weather` component on a single entity (the
codec refuses a second one). Its fields come from one table
(`engine/weather/weather_state.hpp`), shared by the component codec,
these methods, the quat-mcp `weather_*` tools and the editor's Renderer panel.

| Method | Params | Result |
|---|---|---|
| `weather.get` | `{schema?: bool, wind_at?: [[x, y, z], ...]}` (≤ 1024 points) | `{present, entity, weather: {<field>: value}, schema?: [{name, group, label, type, min?, max?, default, unit?, hint, values?}], wind_at?: [[vx, vy, vz], ...]}` |
| `weather.set` | `{reset?: bool, transition_s?: seconds, <field>: value, ...}` | `weather.get` result, plus `transition: {duration_s, elapsed_s, target}` while one runs; turns the season's `weather_auto` off (R25.1) |
| `weather.strike` | `{seed?: uint (omitted: a new one per call), bearing?: [x, z] or [x, y, z], distance_m?: [0, 4000]}` | `{queued: true, seed}` (the seed used; pass it back to repeat the bolt) |

Fields:

| Field | Range | Meaning |
|---|---|---|
| `wind_dir_deg` | [-180, 180] deg | heading the wind blows toward, from +X toward +Z (the clouds' convention) |
| `wind_speed` | [0, 60] m/s | mean wind 10 m above the ground |
| `gustiness` | [0, 1] | gust fronts sweeping downwind |
| `turbulence` | [0, 1] | small-scale swirl |
| `cloud_cover` | [0, 1] | sky fraction covered; overrides `clouds.coverage` while the scene has weather |
| `precipitation` | [0, 1] | 0 dry, 1 downpour or blizzard |
| `precipitation_type` | `"rain"` \| `"snow"` | what falls; near freezing (about -2..+6 C) the other phase mixes in (sleet, Dai 2008) |
| `lightning` | [0, 1] | thunderstorm activity: 1 = about 12 strikes a minute within 4 km |
| `wetness` | [0, 1] | surface wetness; puddles on flat ground from about 0.55 (on terrain they collect in hollows and drainage lines first, and grass gives way to them) |
| `snow` | [0, 1] | snow lying on upward-facing surfaces |
| `temperature_c` | [-40, 45] C | snow settles at or below 1 C and melts above 0 C |
| `accumulate` | bool | let rain, snowfall, melt and drying evolve `wetness` / `snow` over simulated time |

- **get** without weather reports `present: false`, `entity: null` and the
  defaults (what the renderer uses then). `wind_at` evaluates the CPU
  reference of the wind field (`weather::sample_wind`) at the renderer's wind
  clock, at the given height above the ground (`y`; the field is defined at
  10 m and scaled by the logarithmic wind profile). It is what the grass
  feels this frame, and what physics or audio should query.
- **set** merges like the component codec: absent fields (and `null`) keep
  their values; `reset: true` starts from the defaults. Every value is type-
  and range-checked and the call is all or nothing, e.g.
  `weather.wind_speed: expected a number in [0, 60] (m/s)`. Unknown fields
  list the known ones. The first set creates an entity named `Weather`.
- **Precedence.** While the scene has weather, it overrides the cloud
  layer's `coverage` and drift (the clouds advect with the weather's wind,
  anchored to the world), the clouds shadow the sun (`clouds.shadows`), and
  grass bends in the global wind field instead of its own sway (its
  `wind_direction` is unused). Without weather nothing changes: the clouds,
  their drift and the grass's sway are exactly the settings', there are no
  cloud shadows, and the wind field and cloud shadow map do not run.
  `wind_at` then answers for the default weather (heading taken from the
  grass, when the scene has grass).
- **Scene files** store it as the `weather` component (lenient decode:
  unknown fields ignored, numbers clamped).
- **Transitions (R13.2).** `transition_s` (0..3600 s of simulated time)
  eases the fields the call names (every field after `reset`) from their
  current values, with a smoothstep ease (no jump in the rate at either
  end); the other fields keep evolving (wetness keeps accumulating unless
  named). Headings take the shorter arc; a type change flips at the midpoint
  while the falling mix turns from rain to snow through sleet across the
  whole transition. A later `weather.set` without `transition_s` sets its
  fields at once and cancels the transition. Pausing holds it.
- **Precipitation (R13.2)** falls around the camera while `precipitation`
  is above 0: rain streaks, snowflakes or sleet in two nested volumes (near
  and mid) that follow the camera, blown by the wind field; splashes and
  snow puffs where it lands; ripples on puddles; distant sheets and haze.
  A rain-occlusion map (a depth map along the fall direction) keeps
  particles, wetness, puddles and fresh snow out from under roofs, trees and
  overhangs. How it is drawn is the render settings' `precipitation` group
  (`enabled`, `intensity`, `splashes`, `ripples`, `far_layer`, `lightning`,
  `streak_ms`), scaled per camera by its `precipitation_view` component
  (`enabled`, `intensity`, `splashes`).
- **Lightning (R13.2).** While `lightning` is above 0, strikes follow a
  seeded schedule on the simulation clock; `weather.strike` adds one on the
  next frame (ahead of the camera unless `bearing` says otherwise; random
  distance unless `distance_m`). A strike draws a branching bolt, lights the
  scene and the sky for a few return strokes, and its thunder plays after
  distance / 343 m/s. `QUAT_STRIKE=<frame>[:<seed>]` forces one onto a given
  frame (renders that must catch a flash).

## Terrain shape (ROADMAP R27.1)

`terrain.get` and `terrain.set` read and edit the scene's terrain shape
(MCP: `terrain_get`, `terrain_set`). Edits go through the `terrain`
component codec, so every field is range-checked with the same per-field
errors as scene files. A strict request with any bad or unknown field fails
as a whole and changes nothing. A shape change sets `regenerating` and
regenerates the terrain; poll `terrain.status` until `generating` is false.
The synthesis itself is described in [`terrain-synthesis.md`](terrain-synthesis.md).

| Method | Params | Result |
|---|---|---|
| `terrain.get` | — | `{present, entity, regenerating, terrain:{...}}`, or `{present:false}` |
| `terrain.set` | `{fields:{...}}` (non-empty) | `{entity, regenerating, terrain:{...}}`; `not_found` without terrain, `invalid_params` naming the field |
| `terrain.texture_sets` | — | `{builtin:[names], project:[{name, builtin, state: cooked\|stale\|uncooked, error?}]}` |

A `material` layer's `texture` is a built-in set or a project texture-set
folder under `assets/` (issue #295; `engine/terrain/texture_set.hpp` has
the layout). `terrain.set` refuses a folder that is not in the project, or
one whose maps are neither cooked nor valid sources. The error names the layer,
the set and the missing map. An uncooked folder is accepted, and its layer draws
untextured until `quat-cook --terrain-set <folder>` runs. The MCP
`terrain_set` tool runs the cook itself before sending the call.
`terrain.texture_sets` lists the built-in names and the project folders
that hold a `terrain_set.json`, cooked maps, or images named like an albedo
and a normal map (a fresh `asset_import`).

Vista fields (`"synthesis": "vista"`):

| Field | Range | Default | Meaning |
|---|---|---|---|
| `relief` | 1..6000 m | 2600 | highest peak above the valley floors |
| `ridge_sharpness` | 0..1 | 0.6 | rounded crests .. knife-edge arêtes |
| `detail` | 0..0.5 | 0.1 | ridged detail, fraction of the relief |
| `gullies` | 0..2 | 0.5 | gully-filter strength |
| `world_seed` | u32 | 7 | the whole-world pass (ranges, valleys) |
| `world_size` | 4000..131072 m | 49152 | side of the world square |
| `world_resolution` | 65..1025, odd | 513 | world-map texels per side |
| `uplift` | 0..4 | 1 | uplift belt strength |
| `stream_power_steps` | 0..4000 | 1000 | world-pass erosion steps |
| `stream_power_k` | 0.05..8 | 1 | fluvial erodibility |

The world pass is solved once per world on the CPU, and its cost is
`world_resolution² × stream_power_steps`, capped at 1025² × 1000. A request
over the cap fails, and the error names both fields and the largest
`stream_power_steps` that fits, e.g. 3992 at 513.

Erosion strength and iterations are the existing `erosion_rate`,
`erosion_capacity` and `erosion_steps` fields; both modes use them. A vista
tile erodes blocks about 1.4 times its resolution, so `resolution² ×
erosion_steps` must fit the grid-erosion limit at that block size: 1025 at
2500 steps.

## Behaviour-tree authoring (ROADMAP A7)

Methods that build, inspect and edit an entity's behaviour tree — the same
graph the editor's Behaviour panel (G2) shows. Contract first: the engine
(`src/remote/world/behavior_commands.cpp`, on the graph model in
`engine/scene/bt_graph.hpp`) and quat-mcp's `bt_*` tools follow this table.

| Method | Params | Result |
|---|---|---|
| `bt.leaves` | — | `{kinds:[{name, min_children, max_children, help}], leaves:[{name, help, params:[{name, type, default, min?, max?, optional, help}]}]}` |
| `bt.get` | `{entity}` | `<tree view>` |
| `bt.set` | `{entity, tree, enabled?}` | `<tree view>` |
| `bt.add_node` | `{entity, parent, index?, kind, leaf?, params?, children?}` | `<tree view>` + `node` (the new id) |
| `bt.remove_node` | `{entity, node, keep_children?=false}` | `<tree view>` |
| `bt.move_node` | `{entity, node, parent, index?}` | `<tree view>` |
| `bt.set_params` | `{entity, node, params:{name: number \| null}}` | `<tree view>` |
| `bt.status` | `{entity}` | `{entity, playing, enabled, compiled, tick, root_status, nodes:[{id, path, status}]}` |

`<tree view>` is `{entity, enabled, compiled, parse_failed, root, nodes:[{id,
kind, leaf?, params?, children:[ids], path, position:[x, y]}], issues:[{node,
path?, message}], tree}`: `nodes` in depth-first pre-order (the order the
runtime compiles them in), `root` the root's id (null for an empty tree),
`tree` the tree JSON without the editor's layout field, `issues` what keeps
the stored tree from running (empty for a valid tree).

- **Trees** are the runtime's JSON (`engine/scene/behavior.hpp`):
  `{"type": <kind>, "children": [...]}` for composites, `{"type": "leaf",
  "name": <leaf>, <param>: <number>...}` for leaves. `bt.leaves` lists the
  kinds and every leaf with its parameters (defaults, ranges, which may be
  omitted) from the runtime's reflection table. `tree` may be an object or
  its JSON text. Parameters a leaf node omits take the leaf's default.
- **Node ids** are stable: they are stored with the layout in the tree's
  root `"editor"` field (the Behaviour panel's ids and positions), kept by
  every edit, and new nodes get the next unused id. A tree written without
  that field gets ids 1..N in pre-order. `bt.set` with a tree of the same
  shape as the current one (same kinds, leaves and child counts in pre-order,
  e.g. only parameters changed) keeps the current ids and layout. `path` is
  the node's place in the tree JSON (`root.children[1].children[0]`), the
  same spelling runtime parse errors use.
- **Validation.** Every write validates the resulting tree first (and then
  compiles it with the runtime, the final authority) and never stores an
  invalid tree: a failure is `invalid_params` whose message names each
  problem with the node's id and path (`node 4 at root.children[1]:
  wait.seconds: expected a number in [0, 1000000]`), with the same list as
  `data: {issues:[{node, path, message}]}`. Unknown kinds, leaves and
  parameters list the known ones. A successful write sets
  `BehaviorTree::source` and recompiles, exactly like the panel and the
  inspector (the tree restarts from its root); `bt.set` creates the
  `behavior` component when the entity lacks it, the other methods answer
  `not_found` then.
- **Edits.** `parent`/`node` are node ids. `index` is the position among the
  parent's children once the node being placed (and, for `bt.add_node`, any
  adopted children) has been taken out; it defaults to the end. `bt.add_node`
  adds a leaf (`kind: "leaf"`, `leaf`, `params`) or a composite whose
  `children` are tree-JSON node objects (new subtrees) or ids of existing
  nodes (moved under it with their subtrees — e.g. wrapping a node in an
  inverter). `parent: null` makes the new node the root: allowed for an
  empty tree, or when it adopts the current root. `bt.remove_node` removes
  the node with its subtree, or with `keep_children` splices its children
  into its place; the root can only be removed with `keep_children` when it
  has exactly one child. `bt.move_node` re-parents or re-orders a node with
  its subtree (cycles are refused). `bt.set_params` merges leaf parameters:
  a number sets one, `null` removes it (back to the default).
- **Layout.** A tree whose layout is the automatic one stays automatically
  laid out after an edit; otherwise new and moved nodes are placed between
  their siblings below their parent, and the whole tree is re-laid out only
  if sibling order on screen would no longer match child order (the panel
  orders children by x).
- **Status.** `status` per node is what it returned on the tree's last tick:
  `running`, `success`, `failure`, or `idle` (not reached that tick).
  `root_status` is the root's. Trees tick only during Play, so outside Play
  the last tick of the previous session (or nothing) is reported;
  `tick` counts ticks since the tree was compiled. `compiled: false` (not
  ticked since the last change) reports no nodes. Edits work during Play
  too (the tree restarts from its root), but like every edit made while
  playing they are undone when Play stops and the editor restores the scene
  it started from.
## Material shaders (ROADMAP A6)

A model (or a person) can author **material shaders**: Slang modules that
compute a surface — albedo, normal, metallic, roughness, occlusion, emission,
alpha — from the shading point, the entity's material parameters and time.
They are compiled by the running engine (shader hot reload, R2), assigned to
entities through the `primitive` component, and swapped into the running
renderer without a restart.

### How a material shader plugs in

```
assets/shaders/lib/material.slang          IMaterial, MaterialInput, SurfaceSample, StandardMaterial
assets/shaders/lib/gbuffer_common.slang    the GBuffer pass, generic over M : IMaterial
assets/shaders/gbuffer.slang               built-in program: gbuffer_evaluate<StandardMaterial>
assets/shaders/lib/material_pass_gbuffer.slang
                                           driver: entry points + `extern struct SurfaceMaterial : IMaterial`
assets/shaders/materials/<name>.slang      a material: `struct X : IMaterial {...}`
                                           and `export struct SurfaceMaterial : IMaterial = X;`
assets/shaders/templates/material.slang    the starter module (shader.template)
cooked/shaders/materials/<name>.gbuffer.spv (+ .json reflection)
```

- **Interface.** `IMaterial` has one static function,
  `SurfaceSample evaluate(MaterialInput input)`. `MaterialInput` carries `uv`,
  `world_pos`, `normal` (world, unit), `view_dir` (toward the camera), `time`
  (seconds), `params` (the entity's `PbrMaterialParams`, including two free
  `shader_params` vec4s) and `standard` — the built-in glTF PBR result at that
  point, textures applied, so a material can start from it and change only what
  it is about (unused parts are compiled out). The built-in material is
  `StandardMaterial`, which returns `standard` unchanged: the built-in and the
  authored programs run the same pass code.
- **Link-time specialisation, one program per material.** A material is
  compiled with one slangc run per pass variant: the material source plus the
  variant's cooked driver module
  (`slangc -I lib -I cooked <name>.slang cooked/material_pass_gbuffer.slang-module ...`; the search paths must come first).
  The driver declares `extern struct SurfaceMaterial : IMaterial` and the
  material exports it, so the program is linked and specialised by Slang — no
  source splicing, no `#ifdef`s, and the generated code is what a hand-written
  pass for that material would be. Errors point into the material's own file
  with line and column. Every program has exactly the built-in program's
  pipeline layout (the parameters live in `gbuffer_common.slang`); a material
  cannot declare resources of its own — the registry and the renderer both
  check the reflection against the built-in program and reject a misfit.
- **Trade-off.** This is "one pipeline per material shader": each authored
  material costs one SPIR-V program and one graphics pipeline per pass variant,
  and the GBuffer pass binds one pipeline per material shader in use each frame
  (draws are grouped by program; the material descriptor set and push constants
  are shared). The alternative — one über-pipeline that branches on a material
  id, or dynamic dispatch through an existential `IMaterial` — keeps a single
  pipeline but makes every pixel pay for the union of all materials (registers,
  divergence) and forces a full pass recompile for any edit. Authored materials
  are few and edited often, so per-material programs win: compile ~0.3–1 s per
  edit on a worker thread, pipeline creation once, zero cost to other
  materials.
- **Deferred only (v1).** Material shaders run in the GBuffer pass, so they are
  lit, shadowed, reflected, bloomed and exposed like everything else; emission
  goes to a new GBuffer target the lighting pass adds. Their `alpha` is a
  cutout (below 0.5 discards the pixel); a `primitive` with a material shader
  never routes to the blended forward pass, and shadow casting ignores the
  cutout (a cut-out hole still casts the mesh's shadow). Shadow and forward
  (blended) variants are a follow-up (ROADMAP A6): the variant table
  (`include/engine/rhi/material_shader_names.hpp`) and the compile path already
  handle several drivers per material.
- **Selection.** `primitive.shader` (also on `instanced_mesh`'s primitive
  fields) names the material shader; `"standard"` / `""` is the built-in.
  `primitive.shader_params` is up to 8 numbers filling
  `params.shader_params[0..1]` in order. Entities that name a shader that is
  not (yet) compiled render with the built-in program; the renderer retries
  every 30 frames, so a shader created after the assignment appears on its own.
  `MaterialInput::time` is seconds since the renderer started. A per-entity
  `material` override (A8) draws a derived copy that keeps the shader and its
  `shader_params` (they are not override fields — edit them on the
  `primitive`); the overridden factors reach the shader through
  `MaterialInput::params` and `standard`.
- **Transactional edits.** `shader.create` / `shader.update` write the file,
  have the hot reload service compile it, and reply when the compile finished.
  A failed create deletes the file again; a failed update restores the previous
  text (which recompiles, so the status returns to it). The cooked programs are
  only replaced by a successful compile, so the previous version keeps
  rendering throughout. Operations run one at a time, in request order.

### Methods

| Method | Params | Result |
|---|---|---|
| `shader.list` | — | `{shaders:[{name, builtin, path, state, reloads, errors}], can_compile}` |
| `shader.get` | `{name}` | `{name, builtin, path, state, reloads, errors, source, diagnostics, log}` |
| `shader.template` | — | `{source, save_as}` |
| `shader.create` *(deferred)* | `{name, source}` | `{name, path, ok, errors, diagnostics, log}` (+ `kept_previous:false` when not ok) |
| `shader.update` *(deferred)* | `{name, source}` | same; `kept_previous:true` when the old version was restored |
| `shader.delete` | `{name}` | `{deleted, entities_reset}` |

- **Names** are lowercase identifiers (`[a-z][a-z0-9_]*`, at most 48
  characters): the file stem under `assets/shaders/materials/`, so a name can
  never address a path elsewhere. `standard` and the names of shader library
  modules (`material`, `pbr`, ...) are reserved. `source` is at most 256 KiB.
- **Source confinement.** slangc would read any file a source names, and its
  diagnostics would echo the lines back, so the source is checked before it is
  written: outside comments and string literals it may contain no `#`
  (preprocessor directives), no `__include`, no backslash, and every
  `import` must be `import <name>;` with `<name>` a shader library module.
  Anything else is `invalid_params` naming the line (`source line N: ...`);
  nothing is written.
- **`state`**: `builtin`, `cooked` (as built offline, not recompiled this
  run), `compiling`, `ok`, `error` (the last compile failed; the previous
  version is what runs), or `not_compiled` (no cooked program and no compiler
  in this run).
- **A compile failure is a result, not an RPC error**: `ok:false` with the
  diagnostics. Each diagnostic is `{severity, message, file?, line?, column?,
  code?, source_line?}` — `file` project-relative, `line`/`column` 1-based from
  slangc's caret line, `code` slang's diagnostic id; link errors have no
  location. A misfit layout (the material declared its own resources) is an
  error diagnostic without a location. `log` is slangc's full output with
  project paths shortened. A compile that does not finish in time (slangc is
  killed after the compiler's timeout; the registry waits a little longer from
  when the compile started) is reported the same way, `ok:false` with an error
  diagnostic, and undone like any failed compile.
- **Errors**: `invalid_params` (bad name / source, reserved name),
  `not_found` (`shader.get` / `update` / `delete` of an unknown name),
  `failed` (`shader.create` of an existing name — use `shader.update`; a
  delete while that shader is compiling; file system errors), `unavailable`
  (no registry in this engine, or
  `create` / `update` while shader hot reload is off — run with
  `QUAT_SHADER_HOT_RELOAD=1`, the default in editor builds).
- **`shader.delete`** removes the source and its cooked programs and resets
  every `primitive.shader` (and `instanced_mesh` primitive) that named it to
  the built-in, reporting how many.

Typical loop: `shader.template` → edit → `shader.create` → read `diagnostics`,
fix, `shader.update` → `scene.update {entity, components:{primitive:{shader,
shader_params}}}` → `render.screenshot` → iterate.

## Gameplay scripts (ROADMAP G7)

Lua script files under `assets/scripts/` (the language reference is
[scripting.md](scripting.md)); entities run them through the `script`
component (`scene.create` / `scene.update`). Contract for the engine
(`src/remote/world/script_commands.cpp`) and quat-mcp's `script_*` tools:

| Method | Params | Result |
|---|---|---|
| `script.list` | — | `{scripts:[{path, bytes, entities, status?}], running}` |
| `script.get` | `{path}` | `{path, source, entities, status}` |
| `script.create` | `{path, source}` | `{path, bytes, entities, running?, status?}` |
| `script.update` | `{path, source}` | same as `script.create` |
| `script.delete` | `{path}` | `{path, deleted, entities_still_using}` |
| `script.check` | `{source, path?}` | `{ok, line?, message?}` |

`status` is `{state: "ok" \| "error", message?, instances, failed, reloads}`
(null before the runtime has seen the file); `entities` counts the entities
whose `script` component uses the file; `running` is true while a play
session runs scripts.

- **Paths** are relative to `assets/scripts/`, end in `.lua` and use only
  `[A-Za-z0-9_.-]` segments separated by `/` (no `.` / `..` segments); a
  path whose existing prefix resolves outside the directory (a symlink) is
  refused. Parent directories are created.
- **Sources** are at most 256 KiB of text. `script.create` / `script.update`
  compile the source first: a syntax error is `invalid_params` with the
  message `syntax error at line N: <path>:N: <Lua's message>` and `data:
  {path, line}`, and nothing is written. Writes go through a temporary file
  and a rename.
- `script.create` refuses an existing file (`failed`), `script.update` a
  missing one (`not_found`).
- `script.update` (and `script.create`) hot-reload the file at once: while
  playing, every instance restarts with the new code; a file that fails to
  load at run time (an error in its top-level code) keeps the previous
  version running and its `status` carries the error. Runtime errors from
  callbacks are in `debug.log` (category `script`) and in `status`.
- `script.delete` does not detach the file from entities; running instances
  keep their loaded code until the session ends.

## Script debugging (A14.2)

Issue #327. Running gameplay scripts, inspected and driven in play mode.
The sandbox and the threat model are in
[scripting.md](scripting.md#debugging-scripts). Outside play mode each method
fails with `failed` ("scripts run in play mode"); without a script runtime,
`unavailable`.

| Method | Params | Result |
|---|---|---|
| `script.inspect` | `{entity, path? ("a.b" or ["a", "b"]), depth?=3 (1..8), max_entries?=200 (1..2000)}` | `{entity, script, failed, value, truncated}` |
| `script.call` | `{entity, fn, args?: [values] (at most 16)}` | `{results, truncated}` |
| `script.eval` | `{code (at most 16 KiB), entity?, instructions?=1000000}` | `{values, output: [lines], truncated}` |

- **Conversions:** `value`, `results` and `values` are JSON. `vec3` values
  become `[x, y, z]`, quaternions `{quat: [x, y, z, w]}` and entities
  `{entity: id}`. Functions show as `"<function>"`, cycles as `"<cycle>"`
  and tables past `depth` as `"<table>"`; `truncated` says something was
  cut. `args` convert the other way, so `[x, y, z]` arrays become `vec3`.
- **Bounds:** strings are cut at 1 KiB, and one reply carries at most 1 MiB
  of strings and keys. `results` and `values` hold at most 64 return values
  and 200 entries in all (inspect: `max_entries`).
- **`script.call` rules:** `fn` must be an identifier naming a Lua function
  in the script's `self` or module table, read raw. Anything else fails, and
  so does a function erroring or hitting a limit, which also disables the
  instance.
- **`script.eval` limits:** `instructions` is capped at the callback
  budget. The snippet's `print` lines come back in `output` (at most 200
  lines and 16 KiB); compile errors and limits fail with `failed` and the
  message.
- **Log tagging:** `log.*` and errors from `script.call` and `script.eval`
  with an `entity` carry that entity, as callbacks do (`debug.log {entity}`).

### Breakpoints and watches (#331)

A breakpoint or watch stops the game: the simulation clock pauses at the end
of the frame where it fired (a callback cannot be suspended mid-frame), so
`debug.resume` continues and `debug.step` advances frame by frame. A stop
drops the steps a `debug.step` had queued behind it (that call replies with
`cut_short: true`), and breakpoints fire only in simulated frames: a line
that `script.call` or `script.eval` runs while the game is paused is not a
hit. A stop
notes a `script_stopped` scene event (`events.poll`); `script.debug` says
where. Mechanics and guarantees are in
[scripting.md](scripting.md#breakpoints-and-watches).

| Method | Params | Result |
|---|---|---|
| `script.break` | `{file, line, condition?}` or `{remove: id\|"all"}` | `{breakpoint:{id, file, line, condition?, hits}, breakpoints}` or `{removed, breakpoints}` |
| `script.watch` | `{expr, entity, break?="change"\|"true"\|"never"}` or `{remove: id\|"all"}` | `{watch:{id, expr, entity, break, value, evaluated}, watches}` or `{removed, watches}` |
| `script.debug` | `{}` | `{running, breakpoints:[{..., error?}], watches:[{..., error?}], stopped, paused?}` |

- **`script.break`:** `file` is a script path relative to `assets/scripts/`
  (as `script.list` shows it), `.lua`, existing; `line` is within it;
  `condition` (at most 1024 characters) must compile as a Lua expression.
  Breakpoints work outside play mode and persist across Play / Stop.
  Errors are `invalid_params`.
- **`script.watch`:** needs play mode (`failed` otherwise); watches end
  with the session.
- **`stopped`:** `{id, reason:"breakpoint"|"watch", breakpoint|watch: id,
  entity (null for a stop while a module first loads), file, line?, stack?,
  watches}`. `stack` lists the frames innermost first, `{function, path?,
  line?, locals?}`, at most 16 frames and 64 locals each (tables two
  levels deep, 64 entries). A stop lasts until the next simulated frame.

## Profiling (ROADMAP R4)

The built-in frame profiler (`engine/core/frame_profiler.hpp`, see
[`profiling.md`](profiling.md)) over the remote endpoint; quat-mcp's
`profile_*` tools follow this table. Times are milliseconds rounded to
microseconds (per-frame lists to 0.01 ms).

| Method | Params | Result |
|---|---|---|
| `profile.frame` | `{sort?="cost", kind?="all", limit?=30}` (limit 1..200) | `{frame, window, frames, fps, frame_ms:{total, cpu, gpu, wait}, gpu_timing, zones:[{name, kind, cpu?:{avg, p95, max}, cpu_self?:{avg, p95, max}, calls?, gpu?:{avg, p95, max}}], zones_matched, counters:{...}}` |
| `profile.capture` | `{frames?=120, budget_ms?=16.667, top?=10}` (frames 1..1000, budget 0.1..1000 ms, top 1..50) | `{id, status:"recording", frames, budget_ms, gpu_timing}` |
| `profile.result` | `{id}` | `{id, status:"recording", frames, frames_done, waiting_for_gpu}` or the summary below |
| `profile.counters` | — | `{frame, counters:{...}, gpu_memory:{device_local_usage_mib, device_local_budget_mib, heaps:[...]}\|null, entities:{...}}` |
| `profile.reset` | — | `{reset:true, frame}` |

- **Frame times.** `frame_ms.total` is the wall time between frames, `wait`
  the time the main thread blocked on the GPU or the display (the frame
  fence, image acquire and present: zones of kind `wait`), `cpu` = total −
  wait, `gpu` the GPU time from the frame's first to its last timestamp.
  Each is `{avg, p50, p95, max}` over the window (240 frames), or `null`
  before any sample. `gpu_timing` is `"ok (...)"` or why GPU timing is off
  (no timestamps on the graphics queue).
- **Zones.** `kind` is `pass` (one render-graph pass: `cpu` is the time to
  record it, `gpu` its GPU time between timestamps, barriers included),
  `system` (a scene system per call site; physics sub-steps of one frame are
  summed), `scope` (frame loop, uploads, editor UI) or `wait`. Zones nest:
  `cpu` is inclusive (the zones nested inside counted too), `cpu_self` the
  zone's own time without them, so `cpu` rows do not add up and causes rank
  by `cpu_self`. GPU zones (passes) do not nest. A zone's statistics are per
  frame it ran in, over its last 240 runs (a zone that runs every 30 frames
  averages its runs, not 240 frames); a zone that has not run for a window's
  worth of frames is dropped. `sort` is `cost` (the larger of CPU self and
  GPU average), `self`, `self_p95`, `self_max`, `cpu`, `cpu_p95`, `cpu_max`,
  `gpu`, `gpu_p95`, `gpu_max` or `name`; `kind` filters
  by `all`, `pass`, `system`, `scope` or `wait`; `zones_matched` counts the
  rows before `limit`.
- **Captures.** `profile.capture` starts recording with the next frame and
  answers at once; the handler never waits. One capture records at a time
  (another `profile.capture` fails with `busy` and names it). The capture
  finishes when its frames have closed and their GPU timings arrived (one or
  two frames later), or 8 frames after the CPU side finished if GPU timings
  stop arriving. The summary:
  `{id, status:"done", frames, first_frame, budget_ms, frame_ms:{total, cpu,
  gpu, wait}, gpu_frames, top_by_total:[zone], top_by_p95:[zone],
  spikes:{count, worst:[{frame, total_ms, cpu_ms, gpu_ms, zones:[{name,
  self_ms, ms, on:"cpu"|"gpu"}]}]}, per_frame:{total_ms:[...], gpu_ms:[...]}}`
  with `zone` = `{name, kind, frames, cpu?:{total, avg, p95, max},
  cpu_self?:{...}, gpu?:{...}}` (statistics over the frames the zone ran
  in). Rankings use the larger of the CPU self and GPU value, so a wrapper
  zone does not outrank the work nested inside it. A spike is a frame whose
  wall or GPU time exceeds `budget_ms`; `worst` lists up to 10 of them,
  worst first, each with its three costliest zones by own time (`self_ms`;
  `ms` is inclusive; wait zones excluded).
  `gpu_ms` entries are `null` for frames without GPU timing. The last 8
  summaries are kept; an unknown or dropped id is `not_found`.
- **Counters.** `counters` holds the last frame's values of every
  `QUAT_PLOT`: `draws`, `instances`, `triangles` (scene meshes after
  batching; shadow casters only while the cascades render), `vram_usage_mib`
  and `vram_budget_mib` (device-local heaps). `gpu_memory.heaps[]` is
  `{heap, device_local, size_mib, budget_mib, usage_mib, allocated_mib,
  used_mib, allocations}` (budget / usage from `VK_EXT_memory_budget` when the
  device has it, VMA's estimate otherwise). `entities` counts entities by
  component (`total`, `meshes`, `skinned`, `instanced_meshes`,
  `instance_placements`, `point_lights`, `rigid_bodies`, `characters`,
  `nav_agents`, `behaviors`, `scripts`, `particle_emitters`,
  `audio_sources`).
- **Reset.** Clears the rolling statistics, counters and every capture
  (recording or finished); capture ids keep counting.

## Asset downloads (quat-mcp only, ROADMAP A9)

The engine never downloads anything. quat-mcp's `asset_search` /
`asset_fetch` talk to the public Poly Haven API themselves
(`tools/quat-mcp/src/assets/`): search filters `/assets?t=models` by keyword
and category and reports per-resolution download sizes from `/files/<id>`;
fetch downloads the glTF and its `include` files into
`<project>/assets/meshes/polyhaven/<id>/` (`--project-root`, default the
current directory). Ids must be Poly Haven slugs and every path from the API
must be a plain relative path (no `..`, absolute, hidden or backslash
components); every URL (and redirect, at most 3) must be https on
`dl.polyhaven.org` or the API's host, or share the configured API's exact
origin; every non-`data:` `buffers[].uri` / `images[].uri` of the glTF
(percent-decoded) must name one of the downloaded files; the declared total is capped (`--asset-max-mb`, default 512)
before anything is downloaded, and each file must match its declared size
and MD5. Files land in a staging directory private to the request (concurrent
fetches of one model never share it) that is moved into place only
when everything verified, next to `LICENSE.md` (CC0, authors, source) and
`polyhaven.json` (provenance). With `quat-cook` on PATH the model is also
cooked to `<id>.glb`. The folder is gitignored. The engine then loads the
files through `asset.spawn_model` / `instanced_mesh` like any other model.

`asset_import` (#293) is the general path. It imports from Poly Haven, ambientCG, Kenney, Quaternius, Poly Pizza, Sketchfab, OpenGameArt, any https URL, or a local file. It works in two calls: a `preview` that resolves the asset and writes nothing, then an import of the returned `plan`, which the user confirms. The confirmation question names the licence and size.

FBX packs (#338) are converted to GLB on import by the engine's `quat-cook --fbx`. A local file's preview lists its FBX files and inspects the first few (`fbx`: meshes, skins, clips, materials, conversion notes); the import report lists every conversion. A pack the user bought can be declared as `license: {"kind": "commercial", "name", "proof"?}`, for local files only. The question then says the files are not redistributable. The import gets `redistributable: false` in `provenance.json`, a `.gitignore`, its files' hashes in the committed `assets/.restricted-hashes`, and no credits line; in a package its models and their textures ship cooked, loose images and audio the game uses directly ship in their runtime format, and source files never ship. See [asset-import.md](asset-import.md).

Code layout (`tools/quat-mcp/src/assets/`):
- `sources/`: one adapter per site.
- `import/`: the staged import, with provenance and credits.
- `archive.rs`: zip unpacking with zip-slip, symlink, size, entry-count and extension checks.
- `fbx.rs`: FBX conversion through `quat-cook --fbx` (behind the `FbxConverter` trait) and the preview inspection.
- `validate/`: glTF bounds, image decoding, and HDR/EXR/KTX2/audio headers.
- `license.rs`: SPDX licences, refusals, and declared commercial licences.

`tools/quat-mcp/README.md` ("Importing assets") lists the sources and the keys they need. As with `asset_fetch`, the engine only ever loads files that are already in the project.

## Physics control (ROADMAP A10.1)

Runtime control of the simulation. The engine side is
`src/remote/world/physics_*.cpp` on `PhysicsWorld`'s body-control, query
and joint API, which G7 Lua scripts call too. quat-mcp's `physics_*`,
`events_poll` and `character_move` tools map 1:1 onto these methods
(design: [`research/mcp-gameplay-control.md`](research/mcp-gameplay-control.md)).
Bodies exist only while playing (or in the physics demo modes). Without
them, every method except the gravity pair answers `unavailable` with the
hint to call `sim.play`. Entities are ids or unique names.

| Method | Params | Result |
|---|---|---|
| `events.poll` | `{stream?="physics"\|"scene", since?=0, max?=200 (1..2000), kinds?:[<kind>, ...], entity?}`; physics kinds `contact_added\|contact_removed\|trigger_enter\|trigger_exit`, scene kinds (A11.2) `entity_created\|entity_destroyed\|component_changed\|scene_changed\|scene_loaded\|selection_changed\|script_changed\|shader_changed` and gameplay kinds (A14.2) `script_error\|play_started\|play_stopped\|sim_paused\|sim_resumed\|bt_status\|script_stopped` | `{events:[{seq, kind, time_s, entity_a, entity_b, name_a?, name_b?, point?, normal?, impulse?, components?, count?, log_seq?, status?, stop?}], cursor, more, dropped, oldest_seq, last_seq, capacity, stream, run}` |
| `physics.contacts` | `{entity}` | `{entity, contacts:[{kind:"contact"\|"trigger", entity, name?, point, normal, age_s, sleeping}], total, truncated?}` |
| `physics.get` | `{entity}` | body: `{entity, name, kind:"body", motion_type, layer, sensor, sleeping, mass, linear_velocity, angular_velocity (deg/s), speed, position, friction, restitution, gravity_factor, linear_damping, angular_damping}`; character: `{kind:"character", position, velocity, on_ground, move, speed, layer}` |
| `physics.set` | `{entity, linear_velocity?, angular_velocity? (deg/s), motion_type?, gravity_factor? [-10,10], friction? [0,10], restitution? [0,1], linear_damping? [0,100], angular_damping? [0,100], wake?}` | the body as `physics.get`, or `{entity, rebuilt:true, motion_type}` when the change rebuilds it |
| `physics.apply` | `{entity, impulse \| force \| angular_impulse \| torque, at_point?, duration_s? (force/torque, 0.0001..10, default 1/60)}` | the body as `physics.get` plus `applied` (and `duration_s`) |
| `physics.get_gravity` | — | `{gravity, magnitude}` |
| `physics.set_gravity` | `{gravity:[x,y,z]}` (\|g\| ≤ 1000) | `{gravity, magnitude}` |
| `physics.raycast_all` | `{origin, direction, max_distance?=1000, layers?, max_hits?=32 (1..256)}` | `{hits:[{entity, name, kind, layer, point, normal, fraction, distance}], count}` nearest first |
| `physics.overlap` | `{shape: sphere\|box\|capsule, radius? \| half_extents?, half_height?, position, rotation? (Euler deg), layers?, max_hits?}` | `{hits:[{entity, name, kind, layer, point, normal, penetration}], count}` deepest first |
| `physics.shape_cast` | `{shape..., from, to, rotation?, layers?, max_hits?}` | `{hits:[{..., fraction, distance, penetration?}], count}` nearest first |
| `character.move` | `{entity, velocity? \| target?, jump? (true = 5 m/s, or (0, 50] m/s), duration_s? (0.01..60)}` | `{entity, position, velocity, on_ground, move, target?}` |

- **Events.** The physics world collects contact callbacks on Jolt's
  worker threads without a lock. Each one appends to a fixed per-step
  buffer with one atomic increment; two buffers alternate. After every
  fixed step the calling thread resolves them into one event per body
  pair: `contact_added` when two bodies start touching, `contact_removed`
  when they stop or one is removed. A body falling asleep does not end
  its contacts. `trigger_enter` / `trigger_exit` have the trigger volume
  as `entity_a`. The frame loop pushes them into the engine event ring
  (`engine/core/event_ring.hpp`, 8192 events) after each physics update.
  `impulse` is Jolt's estimate of the impact impulse (N·s) from the
  pre-contact velocities. `point` comes with added / enter events,
  `normal` and `impulse` with `contact_added`. `entity_*` is null for
  unowned bodies (terrain). Tail the ring with `since` = the previous
  `cursor`. `dropped` counts sequence numbers in `(since, cursor]` that
  can no longer be read: overwritten by the ring, or lost because a step
  produced more than 4096 callbacks. Filters apply before `max`, and the
  cursor stops after the last event returned when `more` is true.
- **Scene changes (A11.2).** The scene's change log
  (`engine/scene/scene_changes.hpp`) records what changed during a frame
  and flushes it once per frame, before the remote poll, into a ring of its
  own (`core::scene_event_ring()`, read with `stream: "scene"`), so heavy
  scene editing or scripted writes never evict physics events and each
  stream's `dropped` counts only its own losses. A kind of the other stream
  is refused. `run` is the ring's random id (16 hex digits): a reader whose
  cursor came from another run (an engine restart) starts again from 0. Entity creation and removal come from entt signals on `Transform`,
  component writes from the codec (`apply_component` / `remove_component`:
  scene files, remote requests, batches) and from the editor inspector,
  and viewport gizmo, where an edit names no component (gizmo moves name
  `transform`). `Scene::set_parent` reports the child and both parents,
  renames (`Name` updates, editor renames) report the entity. The
  environment writes (`time.set` / `time.skip`, `season.set`,
  `weather.set`, the Lua `time` / `season` tables, and the editor's World
  Clock / Season / Climate inspectors and Sun / Time of Day / Weather
  sections) can move the world clock, its sun light, the season and the
  weather together, so they report all of them; `environment.set` reports
  the sun it sets. A remote dynamic mesh store write that succeeds
  (`geometry.generate` with an `id`, `mesh.dynamic.set` /
  `update_vertices` / `remove`) changes what every entity showing that mesh
  draws, so it reports each of them as a `dynamic_mesh` change; a refused
  write, or a remove that removed nothing, reports nothing. The same writes
  from gameplay (the Lua `geometry` table, game modules) are not reported.
  The season system reports its discrete transitions:
  a new season (the dominant weight), season year or local day marks the
  season entity, and a new weather period (`weather_auto`: say clear to
  rain) marks the weather entity and the season. That is a few events per
  in-game day. Scatter brush strokes (`scatter.stroke` /
  `scatter.undo`, the Lua `scatter` table) report the entity's
  `scatter_brush` once per stroke or undo that changes it; the placements
  they regenerate on the next frame are derived output and are not reported
  separately, like any scatter regeneration. Not reported, by design: the simulation's continuous writes
  (physics and animation syncing `Transform`, script `set_position` /
  velocities, script and game-module dynamic mesh writes, the world clock, season and weather systems advancing time),
  which change every frame and are read with `debug_watch` /
  `physics_get` / `time.get` / `season.get`. Events are coalesced: at most one per
  entity and frame (`entity_created` wins over edits, an entity created and
  destroyed in the same frame is not reported), `component_changed` lists
  the codec names it knows in `components`, and a frame that touches more
  than 256 entities pushes one `scene_changed` with the `count` instead.
  `scene_loaded` (a scene file loaded, a new scene, Stop restoring the
  edit scene) replaces the frame's entity events. `selection_changed` has
  the editor selection as `entity_a` (null: none). `script_changed` and
  `shader_changed` follow `script.*` / `shader.*` writes and deletions.
  **Gameplay events** (A14.2, #330) are never coalesced. At most 512 per
  frame; the rest count as `dropped`.
  - `script_error`: `entity_a`'s script stopped; `log_seq` is the
    `debug.log` line with the error.
  - `play_started` / `play_stopped` and `sim_paused` / `sim_resumed`:
    noted when the state changes, whoever changed it (remote, editor,
    script).
  - `bt_status`: `entity_a`'s behaviour-tree root changed `status`
    (`success`, `failure`, `running`). Changes only, not every tick.
  - `script_stopped`: a script breakpoint or watch stopped the game
    (#331); `stop` is the stop's id, `entity_a` the script's entity.
  `time_s` of scene events is engine run time. quat-mcp turns these events
  into MCP resource updates.
- **Contacts now.** `physics.contacts {entity}` lists the contacts going
  on now that involve the entity's bodies, from the contact tracking behind
  the contact events (`PhysicsWorld::contacts_of`). Each has:
  - the other side (`entity` null for unowned static geometry such as
    terrain);
  - where it began (`point`, `normal` from this entity towards the other);
  - its `age_s` in simulated seconds;
  - `sleeping`, when a body fell asleep while touching (the contact holds).
  It returns at most 256, oldest first, with `total` (all of them) and
  `truncated` past that. It is play mode only
  (`unavailable` otherwise).
- **Bodies.** `physics.*` resolve the entity's `RigidBody`. An entity
  with only a `character` is pointed to `character.move` (`physics.get`
  reads characters). One without a body is told to add `collider` +
  `rigidbody`. A body not yet built (it is (re)built on the next
  simulated frame) answers `unavailable`. Velocities, impulses and forces
  need a dynamic body. The error names the current motion type.
  `physics.set` is atomic. Its tuning fields (`motion_type`,
  `gravity_factor`, `friction`, `restitution`, damping) are also written
  to the `rigidbody` component, the same fields scene files save. Stop
  reverts them with the rest of the play session. Dynamic ↔ kinematic
  switches in place; to or from `static` rebuilds the body. Forces and
  torques act on every fixed step for `duration_s` of simulated time
  (Jolt clears forces after each step, so the world re-applies them).
  Magnitudes are capped (|v| ≤ 1e4 m/s, spin ≤ 1e5 deg/s, impulses /
  forces / torques ≤ 1e7).
- **Gravity** is one scene setting (`scene::PhysicsSettings` in the
  registry context) used by Jolt and the character controllers, which fall
  with its vertical component. It works in edit mode. Scene files save it
  as a versioned `physics_settings` block; the play snapshot restores it on
  Stop. A change wakes sleeping bodies.
- **Queries** filter by collision layer: `static`, `dynamic`,
  `character`, `trigger`, `sensor`. The default is the solid three; add
  `sensor` to see trigger volumes. They return at most one hit per body.
  Characters are found through their inner bodies (`kind: "character"`).
  `kind` is `static_world` for unowned geometry. Shape dimensions a shape
  does not take are errors (a box has no `radius`).
- **Characters.** `character.move` sets the controller's walk:
  `velocity` (x/z, at most the controller's `speed`; `[0,0,0]` stops),
  or `target` (walk straight there at full speed and stop within 2 cm).
  `duration_s` limits a walk. `jump` applies on the next tick only if
  grounded. Characters with an active `nav_agent` (navigation steers them)
  or `NetDriven` ones (network players) are refused. Characters collide
  with each other (`CharacterVsCharacterCollisionSimple`) and carry a
  kinematic inner body, so dynamic bodies rest on them and sensors detect
  them.
- **Joints** are authored as the `joint` component through
  `scene.create` / `scene.update` (component reference in
  quat-mcp's `content/components.md`). `joint_system` builds the Jolt
  constraint in play mode once both bodies exist and one is dynamic, and
  rebuilds it when a body is rebuilt. `scene.get` shows `active`.

## Game projects and packaging (ROADMAP P4)

The game project the engine has open (`QUAT_GAME=<project dir>`, or the
player's own `game.json`) and packaging it into a standalone game for the
engine's OS (docs/game-packaging.md). The engine
(`src/remote/world/project_commands.cpp`) runs `quat-pack` in the background
(`engine/project/build_job.hpp`); quat-mcp's `project_*` tools follow this
table.

| Method | Params | Result |
|---|---|---|
| `project.info` | — | `{open, host_target, root?, game?, executable?, build?}` — `game` is `game.json` (defaults written out); `open:false` comes with a `reason` |
| `project.build` | `{target?, project?, output?="dist", config?="shipping", smoke_test?=false}` | `{job, state:"running", target, config, output, project}` |
| `project.build_status` | `{log_lines?=40}` (0..1000) | `{job, state, progress, step, steps, step_name, package?, folder?, error?, elapsed_s, log:[lines]}` |

- `target` is `linux-x64`, `windows-x64` or `macos-arm64`; anything but the
  engine's own OS fails (`failed`): a package needs that OS's player build
  and tools.
- `output` is relative to the game project and confined to it, and may not
  equal, lie inside or contain a content root or the start scene's folder
  (`invalid_params`, e.g. `output: 'assets/dist' is inside the content root
  'assets'`).
- `config` `development` packages `quat-player` (accepts `QUAT_REMOTE`);
  `shipping` packages `quat-player-shipping`, which has no remote control.
- `state` is `idle`, `running`, `succeeded`, `failed` or `cancelled`;
  `package` / `folder` are relative to the game project. A build while one
  runs fails (`failed`, naming the running job).
- Without a game project open, `project.build` needs `project`: a game
  folder under the project root (e.g. `"games/coin-collector"`). It is
  loaded and checked as the player loads it (`invalid_params` naming the
  problem). While a game is open, `project` must be omitted or name that
  game. A build without the `quat-pack` / `quat-player` executables next to
  the engine (or `QUAT_PACK` / `QUAT_PLAYER`) fails with the path it looked
  at.

## Project authoring (A14.3)

Issue #335: a game's own files, edited over remote. Every method validates
the whole result before it writes. On an error, which names the field, the
file stays as it was. Files are replaced atomically (written beside the
target, then renamed over it).

| Method | Params | Result |
|---|---|---|
| `input.define` | `{action?: {name, type, context?, bindings?, trigger?, modifiers?, press_point?}, context?: {name, active?, exclusive?, consume?}}` | `{action?: {name, replaced}, context?: {name, replaced}, file, actions, contexts}` |
| `input.remove` | `{action?: name, context?: name}` | `{removed_action?, removed_context?, file, actions, contexts}` |
| `project.set` | a JSON merge patch of `game.json`'s fields (`null` removes an optional one) | `{game, changed:[keys]}` |
| `asset.read_text` | `{path}` (under `assets/data/`) | `{path, bytes, text}` |
| `asset.write_text` | `{path, text}` (under `assets/data/`) | `{path, bytes, created}` |

- **Where writes go (all four editing methods):**
  - Into the open game's folder only. With no game open (`QUAT_GAME`
    unset), `input.define`, `input.remove`, `project.set` and
    `asset.write_text` fail with `failed` instead of writing into the
    engine's own data root. `asset.read_text` still reads.
  - Every write goes through `core::write_file_durably`: a fresh temporary
    created with `O_EXCL` (a planted file or symlink at a temporary name
    is never followed), fsync, rename, directory fsync. A crash leaves the
    old file or the new one, never a mix.
- **`input.define` / `input.remove`**
  - **What they edit:** the project's `assets/input/actions.json`, in the
    format [input.md](input.md) describes. An entry with an existing name
    is replaced.
  - **Validation:** the edited file is parsed as an action map, then merged
    over the engine's default map as the application loads it.
  - **On success:** the file is rewritten in canonical form, and the live
    `Actions` switches to the merged map (`set_map`). Players' rebinds of
    actions that still exist are kept; injections and the context stack
    reset.
  - **Errors:** a context still used by an action cannot be removed.
    Removing an engine default (not in the file) is `invalid_params` saying
    so.
- **`project.set`**
  - **Validation:** the patch is merged into the open project's canonical
    `game.json`, parsed with `parse_game_project`, then checked with
    `check_game_project`, the loader's on-disk checks: the engine range,
    and the start scene, icon, mcp folder and content roots under the
    game's root.
  - **Canonical rewrite:** `game.json` is rewritten from the parsed
    project (`game_project_json`), with two-space indents and keys in alphabetical
    order. The file's own formatting and key order
    are not kept, which is why the quat-mcp tool asks first.
  - **On success:** the file is written and the application adopts the
    project (`services.game_project_updated`).
    - At once: `project.info`, `project.build` (packaging reads `name`,
      `id`, `version`, `icon`, `content`, `modules`, `engine`) and later
      `project.set` calls.
    - On the next start: `window` (title, size, mode), `start_scene`,
      `debug_free_camera`, `modules` (native modules load at startup),
      `mcp` and `icon` (the window icon). The running engine keeps what
      it started with.
  - **Errors:** `format` cannot be set.
- **`asset.read_text` / `asset.write_text`**
  - **Scope:** text data files under `assets/data/` only (`.json`, `.txt`,
    `.csv`, `.md`; at most 1 MiB). The path is confined to the project root
    first, symlinks included. The `assets/data/` check then runs on the
    resolved path, so a data file or folder that is a symlink to elsewhere
    in the project (`assets/scripts`, say) is refused.
  - **Validation:** a `.json` file must parse.
  - **Writing:** missing folders are created.

## World clock (ROADMAP R22.1)

The scene's date, time and place: one `world_clock` component per scene
(`engine/scene/world_clock.hpp`). It advances with the simulation clock
(`debug.pause` / `step` / `time_scale` apply) × its own `time_scale`, and
while `enabled` and `drive_sun` it writes the scene's first `dir_light`:
direction toward the apparent Sun, intensity `sun_intensity` × the fraction
of the solar disc above the horizon. Disabled, nothing is touched.
`environment.set` refuses sun angles / intensity while the clock drives the
sun. An HDRI with its own sun outranks the clock (`environment.get`
`sun.source` is then `"hdri"`): the clock keeps advancing but its light is
not the one rendered.

Clock fields (also the `world_clock` component of the scene codec):
`enabled`, `datetime` (ISO-8601 `YYYY-MM-DDThh:mm[:ss[.fff]][Z|±hh:mm]`,
years 1800..2200; without a zone it is local time at `utc_offset_h`; a zone
also becomes the display zone unless `utc_offset_h` is given),
`utc_offset_h` (−14..14), `latitude_deg` (−90..90, north),
`longitude_deg` (−180..180, east), `north_offset_deg` (world rotation of
compass north; 0 = north is −Z, east +X), `time_scale` (clock seconds per
simulated second, 0..1e6; 0 freezes it), `fixed_day` (the time of day wraps
at local midnight), `drive_sun`, `sun_intensity` (0..1e5).

| Method | Params | Result |
|---|---|---|
| `time.get` | — | clock fields + `in_scene`, `entity`, `utc`, `julian_date`, `local_sidereal_time_deg`, `sun:{azimuth_deg, elevation_deg, direction, illuminance_lux, visible_fraction, sunrise, sunset, solar_noon, civil_dawn, civil_dusk, day_length_h?, polar}`, `moon:{azimuth_deg, elevation_deg, direction, illuminated_fraction, phase_angle_deg, phase, illuminance_lux, distance_km, moonrise, moonset}` |
| `time.set` | any clock field, plus `local_time` (`hh:mm[:ss]`, keeps the date) | `time.get` result; creates the clock (and a sun light when it drives one and the scene has none) |
| `time.skip` | `{hours}` (−87600..87600) | `time.get` result; `not_found` without a clock |

Azimuths are compass bearings (0 = north, 90 = east); elevations are
apparent (refracted), topocentric. Event times are local ISO-8601 strings
(null when the event does not happen that local day; `polar` is `"day"` /
`"night"` when the Sun stays up / down). Illuminances are outside the
atmosphere, at normal incidence (Sun: 133 334 lx / R²; Moon: Krisciunas &
Schaefer 1991).

## Simulation (ROADMAP G21.0)

The deterministic fixed-tick simulation behind RTS-style games
(`engine/sim/`, design: [`design/rts.md`](design/rts.md)). It runs in play
mode in scenes with a `sim_world` component (`{seed, tick_hz}`: the match
seed and the fixed tick rate, 20 Hz by default; one per scene). All of its
state is integer (Q16.16 fixed point), every change goes through a command
applied at a tick, and the whole state hashes to the same value on every
platform after the same commands. Ticks follow the simulation clock
(`debug.pause` stops them too) through the simulation's own scheduler.

Units are 2D on the ground plane: `pos` and `vel` are `[x, z]` world metres
(within ±16000), `facing_deg` is measured from +X toward +Z. Each unit has a
`sim_id` (creation order, never reused) and a mirror entity named
`<def>#<sim_id>` whose transform is interpolated between ticks; the
simulation never reads the mirror. Hashes are `"0x…"` hex strings (64-bit).

| Method | Params | Result |
|---|---|---|
| `sim.status` | — | `{running, tick, tick_hz, speed, paused, units, pending, hash, seed, recording: {ticks, commands}?, replay: {tick, end_tick, first_mismatch_tick}?, last_replay: {tick, end_tick, first_mismatch_tick, error}?}` (`replay` while one plays, `last_replay` after it ended); `{running: false}` without a simulation |
| `sim.step` | `{ticks?}` (1..1000, default 1) | `{tick, hash}`: runs the ticks now |
| `sim.speed` | `{factor}` (1/16..16) | `{speed}` |
| `sim.pause` | `{paused}` | `{paused, tick}` |
| `sim.hash` | `{tick?}` or `{range: [a, b]}` (at most 1000 ticks) | `{hashes: [{tick, hash}], oldest_tick, tick}`; `not_found` outside the last 1000 ticks |
| `sim.record` | `{op: "start"}` / `{op: "stop", path}` | start: `{recording, tick}`; stop writes the replay under the project root: `{path, ticks, commands, bytes, start_tick, end_tick}` |
| `sim.replay` | `{path, until_tick?, verify? = true, mode? = "run" \| "play"}` | run: `{ok, tick, start_tick, end_tick, first_mismatch_tick, expected?, actual?}` (stops at the first mismatch when `verify`); play: `{playing, start_tick, end_tick}`, then the frame loop plays it and pauses at its end |
| `units.spawn` | `{def, team? = 0, player? = 0, positions: [[x, z], ...] \| grid: {origin: [x, z], cols, rows, spacing? = 2}, facing_deg? = 0, radius? = 0.5}` (at most 10000 units) | `{tick, sequence, count}`: a spawn command applied at `tick` |
| `units.query` | `{team?, player?, def?, ids?: [sim_id], region?: {rect: [x0, z0, x1, z1]} \| {circle: {center, radius}}, after?, limit? = 1000}` | `{tick, total, units: [{sim_id, id, def, team, player, pos, vel, facing_deg, radius}], next_after}`: `next_after` is the `after` of the next page, null on the last |

Without a running simulation every method but `sim.status` answers
`unavailable`, naming the `sim_world` component. A replay file holds the
state where recording started, the commands applied after it and the hash
after every tick; the world that plays it must register the same game rules.
A replay that cannot start leaves the running simulation exactly as it was,
and `units.spawn` is refused while a replay plays.

### RTS map bake (ROADMAP G21.0b)

The simulation reads no terrain: it reads an `*.rtsmap` baked once from the
scene (docs/design/rts.md §4.5, §6.1). These methods work in the editor and
in play, with or without a simulation.

| Method | Params | Result |
|---|---|---|
| `rts.map.bake` | `{path, origin?: [x, z], size?: [w, h], navmesh? = false, radii_cm?: [4] = [50, 150, 300, 600], max_slope_cm_per_m? = 119, async? = false}` | `{path, width, height, origin, sectors, portals, links, bytes, hash, source_hash, navmesh}`: writes the project-relative `*.rtsmap` |
| `rts.map.status` | `{path, async? = false}` | the same fields plus `{stale, stale_reason?}` |
| `rts.map.job` | `{id?, cancel?}` | `{id, kind, state, path, progress, restarts, cancel_requested, result?, error?}`; no `id` lists `{jobs}` |

- **Inputs.** The terrain heights (rounded to whole centimetres), static box
  colliders and, with `navmesh: true`, the baked navmesh (`nav.bake` first;
  cells farther than 0.75 m from a walkable polygon are blocked). A collider
  blocks a cell when it stands between 0.5 m and 1.5 m above the ground at
  the cell's centre; kerbs, overhead beams and moving bodies do not block.
  Cells off the terrain are blocked. A scene without terrain is flat at y = 0
  and needs `origin` and `size`. Maps are at most 4096 x 4096 cells.
- **What it holds.** Per 1 m cell: a passability bit per size class (the
  static map eroded by the class radius, an exact distance transform), a
  cost 1..254 from the slope, and the height in integer centimetres; the
  32 x 32-cell sectors, the portals along their edges and the cost between
  every pair of portals inside a sector. All integers: the same bytes on
  every platform. `hash` is the file's xxhash64, which lockstep peers compare.
- **Stale check.** `source_hash` covers the quantised heights, blocked cells
  and bake settings. `rts.map.status` re-gathers the scene with the settings
  stored in the file and compares: `stale` is true after a terrain edit, a
  moved collider or a changed navmesh (a map baked with `navmesh: true` is
  stale while no navmesh exists).
- **Per platform.** The bake from integer sources is identical everywhere
  (the golden test), but gathering them reads float terrain and colliders, so
  a map baked on one OS can differ by a centimetre from a re-gather on
  another and read as stale there. Bake on the machine that checks it; the
  `hash` is what lockstep peers compare, and it is a corruption check, not
  tamper-proof (xxhash64). A bake-logic change bumps `k_rts_bake_revision`,
  which is part of `source_hash`, so older maps read as stale. A file is
  refused when its portals are not the ones its own grid implies.
- **Blocking and `async`.** Without `async` both methods run on the main
  thread and block the frame (a bake of a 1024 x 1024 map takes about 1.5 s
  of integer work plus the gather). With `async: true` they return
  `{job, kind, state}` at once and the game keeps running. A job gathers the
  scene on the main thread a few rows per frame (about 2 ms of wall-clock
  time, or 32 rows per frame in a reproducible run, `QUAT_FIXED_DT` or a
  bounded run), then bakes and writes the file on a worker, which is taken on
  a fixed poll in those runs (`core::async_result_ready`), so a capture or
  replay sees the bake land on the same frame every time. `rts.map.job`
  reports the job's `state` (`loading` while a check reads its file,
  `gathering`, `baking`, then `done` / `failed` / `cancelled`; a cancel that has to wait for a worker shows `cancelling` until the worker returns) and
  `progress` (0..1), and `cancel: true` stops it (at once while gathering, at
  the worker's next check while baking: no file is written, unless the worker had already finished writing it, in which case the job reports `done` with `cancel_requested: true`). The last 16
  finished jobs are kept. Jobs advance as frames render: a paused or
  unrendered game does not advance them.
- **A gather the scene moves under starts over.** Every step compares a
  stamp of what the gather reads (the tiles and their edit revision and a
  sample of their heights, the static boxes, the navmesh bake) with the one
  taken when it began; if it moved, the read starts over (`restarts` counts
  it, and a job that restarts more than three times fails: "the scene kept
  changing"). A map is never a mix of two scenes. The synchronous
  `rts.map.status` and the checks reuse a gather made under the same stamp
  (the stale check is then a hash comparison), so polling them is cheap
  while the scene is still.
- **Shipping builds.** Remote control is compiled out of shipping builds, and
  so is the terrain source Lua's `rts.map.*` reads: there they report
  `unavailable`.
- **Editor.** The Simulation section of a `sim_world` component has a `map`
  path (`*.rtsmap`, project-relative) with **Bake map** and **Check**
  buttons, a progress bar with **Cancel** while a job runs, and a status
  badge (up to date, stale, failed). They start the same jobs.
- **Errors.** A path outside the project or not ending in `.rtsmap` is
  `invalid_params`; a missing file is `not_found`; a damaged file names what
  is wrong (the parser checks every count, index and the trailing hash).

## Runtime geometry (ROADMAP R23.2)

Meshes generated at runtime live in the renderer's dynamic mesh store under
string ids (1-128 printable ASCII characters, no spaces). An entity shows one
with a `dynamic_mesh` component: `{mesh, generator?, material?, collider?}`.
- `generator` is a generator spec (below). It runs when the store has no mesh
  under `mesh`, and again whenever it is edited, so scene files keep it.
- `material` holds the flat material fields of `primitive`: `color`,
  `metallic`, `roughness`, `emissive_nits` (cd/m²), `shader`, `shader_params`.
- `collider` is `none` or `mesh`: a static triangle-mesh body owned by the
  entity, so ray casts return the entity.

An entity cannot carry both `primitive` and `dynamic_mesh`.

Uploads are spread over frames: at most a byte budget (8 MiB) is copied per
frame. A mesh is drawn from the frame after its last copy, and until then the
previous version keeps drawing. `resident` tells whether the latest version
is the one being drawn. The same JSON surface is the Lua `geometry` table
([`scripting.md`](scripting.md#geometry)), and docs/geometry.md has the
generator spec schema.

| Method | Params | Result |
|---|---|---|
| `geometry.generate` | `{spec, id?}` | with `id`: the stored mesh's info; without: `{vertices, triangles, bounds, hash}` only |
| `geometry.polygon` | `{op, subject, clip?, delta?, join?, miter_limit?, arc_tolerance?, epsilon?, fill?}` | `{polygons: [{outer, holes}], area}` |
| `mesh.dynamic.list` | — | `{meshes: [info], stats: {meshes, pending_uploads, pending_bytes, uploaded_bytes_last_frame, resident_bytes, frame_byte_budget}}` |
| `mesh.dynamic.get` | `{id}` | info |
| `mesh.dynamic.set` | `{id, positions, indices, normals?, uvs?, crease_angle?}` | info; normals (by crease angle, default 40°), box UVs and tangents are computed when absent |
| `mesh.dynamic.update_vertices` | `{id, first, positions, normals?, crease_angle?=40}` | info; a region update: only the changed vertices' bytes are uploaded (without `normals`, they are recomputed around the moved vertices and tangents follow) |
| `mesh.dynamic.remove` | `{id}` | `{removed}` |

Info is `{id, version, resident_version, resident, vertices, triangles,
bytes, bounds: {min, max}, hash}`. `hash` is a 16-hex-digit `mesh_hash`, and
the same input gives the same hash on every platform.

`geometry.polygon` takes polygons as `{outer: [[x, z], ...], holes: [[[x, z], ...], ...]}`.
Its ops are `offset`, `union`, `intersect`, `subtract`, `xor`, `repair`
(with `fill` `non_zero` or `even_odd`) and `simplify` (`epsilon` metres).
`join` is `miter`, `round` or `square`. Results are canonical: outer rings
counter-clockwise, holes clockwise, snapped to a 2^-16 m grid. Rings hold at
most 4096 points, lists at most 64 polygons, and `subject` and `clip` at most
16384 points together; a round
offset whose `arc_tolerance` is too fine for its `delta` (over 1024 segments
per turn) is refused, and the error names the finest tolerance allowed.

Errors are `invalid_params` naming the field (`spec.polygon: ring 0 has 2
points, needs at least 3`). The methods that need the store return
`unavailable` when the engine runs without a renderer.

## Terrain edits (ROADMAP G19.1)

The terrain's ordered edit stamps (`terrain_edits` component on the Terrain
entity, `engine/terrain/edits.hpp`; guide: [`terrain-edits.md`](terrain-edits.md)).
They apply after generation, per tile, in order, on the next frame; ground
queries (`world.ground_height`, scatters, physics, the navmesh) see the
edited ground from then on. Coordinates here are **world space** (the
component stores them relative to the terrain's position).

Stamp fields:

| Field | Meaning |
|---|---|
| `shape` | `circle` (one point: the centre), `capsule` (a polyline of 1+ points swept by a disc), `polygon` (a closed ring of 3+ points) |
| `points` | `[[x, z], ...]`, metres, at most 256 |
| `radius` | circle radius / capsule half-width / polygon outset, metres |
| `falloff` | metres beyond the shape over which the effect fades to 0 (smoothstep); `radius + falloff` ≤ 4096, the whole stamp ≤ 8192 m across |
| `op` | `flatten`, `raise`, `lower`, `smooth`, `paint` |
| `strength` | 0..1 blend toward the op's target (default 1) |
| `height`, `pivot`, `normal` | flatten: target height (world Y) at `pivot` `[x, z]`; with an upward `normal` `[x, y, z]` the target is that plane, else level |
| `amount` | raise / lower: metres (0..1000) |
| `iterations` | smooth: 3×3 binomial passes, 1..16 |
| `channel`, `value` | paint: `dirt`, `gravel`, `soil` or `grass` (the grass-density mask; 0 clears grass) toward `value` 0..1 |

| Method | Params | Result |
|---|---|---|
| `terrain.edit.add` | stamp fields, `before?` (id: insert before that stamp, else append) | `{id, revision, count}` |
| `terrain.edit.update` | `{id, <stamp fields to change>}` (others kept) | `{id, revision, count}` |
| `terrain.edit.remove` | `{id}` or `{ids:[...]}` | `{removed:[ids], missing:[ids], revision, count}` |
| `terrain.edit.list` | — | `{stamps:[stamp + id, in order], revision, count}` |
| `terrain.edit.clear` | — | `{removed: n, revision, count}` |

Ids are stable and never reused, so a client (or undo) can refer to a
stamp. Every method is `not_found` without a Terrain entity; a bad field is
`invalid_params` naming it (`op: expected one of flatten, raise, lower,
smooth, paint`). Examples:

```json
{"method": "terrain.edit.add", "params": {"shape": "polygon",
  "points": [[10, 4], [18, 4], [18, 10], [10, 10]], "radius": 1, "falloff": 2,
  "op": "flatten", "height": 22.5}}
{"method": "terrain.edit.add", "params": {"shape": "capsule",
  "points": [[0, 0], [12, 3], [25, 2]], "radius": 1.2, "falloff": 0.8,
  "op": "paint", "channel": "grass", "value": 0}}
```

## Seasons (ROADMAP R25.1)

The scene's season: one `season` component per scene
(`engine/scene/season.hpp`), with an optional `climate` component on the
same entity (`engine/weather/climate.hpp`; the default is a stylised cool
temperate profile). `year_phase` runs 0..1 from the local spring equinox
(0.25 summer solstice, 0.5 autumn equinox, 0.75 winter solstice); south of
the equator it is shifted by half a year.

- `mode` `"clock"`: the phase is the world clock's apparent solar ecliptic
  longitude / 360 (R22.1's Sun), so the seasons fall on their real dates for
  its latitude. Without an enabled clock the phase holds.
- `"independent"`: the phase advances by `phase_rate` years per simulated
  second (`year_minutes` = 1 / (60 × phase_rate)); whole years count up
  `year`. With `drive_clock_date` the clock's date becomes the day whose Sun
  is at the phase, keeping its time of day.
- `"manual"`: the phase holds (it still drives the date with
  `drive_clock_date`).

While `weather_auto` is on, a seeded weather sequence (one kind per
`weather_period_days` of the season year: clear, fair, overcast, showers,
rain, storm, snow, with a temperature anomaly) writes the scene's weather
wind, clouds, precipitation and temperature, creating the weather when the
scene has none; `step_weather` accumulates wetness and snow from them. With
`weather_clock_time` (default) the accumulation runs in world-clock time
(simulation dt × the clock's `time_scale`), in sub-steps of at most 600
world seconds, each forced by the weather re-sampled at its middle, so a
fast clock keeps its diurnal and synoptic course (up to 64 sub-steps a frame;
beyond, about 1.15 million × real time at 30 Hz, the sub-steps lengthen).
The air temperature follows Parton & Logan's (1981) diurnal course: coldest
just before sunrise, warmest about 1.7 h after solar noon, cooling through
the night, shaped by the day length. The sequence is a pure function of
(climate, seed, period): bit-identical for a given build; a period on the
knife edge between two outcomes may differ under another compiler or C
library. `weather.set` turns `weather_auto` off.

Season fields (also the `season` component of the scene codec): `enabled`,
`mode`, `year_phase` (0..1), `year` (1800..2199), `phase_rate` (0..1),
`drive_clock_date`, `weather_auto`, `weather_seed` (0..2³²−1),
`weather_clock_time`. Climate fields (the `climate` component):
`temperature_c` (−60..50), `diurnal_range_c` (0..30),
`precipitation_chance` (0..1), `cloud_cover` (0..1), `wind_speed` (0..40):
arrays of 1..48 numbers, key i at year phase i / n; plus
`temperature_variability_c` (0..15), `weather_period_days` (0.25..60),
`transition` (0..1).

| Method | Params | Result |
|---|---|---|
| `season.get` | `{climate?: bool}` | season fields + `in_scene`, `entity`, `year_minutes`, `day_minutes`, `has_clock`, `season`, `weights:{spring, summer, autumn, winter}`, `southern`, `day_length_h`, `polar`, `climate:{custom, mean_temperature_c, diurnal_range_c, temperature_c, precipitation_chance, cloud_cover, wind_speed, snow_fraction}`, `weather?:{kind, precipitation_type, temperature_anomaly_c, period, blend_to_next}`, `climate_curves?` |
| `season.set` | any season field, plus `season` (`"spring"` … `"winter"`: the middle of it; not with `year_phase`), `year_minutes` (0 stops the year, else 1/60..1e6: phase_rate is at most a year per second; not with `phase_rate`), `day_minutes` (the clock's `time_scale` = 1440 / minutes; needs a clock), `real_calendar` (clock mode on today's date at real speed; creates the clock), `climate` (object merged into the climate, or `null` for the default), `weather_preset` (a kind applied now in this season's climate; turns `weather_auto` off), `spin_up_s` (0..3600: simulate up to the new state so surfaces show it) | `season.get` result; creates the season |

In clock mode `season` / `year_phase` move the clock's date (keeping its
time of day). Weather presets follow the season: `showers` and `storm` fall
as snow when Dai's (2008) snow fraction at the current temperature is at
least one half; `rain` raises the temperature to at least +2 °C and `snow`
lowers it to at most −1 °C.

## Ocean (ROADMAP R16.1)

The scene's FFT ocean (one per scene, the `ocean` component): a JONSWAP sea
(Horvath 2015) evolved and transformed on the GPU for rendering, and by a
deterministic CPU reference that floats bodies carrying `buoyancy` (sampled
before every 1/120 s physics tick). The ocean entity's world height is the
sea level.

Fields: `enabled`; sea state `wind_from_weather` (true: the scene weather's
10 m wind, quantised to 0.25 m/s and 1°), `wind_speed` (0..40 m/s),
`wind_dir_deg` (heading the wind blows toward, +X toward +Z), `fetch_km`
(0.1..2000; capped where the sea is fully developed), `depth_m` (0.5..10000),
`peak_enhancement` (1..7), `swell` (0..1), `amplitude` (0..4), `choppiness`
(0..2), `seed`; grid `resolution` (64, 128, 256) and `cascade_m` (three
decreasing patch sizes; each at most resolution / 12 times the next); look
`absorption` / `scattering` ([r, g, b] per metre, 0..10), `subsurface`
(0..4), `foam` (0..4), `foam_decay_s` (0.05..30), `wake_foam` (0..4: foam
floating hulls churn up), `roughness` (0..0.5);
physics `density_kg_m3` (1..5000) and `physics_cascades` (1..3: buoyancy
samples the longest waves, by default leaving out the centimetre cascade).

**Buoyancy (R16.2).** A `buoyancy` body's hull is a closed triangle mesh:
its collider (box, sphere or capsule, scaled as the body; spheres and
capsules enclose exactly the collider's volume) or, with `hull: "box"`, the
box `half_extents` around the centre of mass, subdivided to edges of about
`resolution_m` (default 0.5 m). Before every physics tick each vertex samples
the wave height, every triangle is clipped at the waterline and the forces
are integrated per triangle (Kerner 2015): hydrostatic pressure (exact
Archimedes on calm water; `volume_scale` multiplies it), pressure drag on
faces moving into the water (`pressure_drag`, a drag coefficient, default 1)
and suction on faces moving away (`suction_drag`, default 0.5), viscous skin
friction from the ITTC 1957 line (`skin_friction` multiplies it), added mass
(`added_mass` times the displaced mass, default 0.5; the physics solver
carries it each tick, isotropically, so contacts, joints and loads on deck
move hull and water together while the weight stays m g; at the default a
floating body also carries +50 % in surge and sway, more than a ship's ~5-10 %,
and rolls ~22 % slower: per-axis added mass is #457), and implicit
`linear_drag` / `angular_drag` (1/s at full submersion, scaled by the
submerged fraction; default 1). Everything runs on the CPU reference in a
fixed order, so runs are deterministic. `ocean.buoyancy` reports the result.
**Wave-relative hydrodynamics (R16.3).** The CPU reference also evaluates
the waves' orbital velocity, the analytic time derivative of the same
spectrum (decaying below the surface as Airy's e^{k z}, per cascade). With
`wave_relative` (the default), the drag terms act on the hull's velocity
relative to that moving water. Faces hitting the water get Kerner's
slamming force: the force that would stop their share of the hull's
momentum within the tick, relaxed by how fast the water they sweep changes
against `slam_accel_max` (squared ramp); `slamming` multiplies it. A hull's
first tick (after spawning, play start or a shape change) only records what
its faces sweep, so a body placed afloat in moving water does not slam.
`ocean.velocity` samples the water's velocity.

**Hull foam (R16.3).** Floating hulls churn up foam as they move through the
water (from 0.25 m/s, full at 2 m/s) or slam into it: each physics tick
stamps their waterline into a world-space foam map around the camera
(1024² texels of 0.25 m, recentred by whole texels), where it fades with
the whitecaps' `foam_decay_s` at any frame rate. The map is a GPU compute
pass checked against a CPU reference; `wake_foam` (0..4, default 1) is a
gain on the foam's coverage (above 1 every wake reads whiter and wider,
full churn included) and 0 turns it off. A paused scene stops stamping, and the pass stops
once the foam has faded.
R16.1 scene files still load: without a `hull`, their `samples` / `drag`
keys mark them as R16.1, so they float their `half_extents` box
(`hull: "box"`) as before; `drag` is read as `linear_drag` and `samples`
(1..8) is accepted and ignored; neither is written back.

| Method | Params | Result |
|---|---|---|
| `ocean.get` | `{}` | ocean fields + `in_scene`, `entity`, `sea_level`, `time_s` (the wave clock; repeats every 256 s), `effective_wind_speed`, `effective_wind_dir_deg`, `significant_height_m`, `peak_period_s` |
| `ocean.set` | any ocean field, plus `sea_level` (world y) | `ocean.get` result; creates the ocean; all or nothing |
| `ocean.height` | `{x, z}` or `{points: [[x, z], ...]}` (at most 1024) | `{height}` or `{heights: [...]}`: the surface's world y from the CPU reference (every cascade) |
| `ocean.velocity` | `{x, z}` or `{points: [[x, z], ...]}` (at most 1024) | `{velocity: [x, y, z]}` or `{velocities: [...]}`: the water's orbital velocity (m/s, world) at the surface, from the CPU reference (every cascade) |
| `ocean.buoyancy` | `{entity}` (id or unique name) | the last physics tick of its `buoyancy` body: `entity`, `simulated` (false, with `hull` null, before one), `step`, `hull` `{triangles, vertices, volume_m3, area_m2, length_m}`, `submerged_volume_m3`, `submerged_fraction`, `wetted_area_m2`, `centre_of_buoyancy`, `hydrostatic_force`, `drag_force` (with `slamming_force`, its water-entry part), `water_velocity` (mean over the wetted hull), `added_mass_kg`, and the `force` / `torque` the water applied (N, N m, world). Fails without a `buoyancy` component |

## Decals (ROADMAP R24.1)

Deferred box-projected decals (the `decal` component; Kim, SIGGRAPH 2012):
paint, dirt, cracks, signs, footprints. A decal is the unit box its entity's
transform places (scale x = width, z = height, y = how far it projects); it
projects along the box's -Y onto every opaque surface inside it and writes
the GBuffer's albedo, normal, roughness and metallic there before the wet
surfaces, GTAO, SSR and the lighting, so it is lit, shadowed, wet and
reflected with the surface. Culled on the GPU and applied per 16x16 screen
tile (`DecalPass`), at most 1024 per frame (the nearest) and 64 distinct
textures in view. A decal draws only once every texture it names has loaded:
while one is loading it is skipped. When one fails (a wrong path, a broken
image, or a path through a link out of the project: reads are confined to
it, #385) it stays hidden, and the log says once which file failed and why.
A decal whose textures would pass the 64 is skipped too, with one warning.
Transparent and glass surfaces, which never write the GBuffer, take the same
decals in the forward pass (R24.2): the decals are binned into the light
clusters and painted on before lighting, the albedo as an opaque layer (a
sticker on glass stops it transmitting there). A blended surface takes a
decal on whichever face looks at the projector; single-sided glass only on
its front.

Placement (the `decal.*` methods, world space): `position` (the box centre on
the surface, required by `decal.place`), `normal` (the surface's normal:
the box's +Y; default [0, 1, 0]), `size` ([width, height] m or one number,
0.01..1000; default 1), `depth` (m, default 0.5), `rotation_deg` (a turn
about the normal, -360..360). With no turn the texture's top edge faces -Z on
floors and ceilings and up on walls (|normal.y| < 0.7).

Fields: `albedo`, `normal_map`, `orm` (project-relative .png / .jpg / .jpeg /
.ktx2; the decal.* methods check each names an image file in the project;
the albedo's alpha is the decal's shape even when the albedo channel is off;
the orm is glTF-packed: G roughness, B metallic), `color` (tint: `"#rrggbb"`
or linear [r, g, b]), `opacity` (0..1), `roughness` / `metallic` (0..1:
factors on the orm texture, or the values without one), `normal_strength`
(0..4), `emissive_nits` (cd/m² linear [r, g, b], 0..1e6; light the `emissive` channel adds,
coloured by the albedo texture), `channels` (any of `albedo`, `normal`, `roughness`, `metallic`, `emissive`;
default the first three), `angle_fade` ([start, end] degrees, 0..90,
default [60, 80]: full opacity on surfaces tilted less than start from the
projector, none past end), `edge_fade` (0..1 of the depth fading toward the
box's faces, default 0.1), `sort_order` (integer; higher draws on top, equal
orders in entity order), `fade_distance` (m; not drawn beyond it, 0 = always)
and `fade_length` (m faded over before it, default 5).

A decal report is `{entity, name, position, normal, size, depth,
rotation_deg, decal: {fields}}`.

| Method | Params | Result |
|---|---|---|
| `decal.place` | placement + any field + `name?` (default "decal") | the new decal's report; a root entity; all or nothing |
| `decal.edit` | `{entity, ...}`: any placement field (the others keep their value) or field | its report; all or nothing |
| `decal.remove` | `{entity, keep_entity?}` | `{removed, destroyed}`: the entity goes too when only its transform and name are left and it has no children (unless `keep_entity`) |
| `decal.query` | `{entity}`, `{at: [x, y, z]}` (boxes containing the point), `{near: [x, y, z], radius?}` (default 10 m) or `{}`; `limit?` (1..4096, default 256) | `{decals: [report...], total}` in draw order; `total` counts matches before the limit |

## Crash reports (ROADMAP A14.2)

When the engine dies of a fatal signal (POSIX: `SIGSEGV`, `SIGBUS`, `SIGILL`,
`SIGFPE`, `SIGABRT`, `SIGTRAP`) or an unhandled structured exception
(Windows), its crash handler (`engine/core/crash_report.hpp`, issue #329)
writes a plain-text report before the process ends. quat-mcp's
`debug_last_crash` reads the report from disk, with no engine running.

- **Where:** `<project>/logs/crashes/crash-<unix seconds>-<pid>.txt`.
  `QUAT_CRASH_DIR` overrides the directory (quat-mcp honours the same
  variable), and `QUAT_NO_CRASH_HANDLER=1` installs no handler, for
  debuggers. Starting the engine keeps the newest 10 reports. The editor and
  the player install the handler first thing in `Application::run`.
- **Format:** line-oriented. Unknown header keys may be added later.

  ```
  quat-3d crash report
  time: <unix seconds>
  pid: <pid>
  build: quat3d <version> <compiler> <release|debug>
  signal: SIGSEGV (11)            (POSIX)  |  exception: EXCEPTION_ACCESS_VIOLATION (0xc0000005)  (Windows)
  address: 0x...                  (the faulting address)
  thread: <id>
  --- stack ---
  <one frame per line, innermost first; the handler's own frames come first>
  --- log (last N lines) ---
  [category][level] message      (at most 48 lines, each cut at 240 bytes)
  --- end ---
  ```

  A report without `--- end ---` is one the handler could not finish.
- **How:**
  - On POSIX, `sigaction` handlers run on an alternate signal stack, so a
    stack overflow on the main thread still reports. They write with
    `open`/`write`, take the stack with `backtrace` / `backtrace_symbols_fd`
    (function names where the binary exports them, else `module(+offset)`),
    then restore the default action and re-raise, so the exit status and
    core dumps are unchanged.
  - On Windows, an unhandled-exception filter walks the faulting context
    with dbghelp (`module!symbol+offset`). A `SIGABRT` handler covers
    `abort()` and failed asserts. The CRT abort dialog and Windows Error
    Reporting are turned off so an unattended engine dies at once.
- **Log tail:** `log_ring()` feeds every line into a fixed, lock-free tail
  that the handler copies without the ring's mutex. A line being rewritten
  at the moment of the crash is skipped, never torn.

## Errors

| Code | Meaning |
|---|---|
| -32700 | Invalid JSON (the connection is then closed) |
| -32600 | Not a valid request (the connection is then closed; also: message larger than the limit, 16 MiB) |
| -32601 | Unknown method |
| -32602 | Bad parameters — the message names the field and what was expected |
| -32603 | Internal error (also: a deferred request was dropped) |
| -32001 | Unauthorized: first call not `session.hello`, or a missing or wrong token (the connection is then closed) |
| -32002 | Unavailable in this build or state |
| -32003 | Referenced entity/asset not found |
| -32004 | The operation itself failed |

Error messages are written for the caller to act on (e.g.
`point_light.radius: expected a number >= 0`), because language models correct
themselves from them.

## Limits

- At most 4 simultaneous clients; extra connections get an error and are closed.
- At most 512 requests are processed per frame; the rest wait for the next frame.
- A client that stops reading is dropped once 256 MiB of replies are queued.

## Engine-side API

Register methods from engine code (main thread only):

```cpp
server.add_method("scene.count", "Number of entities.",
    [&](const engine::remote::Json& params) -> engine::remote::RpcResult {
        return engine::remote::Json(scene.registry().view<Transform>().size());
    });

// Replies later (e.g. after a GPU readback): keep the Responder, call reply().
server.add_deferred_method("render.screenshot", "...",
    [&](const engine::remote::Json& params, engine::remote::Responder r) {
        pending_shots.push_back(std::move(r));
    });
```

Validate parameters with `engine::core::JsonFields` and return
`rpc_fail(rpc_code::invalid_params, message)` on bad input — never call
`nlohmann::json::get` on request data directly (the engine has no exceptions).
