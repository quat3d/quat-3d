Record the whole world now so you can ask later what changed: every entity with its name, parent and components, as `scene_get` reports them. Take one before something you want to check, for example a few seconds of play, a script change or a batch of edits, then call `scene_diff` with it.

`label` names the snapshot, so `scene_diff` can refer to it by name ("before_jump"); the newest snapshot with a label wins. Snapshots are bounded and expire: at most 16 are kept, with at most 256 MiB of records, each for 30 minutes. When a new one needs room the oldest go first, and the reply lists them in `evicted`.

Returns `{id, label, entities, bytes, frame?, sim_time_s?, expires_in_s, evicted}`. `frame` and `sim_time_s` say when it was taken.
