Make the engine read a model file again: forgets the cached meshes, textures, materials, skeletons and clips of a `.gltf` / `.glb`, so the next `asset_spawn_model` (or a scene load that names the file) loads it as it is on disk now.

You rarely need it: spawning or loading a model whose file was overwritten since it was last loaded already notices the change (size or modification time) and reloads it. Call `asset_reload` when the change might not show in the timestamp (a file rewritten within the file system's time resolution with the same size), or to be explicit after re-exporting a model.

Entities already spawned from the file keep drawing the old data until they are deleted and the model is spawned again. Give `path` exactly as `asset_list_models` returns it. Returns `{path, dropped}`, the number of cached assets forgotten (0 when nothing of the file was cached).
