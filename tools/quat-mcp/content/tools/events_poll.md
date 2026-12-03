Read the engine's event feed: what collided with what, and what changed in the scene. Each event is `{seq, kind, time_s, entity_a, entity_b, name_a?, name_b?, point?, normal?, impulse?, components?, count?, log_seq?, status?}`.

Physics events (the default `stream`, `"physics"`):

- `contact_added`: two bodies started touching. It carries the world `point`, the `normal` (from a towards b) and `impulse`, the estimated impact in N·s (mass × speed change); a hard hit is large, a gentle touch near 0.
- `contact_removed`: they stopped touching, or one was removed. A body falling asleep does not end its contacts.
- `trigger_enter` / `trigger_exit`: a body or character entered or left a trigger volume (`collider.sensor`). `entity_a` is the trigger.

`entity_a` / `entity_b` are null for bodies no entity owns (terrain). Physics events come only from a running simulation (`sim_play`).

Scene events, read with `stream: "scene"` (a feed of their own, with its own `cursor`, so heavy scene editing never pushes contacts out; at most one per entity and frame, also outside Play):

- `entity_created` / `entity_destroyed`: `entity_a` was added or removed.
- `component_changed`: `entity_a`'s `components` (codec names) were written or removed; an editor inspector edit lists none.
- `scene_changed`: more entities changed in one frame than are reported one by one (`count` says how many); re-read what you need.
- `scene_loaded`: the whole scene was replaced (a scene file loaded, a new scene, or Stop restoring the edit scene).
- `selection_changed`: the editor selection is now `entity_a` (null: nothing).
- `script_changed` / `shader_changed`: a Lua script or material shader was written or deleted.
- `script_error`: `entity_a`'s script stopped on an error. `log_seq` is the `debug_log` line that says why (read it with `debug_log {since_seq: log_seq - 1, limit: 1}`).
- `play_started` / `play_stopped`: play mode began or ended (`sim_play` / `sim_stop`, or the editor's buttons).
- `sim_paused` / `sim_resumed`: the simulation clock paused or resumed (`debug_pause` / `debug_resume`).
- `bt_status`: `entity_a`'s behaviour tree root changed `status` (`running`, `success`, `failure`). Only changes are reported, not every tick.
- `script_stopped`: a script breakpoint or watch stopped the game (`script_break` / `script_watch`); `stop` is the stop's id, `entity_a` the script's entity. Read where with `script_debug`, then `debug_resume` or `debug_step`.

Kinds of the other stream are refused. Each reply names its `stream` and `run`, an id that changes when the engine restarts (start again from cursor 0 then). To be told about scene changes instead of polling, subscribe to the `quat://` resources.

Read it incrementally. Pass the `cursor` from the previous reply as `since` to get only new events. `more: true` means call again from `cursor`. `dropped` counts events you can no longer read because the ring (`capacity` events) overwrote them or the physics step had too many to record. Filter with `kinds` and with `entity` (id or name, matching either side).

A typical loop: `events_poll` (note the cursor), `debug_step` some frames, then `events_poll {since: cursor}` to see exactly which contacts that time produced.
