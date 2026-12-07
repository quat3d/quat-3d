Copy an asset file or folder: `{created: [{guid, from, to}], created_total}`. Every copy gets its **own fresh GUID** (so the copy is a separate asset, not a second name for the original) and keeps the original's import settings; for a folder every asset inside is copied the same way.

`from` and `to` are project-relative paths under an asset root. `to` must not exist, and a file keeps its extension. A `.gltf` that names external files can only be copied within its own folder (or copy the folder). The original is never touched. To rename or move instead, use `asset_move`.
