Change a decal (`entity`: id or exact name) and return its report: any placement field (`position`, `normal`, `size`, `depth`, `rotation_deg` — the others keep their value) and any look field `decal_place` takes (`albedo`, `normal_map`, `orm`, `color`, `opacity`, `roughness`, `metallic`, `normal_strength`, `channels`, `angle_fade`, `edge_fade`, `sort_order`, `fade_distance`, `fade_length`).

The edit is all or nothing: an invalid field changes nothing and the error names it. Rename a decal with `scene_set` (its `name`).
