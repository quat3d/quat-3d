Run `ticks` simulation ticks now (1 to 1000, default 1) and return the new `tick` and its state `hash`. Commands submitted before (such as `units_spawn`) are applied at the start of the tick they were scheduled for.

Use it with `sim_pause` to advance the simulation exactly: pause, issue commands, step, then inspect with `units_query` or `screenshot`. Stepping while a replay plays (`sim_replay` with `mode: "play"`) advances the replay.
