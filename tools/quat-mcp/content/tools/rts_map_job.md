Report on an asynchronous map bake or check started with `rts_map_bake` or `rts_map_status` and `async: true`, or cancel it. Returns `{id, kind: "bake" | "check", state, path, progress, restarts, cancel_requested, result?, error?}`. `state` is `loading` (a check reads the file), `gathering` (the scene is read a few rows per frame; `restarts` counts how often the scene changed under the read and it started over, and after three the job fails), `baking` (a worker computes and writes the file), then `done` (`result` holds what the synchronous call would have returned), `failed` (`error` says why) or `cancelled`. `progress` runs from 0 to 1.

`cancel: true` stops the job: at once while the scene is being read, and at the worker's next check while it bakes (no file is written). Without `id` it lists every job. The last 16 finished jobs are kept; an unknown id is an error.

Jobs advance as frames render, so poll with a pause between calls: a paused or unrendered game does not advance them.
