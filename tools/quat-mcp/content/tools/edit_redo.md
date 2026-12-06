Redo what `edit_undo` took back: `{}` or `{"steps": 2}`. Returns the same shape as `edit_undo`. A new edit after an undo discards the redo steps, so check `edit_history` (`redo`) when unsure.
