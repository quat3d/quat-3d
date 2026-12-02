Remove an action and/or a context from the game project's `assets/input/actions.json`. Name it with `action` and/or `context`. A context that an action still uses cannot be removed; remove the action first, or both in one call. Removing an action that overrode an engine default (for example a re-bound `jump`) brings the default back. The engine's own default actions are not in the file and cannot be removed. The map is validated and the live game switches to it as with `input_define`.

Returns `{removed_action?, removed_context?, file, actions, contexts}`.
