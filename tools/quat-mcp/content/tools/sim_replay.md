Play back a replay file recorded with `sim_record` (`path` relative to the project root). The running simulation's state is replaced by the replay's starting state, and the recorded commands are fed in at their ticks.

- `mode: "run"` (default) simulates the whole replay now (or up to `until_tick`) and returns `ok`, the `tick` reached and, when the state ever differed from the recording, the `first_mismatch_tick` with the `expected` and `actual` hashes. With `verify` (default true) it stops at the first mismatch, leaving the world on that tick to inspect with `units_query`.
- `mode: "play"` loads it and lets the frame loop play it at the simulation's speed; `sim_status` reports progress. At the end the simulation pauses on the last tick.

The scene must have the same simulation setup (game rules) as the one that recorded the file. Replaying discards the current simulation state; a file that cannot be replayed leaves it untouched. While a replay plays, `units_spawn` is refused.
