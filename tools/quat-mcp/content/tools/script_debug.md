The script debugger's state: the breakpoints (`script_break`) with how often each line ran, the watches (`script_watch`) with their latest values, and where the game stopped, if a breakpoint or watch stopped it.

Returns `{running, breakpoints: [{id, file, line, condition?, hits, error?}], watches: [{id, expr, entity, break, value, evaluated, error?}], stopped, paused}`:
- `stopped` is `null` while nothing has stopped the game, else `{id, reason: "breakpoint"|"watch", breakpoint|watch: <id>, entity, file, line?, stack?, watches}`. For a breakpoint, `stack` lists the call frames innermost first, each `{function, path, line, locals}` (locals as values, tables to two levels); engine-called callbacks are labelled `<file:line>` where they are defined. The stop stays until the game runs another frame.
- `paused` is the simulation clock's state; `debug_resume` continues, `debug_step` advances one frame.
- `error` on a breakpoint is its condition's last error; on a watch, its expression's.
