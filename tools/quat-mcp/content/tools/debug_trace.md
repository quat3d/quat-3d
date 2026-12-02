One entity's story in one timeline: what its script printed and why it stopped, which of its components changed, when its behaviour tree's status changed, and what it touched. Use it to answer "why did the guard stop patrolling?" or "what happened to the crate?" without reading every log line and event yourself.

`entity` is an id or a unique name. An id also works for an entity destroyed since, so you can still read what happened before it went.

The timeline merges three sources, in the order things were recorded:

- `source: "log"`: the entity's script output (`print`) and errors, `{level, category, message}`.
- `source: "scene"`: its scene events. These are `component_changed` (`components` lists them), `bt_status` (`status`), `script_error` (`log_seq` points at the log line), and `entity_created` / `entity_destroyed`.
- `source: "physics"`: its `contact_added` / `contact_removed` / `trigger_enter` / `trigger_exit`, with the other entity (`name_a` / `name_b`), `point`, `normal` and `impulse`.

Every entry has `source`, `seq` (in its source) and `t` (seconds on the engine log's clock).

Returns `{entity, name?, destroyed?, timeline: [...], cursors: {log, scene, physics}, dropped: {...}, more}`. To follow the entity, pass `cursors` back unchanged as `since`; you then get only what is new. `more: true` means `max` (default 200) cut the reply short; call again with the returned `cursors`. `dropped` counts entries a source overwrote before you read it. `sources` limits the trace to some of `log`, `scene` and `physics`.

Behaviour-tree entries report changes of the root's status, not every tick (use `bt_status` for the node-by-node state now). Contacts come only from a running simulation (`sim_play`); `physics_contacts` lists what the entity touches right now.
