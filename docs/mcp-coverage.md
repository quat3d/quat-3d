# MCP coverage

What a model can debug and edit through `tools/quat-mcp`, and what it can't
yet. This is ROADMAP **A14** (the owner's direction, 2026-12-01: the engine's
edge is "a good comprehensive MCP that has debug capabilities as well as
editing capabilities", together with G21's RTS building blocks).

It is based on the coverage audit of 2026-12-01 at master `17056b44`.
Re-audit after large feature waves and update this file in the
orchestrator's docs PR.

## Summary

- **Strict parity is close to complete.**
  - Every remote method has a typed quat-mcp tool (134 tools in 24 groups),
    and `engine_call` reaches anything else.
  - Every scene-JSON codec can be read and written through
    `scene.get` / `scene.update`, except the glTF-owned `mesh` (not
    writable) and `animator` (not addable).
  - The editor's menus, hierarchy, inspectors, BT canvas and tuning panels
    all have MCP paths.
  - What remains is editor-only UI: gizmos, theme, layout and preferences.
- **The gaps are depth:**
  - **Debug:** no eval or inspect, no predicate queries, no diffs, no replay,
    no crash reports.
  - **Editing:** no undo, no atomic transactions, no prefabs, and no
    authoring path for input maps or `game.json`. (Animation state machines
    and the audio bus mix have one since #336.)

## Inventory (by area)

| Area | Tools | Remote namespaces |
|---|---|---|
| Engine and scene core | 14 | `rpc.methods`, `scene.*`, plus `engine_call` |
| Sim, scene I/O, nav | 5 | `sim.*`, `scene.save/load`, `nav.bake` |
| Debug | 9 | `debug.*`: log, stats, pause/resume/step/time scale, watch, raycast, nav path |
| Profile | 4 | `profile.*` |
| Physics and events | 10 | `physics.*`, `character.move`, `events.poll` |
| Input and camera rig | 8 | `input.*`, `camera.rig.*` |
| World | 14 | `environment.*`, `world.*`, `terrain.status`, `camera.*`, `render.screenshot`, `view.record` / `view.record_cancel`, `asset.*` (incl. `asset.info`, `asset.mint`, `asset.resolve`, `asset.references`, `asset.migrate`, `asset.move`, `prefab.read`, `prefab.create_variant`) |
| Terrain | 7 | `terrain.get/set`, `terrain.edit.*` |
| Scatter, spline, geometry | 18 | `scatter.*`, `spline.*`, `geometry.*`, `mesh.dynamic.*` |
| Weather, season, time, ocean | 11 | `weather.*`, `season.*`, `time.*`, `ocean.*` |
| Tuning | 6 | `render.settings.*`, `material.*` |
| Shaders, scripts, BT | 20 | `shader.*`, `script.*`, `bt.*` |
| Assets (server side) | 3 | `asset_search`, `asset_fetch`, `asset_import` |
| Project, editor | 5 | `project.*`, `editor.select`, `editor.selection.get` |
| Undo history | 3 | `edit.undo`, `edit.redo`, `edit.history` |

## What a model can observe today

- **Logs.** `debug.log` takes filters and a cursor. It includes Vulkan
  validation messages and Lua errors with a traceback. `script.list` carries
  each script's status.
- **Screenshots.** From the editor camera or an explicit one. They never
  include UI or overlays (#277).
- **Recordings.** `view_record` writes up to 3600 consecutive (or every nth)
  rendered frames as numbered PNG or PPM files under the project root and
  replies with the file list, size and total bytes when the last is on disk
  (#545). It is the remote form of `QUAT_SCREENSHOT_SEQUENCE`; frames are live,
  so pair it with `debug_pause` / `debug_step` for reproducible ones.
- **Profiling.** Per-zone CPU/GPU p95 for every system, multi-frame
  captures, counters, GPU memory.
- **State.**
  - `debug.stats`, `debug.watch` (components and nav agent state);
  - physics get, raycast, overlap and shape-cast;
  - `bt.status`, `input.actions`;
  - `events.poll` (contacts, triggers, scene changes) and resource
    subscriptions.
- **Time.** Pause, resume, time scale, and frame stepping while paused
  (`debug.step`).

## Gaps and their issues

| ID | Gap | Issue | Size |
|---|---|---|---|
| A14.1 | Debug overlays (colliders, navmesh, joints) visible to screenshots | #277 | M |
| A14.1 | Game camera view; character teleport via `scene.update` during play; model reload | #305, #309 | S |
| A14.1 | Viewport picking (`render.pick`), skeleton pose (`animation.pose`) | #333 | S |
| A14.1 | Bone attachments (sockets) | #257 (owner-held) | M |
| A14.2 | `scene.query`: component sets, field predicates, spatial filters | #326 | S–M |
| A14.2 | Lua inspect / eval / call (A10.3) | #327 | M |
| A14.2 | World-state snapshots and diffs | #328 | M |
| A14.2 | Crash and assert reports readable after the engine dies | #329 | M |
| A14.2 | Per-entity trace; script-error and sim events; current contacts | #330 | M |
| A14.2 | Lua breakpoints and watches | #331 | L |
| A14.2 | GPU capture trigger (RenderDoc in-app API) | #332 | S–M |
| A14.2 | Checkpoints, deterministic record/replay, `sim.run_until` (A10.4) | #337 (replay part), ROADMAP A10.4 | L |
| A14.3 | Undo/redo covering remote edits (E1) | ROADMAP E1 | L |
| A14.3 | Atomic `scene.batch` with rollback | #334 | M |
| A14.3 | Prefabs (E3) | ROADMAP E3 | L |
| A14.3 | Input-map definition, `game.json` editing, confined data-file writes, `project.build` for a chosen folder | #335 | S–M |
| A14.3 | Animation state machines and the audio bus mix (done: `anim_state_machine` codec, `animation.params` / `set_params`, `audio.mix` / `set_mix`, Lua) | #336 | L |
| A14.3 | Quality presets | #287 | S |
| A14.4 | RTS: `scene.instantiate_many`, orders, game-side selection, crowd and fog-of-war views, replay | #337 (with G21; design [`rts.md`](design/rts.md)) | M–L |
