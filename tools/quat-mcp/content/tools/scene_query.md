Find entities by what they carry, what their fields hold and where they are. Use it instead of paging through `scene_list` whenever you are looking for something specific: "every unit with less than 10 health", "lights within 20 m of the player", "rigid bodies that are not kinematic".

Filters (all optional; every one given must hold):

- `all` / `any` / `none`: component names (as `scene_components` lists them). `all` must all be present, at least one of `any`, none of `none`.
- `name` (exact) / `name_contains` (case-sensitive substring).
- `where`: an array of predicates, all of which must hold. A predicate is
  - `{component, field?, op, value?}`: `field` is a dotted path into the component's JSON exactly as `scene_get` shows it (keys, array indices, or `x`/`y`/`z`/`w`, e.g. `"position.y"`). `op` is `eq`, `ne`, `lt`, `le`, `gt`, `ge`, `in` (value is an array), `contains` (substring, array element, or object key) or `exists` (no value). An integer field (entity ids, counts) compares exactly with any number. A float field compares with float precision. Compare like with like: a field of another type than the value, such as a string field against a number, is an error that names the predicate, the entity and both types. An entity without the component, or without the field (or with it null), does not match the predicate.
  - `{and: [...]}`, `{or: [...]}`, `{not: {...}}` to combine them (at most 64 nodes, 8 levels deep).
- `near: {point: [x, y, z], radius}` (a sphere) and `box: {min, max}` (an axis-aligned box) test the entity's world position.

Ordering and paging: `sort` is `"id"` (default), `"name"` or `"distance"` (needs `near`). Ties fall back to the id. `limit` is 1..1000 (default 100). For the next page, pass the reply's `next_cursor` as `cursor` with the same query; it is null on the last page. A cursor continues after the last entity returned, so a page never skips or repeats an entity even when entities are added or removed in between. `offset` / `next_offset` also work, but they are positional: a change in the scene between pages shifts what the next page holds.

Reply shaping: `fields` (up to 32) returns values per entity, each a component (`"health"`) or a path in one (`"transform.position.y"`), as `values: {"<field>": value or null}`. `components: true` adds each entity's component names.

Returns `{total, scanned, next_cursor, next_offset, entities: [{id, name, world_position, distance?, components?, values?}], warnings?}`. `total` counts every match before paging. `scanned` is how many entities were examined (the query walks the smallest component pool it can). `warnings` names predicates whose field no entity with that component has; check the spelling with `scene_get`.

Example: wounded units near a point, closest first:

```json
{"all": ["unit"], "where": [{"component": "health", "field": "hp", "op": "lt", "value": 10}],
 "near": {"point": [0, 0, 0], "radius": 50}, "sort": "distance", "fields": ["health.hp"]}
```

Scripts have the same language as `scene.query(spec)`, which returns the matching entities and, when a predicate looks misspelt, the warnings as a second value.
