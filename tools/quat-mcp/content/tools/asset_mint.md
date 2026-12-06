Give an asset file a `.meta` with a fresh random GUID: `{guid, path, kind, created}`. Idempotent: an asset that already has a `.meta` answers its existing GUID with `created: false`.

`path` is a project-relative file under `assets`, `sample-assets` or `scenes` whose extension the engine knows (see `asset_list` kinds), or a folder there, which becomes an asset folder (a `<folder>.meta` beside it, as for terrain texture sets). The `.meta` is written next to the file, as JSON, and is meant to be committed with it: a copy of the file that brings its `.meta` along is detected by the scan (`asset_info` warns and shows a provisional GUID); `asset_mint` on the copy writes it a fresh GUID. A `.meta` that exists but is not valid is never overwritten; the error names it, so fix or delete it first.

Most workflows do not need this: the editor and a scan with minting give every asset a GUID. Use it when a script or tool must hold a stable reference to an asset that has none yet.
