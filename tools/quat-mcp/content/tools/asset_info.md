An asset's stable identity: `{guid, path, kind, managed, import, folder?, warnings?}`. Give the asset's project-relative `path` or its `guid` (exactly one).

The GUID is 32 hex digits minted once and stored in the `.meta` file beside the asset (`crate.glb.meta`), so it survives rename and move: a scene that stores the GUID still finds the asset after `crate.glb` is moved to another folder. `path` is where the asset is now; `kind` is as in `asset_list` (`model`, `texture`, `audio`, `data`, `scene`, ...), or `folder` for an asset folder such as a terrain texture set. `import` holds the per-asset import settings the `.meta` overrides (empty means defaults). `warnings` repeats what the scan said about this asset (an unreadable `.meta`; a copied file that repeats another asset's GUID, which is then reported under a provisional GUID that `asset_mint` stores for real; a path that differs from another only in case).

A file that has no `.meta` yet answers `{managed: false, guid: null, path, kind}`: it is usable by path, and `asset_mint` gives it a GUID. An unknown path or GUID is a not-found error. Reading never writes a `.meta`.

`asset_list` rows carry the same `guid` for assets that have one; use `asset_resolve` for many references at once.
