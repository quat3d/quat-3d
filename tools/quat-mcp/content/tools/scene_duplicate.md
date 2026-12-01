Clone an entity together with its children, as the editor's Duplicate does; returns `{id, name, ids}` (`id` is the copy, `ids` every entity created, the copy first). Every component is copied, and what a copy must not share is reset: a rigid body or character gets its own physics body, an audio source its own sound, a replicated entity a new network id. Joints between entities of the copied tree (a door hinged to its frame) connect the copies; joints to entities outside it keep their target. Children keep their names; the copy is named "<name> copy" unless you give `name`.

The copy goes next to the source (same parent, same world placement). `parent` puts it elsewhere (`null` makes it a root entity) and keeps its world placement; `position` then moves it to a world point. `recursive: false` copies the entity alone.

Use it to repeat something already built (a lamp post with its light, a fence segment, an enemy with its weapon) instead of rebuilding it from `scene_get` output. It also works inside `scene_batch`, where `"entity": "@N"` duplicates what command N created:

```json
{"commands": [
  {"method": "scene.duplicate", "params": {"entity": "lamp post", "position": [4, 0, 0]}},
  {"method": "scene.duplicate", "params": {"entity": "@0", "position": [8, 0, 0], "name": "lamp post 3"}}]}
```
