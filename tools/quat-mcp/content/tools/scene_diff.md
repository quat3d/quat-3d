What changed in the world between two moments: entities added, entities removed, and for each entity in both, the component fields that changed with their old and new values. Use it to see what a script, a few seconds of play or a batch of edits actually did, without reading every entity.

`a` and `b` are snapshot ids, snapshot labels (the newest with that label), or `"now"` (the live scene); `b` defaults to `"now"`. Take snapshots with `scene_snapshot`.

Narrow it with `entities` (ids, including entities that no longer exist, or names of live ones) and `components` (names as in `scene_components`). Set `epsilon` to ignore small numeric drift, such as a resting physics body's jitter.

Returns `{a, b, added: [{entity, name}], removed: [{entity, name}], changed: [{entity, name, name_change?, parent_change?, components: [{component, op, path, old?, new?, length?}]}], counts: {added, removed, changed, field_changes}, truncated}`.

- `op` is `"changed"`, `"added"`, `"removed"` or `"resized"`. With an empty `path` the whole component was added or removed. Otherwise `path` names the field, for example `position`, `lights[2].color` or `nested.x`.
- Vectors such as positions and colours are compared as a whole. Longer lists are compared element by element. A list that grew or shrank gives a `"resized"` entry with `length: {old, new}`, then one entry per changed or extra index (`points[4000]`).
- A value too large to show (over about 4 KiB) comes back as `{elided: "array" | "object" | "string", length}`. Read it with `scene_get`.
- An id that was destroyed and whose slot was reused is a different entity, so it appears as removed and added, never as changed.
- `transform` reports `position` (local) and `world_position`, so a moved entity shows both.
- At most `max_changes` detail entries (default 500) and about 256 KiB of detail come back. When more changed, `truncated` is true; the counts are still complete, and `entities` or `components` narrow the diff.
- Name and parent changes are reported only without a `components` filter.
