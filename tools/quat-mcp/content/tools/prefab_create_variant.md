Derive a **variant** of a prefab: `{guid, path, base}`. A variant is a new prefab file (`<name>.prefab.json`, with a `.meta` and its own GUID) that stores only the base reference and a patch, so a change to the base still reaches it (a veteran rifleman that is the rifleman plus a few overrides). Variants of variants are allowed (up to 8 levels).

`base` is a project-relative path, `"guid:<32 hex>"` or `{guid, path}`; `path` is where the variant goes, under `assets`, ending in `.prefab.json`, and must not exist. `overrides` (optional) is the patch `{overrides?, added?, removed?}`:

- `overrides`: an object keyed by **node path** (`""` is the root, a child is its 8-hex id, a node inside a nested prefab `"<instance id>/<inner id>"`; `prefab_read` with `resolved: true` lists them), each `{name?, set, add, remove, parent?}`. `set` is `{component: {field: value}}`: objects merge field by field, **arrays and scalars replace** (a whole list is replaced, never merged item by item). `add` is `{component: {full body}}` for a component the node lacks, `remove` a list of component names, `parent` a node path to re-parent under.
- `added`: new nodes, `[{id, parent, name, components}]` with a fresh 8-lowercase-hex `id` that no node of the base has and `parent` a node path (`""` is the root).
- `removed`: node paths whose whole subtrees are dropped (the root cannot be).

The patch is checked against the resolved base before anything is written: an unknown component, a bad path, a re-parent into the node's own subtree or a colliding id is an error naming the node and the field, and no file is created. An override on something the base lacks is not an error here; it is kept and reported as an orphan by `prefab_read` (the base may change back).

Creates files in the project. To change an existing prefab, edit its file with `asset_write_text` (the document is plain JSON) and read it back with `prefab_read` to validate it.
