Undo the last scene edit: `{}` takes back one step, `{"steps": 3}` three (as many as exist, at most 100). Returns `{done: [labels], can_undo, can_redo, undo_label, redo_label, clean, recording}`.

The history is shared with the editor, so this takes back the person's last edit as readily as yours; read `edit_history` first when they may have been working too. `scene_create`, `scene_update`, `scene_remove_components`, `scene_destroy`, `scene_set_parent`, `scene_duplicate`, `scene_clear`, `asset_spawn_model`, `terrain_set` and `scene_batch` (one step per batch) record. A step restores only the entities it touched, so edits elsewhere survive an undo. Edits made through other tools (render and environment settings, terrain stamps, materials, files) are not recorded and not undone.

Fails when there is nothing to undo, or while the scene is playing (play-mode edits are discarded at Stop and never recorded). Loading a scene from outside the editor clears the history.
