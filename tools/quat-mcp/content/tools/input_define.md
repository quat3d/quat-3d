Add or replace an input action and/or context in the game project's action map, `assets/input/actions.json`. Use it to give a game its own controls: a "build_mode" context with "rotate_piece", a "dash" button, and so on. Scripts then read these actions with `input.action("dash")`, and `input_bind` rebinds them per player.

`action` uses the actions.json format: `{name, type: "button" | "axis1d" | "axis2d", context?: "default", bindings?: ["key:space", "gamepad:south", "mouse:left", ...], trigger?, modifiers?, press_point?}`. docs/input.md lists the binding sources, triggers and modifiers. `context` is `{name, active?, exclusive?, consume?}`. An entry with an existing name replaces it. Give both to add a context together with its first action.

The whole map is validated before anything is written: the project's entries merged over the engine's defaults, every action's context defined, every binding known. An error names the field, and on an error the file and the live map stay as they were. On success the file is rewritten in canonical form and the running game switches to the new map at once. Players' own rebinds of actions that still exist are kept; injections and the context stack reset.

Returns `{action?: {name, replaced}, context?: {name, replaced}, file, actions, contexts}`, where `actions` and `contexts` count the merged map. `input_actions` shows the result.
