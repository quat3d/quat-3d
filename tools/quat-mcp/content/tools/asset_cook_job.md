Follow, list or cancel a re-cook started by `asset_set_import` with `recook: true`: `{id, path, state, error?, output?}` with `state` one of `running`, `done`, `failed`, `cancelled`. Without `id` it lists the recent jobs `{jobs: [...]}` (the last 16 finished ones are kept). `cancel: true` (with `id`) stops a running job.

A job runs `quat-cook` on the model with the settings in its `.meta` and writes the result under `cooked/` beside a stamp file; `output` is the tail of the cooker's log, `error` says why a job failed. Poll until `state` is no longer `running`.
