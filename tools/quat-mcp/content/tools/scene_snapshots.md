List the world snapshots `scene_snapshot` took and that have not expired, oldest first. Pass `delete` with a snapshot id to drop one, or `"all"` to drop every snapshot; this frees their memory and never touches the scene.

Returns `{snapshots: [{id, label, entities, bytes, frame?, sim_time_s?, expires_in_s}], bytes, limits: {count, bytes, ttl_s}}`.
