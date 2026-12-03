Read a running gameplay script's state: the `self` table of the script on `entity`, as JSON. Use it to see why an NPC acts as it does (its target, timers, state machine variables) without adding `print`s. It works only in play mode (`sim_play`).

`path` narrows to one value inside `self`: dotted (`"inventory.slots"`) or an array of keys. `depth` (1..8, default 3) is how many nested tables to expand, and `max_entries` (default 200) caps the values returned in all.

The read is raw: no metamethods and no script code run, so inspecting never changes the game.
- `vec3` values come back as `[x, y, z]`, quaternions as `{quat: [x, y, z, w]}` and entities as `{entity: id}`.
- Functions show as `"<function>"`, a table that contains itself as `"<cycle>"`, and anything cut off as `"<table>"` with `truncated: true`.

Returns `{entity, script, failed, value, truncated}`. `failed: true` means the script hit an error and is disabled (`script_list` shows the message).
