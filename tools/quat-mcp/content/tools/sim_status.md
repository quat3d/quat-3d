Report the scene's deterministic simulation (the fixed-tick, fixed-point simulation behind RTS-style games): `running`, the current `tick`, `tick_hz` (ticks per second, 20 by default), `speed`, `paused`, the number of `units` and `pending` commands, the state `hash` of the current tick, the match `seed`, and what `recording` and `replay` are doing (`last_replay` reports the replay that ran last: the tick it reached, its first mismatch and any error).

The simulation runs only in play mode, and only in scenes with a `sim_world` component (add it with `scene_create` / `scene_update`, then `sim_play`). Without one this returns `{"running": false}` and the other `sim_*` / `units_*` tools fail with a message saying how to start one.

The simulation is separate from physics and the scene clock: it advances in whole ticks, and every change to it goes through commands (`units_spawn` submits one), so a run can be recorded, replayed and compared hash by hash.
