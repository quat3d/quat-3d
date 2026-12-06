Resolve asset references to their current paths: `{resolved: [{guid, path, state, managed, kind?}]}`, one per reference, in order (at most 10000 per call).

A reference is a bare project path (`"assets/a.png"`), `"guid:<32 hex>"`, or `{guid?, path?}` as scenes store it: the GUID plus the path last seen. The GUID wins when it is known:

- `ok`: found. The GUID matched (and the path hint, if given, is where the asset is now), or a path-only reference names an existing asset (`guid` is null and `managed` false when the file has no `.meta`; `asset_mint` gives it one).
- `stale_hint`: found, but the path hint is out of date (the asset was moved or renamed), or the GUID is unknown and the path names another asset, whose GUID is returned. `path` is the current path to use and to save back into the scene.
- `missing`: neither the GUID nor the path is an asset. `guid` and `path` echo the input, so the report can name what broke.

Paths are matched like the file system on a case-insensitive volume (`Assets\A.PNG` finds `assets/a.png`), and `\` is accepted as a separator. Use this to check a scene's references before and after moving or renaming files.
