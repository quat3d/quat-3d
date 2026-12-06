The undo history: `{}` or `{"limit": 20}` -> `{can_undo, can_redo, undo_label, redo_label, clean, recording, undo: [labels, newest first], redo: [labels, next first], undo_count, redo_count, bytes}`.

`clean` is false when the scene has changed since it was last saved. `recording` is false while the scene plays. Use it to see what an `edit_undo` would take back before you call it.
