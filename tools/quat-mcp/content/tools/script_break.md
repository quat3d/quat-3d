Set a breakpoint in a gameplay script: when the game runs `line` of `file` (a path as `script_list` shows it), it records the call stack with each frame's local variables, lets the frame finish, and then pauses the game before the next one. Use it to catch the moment something goes wrong ("why does the guard stop chasing?") without guessing where to print.

- `condition` (optional): stop only when this Lua expression over the line's local variables holds, e.g. `self.hp < 10` or `target == nil`. Locals are copies (tables to two levels), so the condition cannot change the game.
- Breakpoints can be set before `sim_play`; they stay set across Play / Stop until removed. A breakpoint on a `function ...` line also fires when the script first loads (that stop has no entity).
- Remove one with `{"remove": <id>}`, or all with `{"remove": "all"}`.

When the game stops, `events_poll` reports a `script_stopped` event and `script_debug` shows where: the file, line, entity and the stack. Then:
- `script_inspect` / `script_eval` to look around (the game is paused, the script state is live),
- `debug_step {"frames": 1}` to run one more frame (the breakpoint fires again if its line runs),
- `debug_resume` to continue.

Breakpoints fire only in simulated frames: a line that `script_call` or `script_eval` runs while the game is paused is not a hit. A stop drops steps still queued by `debug_step` (its reply says `cut_short`). Only the first hit of a frame stops it; a breakpoint's `hits` counts every time its line ran. Breakpoints slow scripts slightly while any are set (every script line is checked), so remove them when done.

Returns `{breakpoint: {id, file, line, condition?, hits}, breakpoints}`, or `{removed, breakpoints}`. Errors name the problem: an unknown file, a line past the end, a condition that is not a Lua expression.
