Run many commands in one engine frame — the efficient way to build. Each command is `{method, params}` where method is an engine method (scene.create, scene.update, `scene.remove_components`, scene.destroy, `scene.set_parent`, scene.clear, environment.set, camera.set, camera.frame, `world.ground_height`, …) and params is exactly what the matching tool takes.

In entity/parent fields, the string `"@N"` means the id returned by command N (0-based) of this batch, so you can create a parent and its children together:

```json
[{"method": "scene.create", "params": {"name": "Table",
   "components": {"transform": {"position": [0, 0, 0]}}}},
 {"method": "scene.create", "params": {"name": "Table_Top", "parent": "@0",
   "components": {"transform": {"position": [0, 0.75, 0], "scale": [1.6, 0.06, 0.9]},
                  "primitive": {"shape": "cube", "color": "#8b5a2b"}}}}]
```

Returns `{results: [{ok: true, result} | {ok: false, error: {code, message}}]}` in command order. With `stop_on_error` (default true) the batch stops at the first failure and later commands do not run (earlier ones stay applied). Screenshots cannot be batched. Keep batches to a few hundred commands.

Set `atomic: true` to make the batch all or nothing. Use it for edits that must not be left half done, such as building an object from parts, re-parenting a group, or replacing several entities. The batch first runs on a copy of the scene, and the real scene changes only when every command succeeded there. If anything fails, nothing is applied: the reply is `{atomic: true, applied: false, failed_command, error, results}`, where the successful commands show `{ok: true, applied: false}` because their ids never existed. On success the reply is `{atomic: true, applied: true, results}`. Atomic batches accept only `scene.create`, `scene.update`, `scene.remove_components`, `scene.destroy`, `scene.set_parent`, `scene.duplicate` and `scene.clear`, the edits a scene snapshot can undo. They always stop at the first failure, and they copy the scene once, so prefer plain batches for very large scenes when atomicity doesn't matter.
