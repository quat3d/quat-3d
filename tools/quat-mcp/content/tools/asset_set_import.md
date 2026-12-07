Change an asset's import settings: `{guid, path, kind, import, changed, settings?, cook?, stale, job?}`. The settings live in the asset's `.meta` as overrides of per-kind defaults; `import` **replaces** the stored overrides (`{}` restores the defaults), only keys that differ from a default are kept, and the answer shows what was stored (`import`) and every setting with defaults filled in (`settings`). `asset_info` shows the same.

Give exactly one of `path` and `guid`. A file with no `.meta` needs `asset_mint` first. Unknown keys and out-of-range values are errors that name the field and list the known keys, so a wrong call tells you the schema. Kinds without settings (scenes, scripts, shaders, LUTs, fonts, text, data) accept only `{}`.

Settings by kind (defaults in brackets):

- `texture`: `color_space` ("srgb" | "linear" | "normal"), `normal_layout` ("xy" | "rgb"), `mips` (true), `max_size` (8192; 4 to 16384), `codec` ("etc1s" | "uastc").
- `model` (glTF and glb): `scale` (1; above 0), `up_axis` ("y" | "z"; "z" turns a Z-up model upright), `simplify` (1; triangle share kept, 0 to 1), `lods` (1; 1 to 4 levels of detail), `lod_ratio` ([0.5, 0.25, 0.125]; triangle share of levels 1 to 3), `blend_to_mask` ("off" | alpha cutoff 0 to 1: BLEND materials become MASK), `colliders` ("none" | "convex" | "mesh").
- `hdri`: `max_width` (0 = keep the source; else 64 to 32768), `extract_sun` (true).
- `audio`: `stream` ("auto" | "always" | "never"), `loop` (false), `gain_db` (0; -60 to 24).

Models are cooked with these settings (`quat-cook --project`, and `quat-pack`): `stale: true` means the cooked file under `cooked/` no longer matches the source or the settings. `recook: true` re-cooks it now as a background job and adds `job: {id, state}`; follow it with `asset_cook_job`. Without `quat-cook` on the machine the settings are still stored and the answer carries `recook_error`.
