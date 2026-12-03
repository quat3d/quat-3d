Watch a Lua expression over a running script's `self`, evaluated after every simulated frame, and optionally stop the game on it. Use it to find the frame where a value goes wrong ("when does `self.state` become `flee`?", "when does the path empty?").

- `expr`: a Lua expression over `self`, e.g. `self.state`, `self.hp <= 0`, `#self.path`. It sees a copy of `self` (three levels deep) and only the pure libraries (`string`, `table`, `math`, `utf8`, `pairs`, `tostring`, ...): no engine API, no `print`, so it cannot change the game. It must finish within 100,000 VM instructions.
- `entity`: the scripted entity (play mode only; watches end when play stops).
- `break`: `change` (default) stops the game when the value differs from the previous frame's; `true` stops it while the value is neither `nil` nor `false`; `never` only records the value.
- Remove one with `{"remove": <id>}`, or all with `{"remove": "all"}`.

When a watch stops the game, `events_poll` reports `script_stopped` and `script_debug` shows the watch and every watch's value. Continue with `debug_resume`, or `debug_step` frame by frame (a `true` watch that still holds stops again after each step).

Returns `{watch: {id, expr, entity, break, value, evaluated}, watches}`, or `{removed, watches}`. The value is `null` until the next simulated frame. An expression that fails (a typo, a `nil` index) reports its `error` in `script_debug` and never stops the game.
