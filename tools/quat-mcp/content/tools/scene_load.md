Replace the current scene with one loaded from a project-relative JSON path; returns `{path}`, plus `warnings` when the file names assets the load refused. Unsaved changes are lost.

Asset paths inside the file (`mesh.gltf`, `model_node.gltf`) must be project-relative, or absolute inside the project. A path that leads out of the project (`..`, an absolute path elsewhere, a symlink pointing out) is refused for its entity: the entity loads without that mesh or model node, and a warning names the entity, the field and the path. Copy the file into the project and point the scene at it. An `instanced_mesh.gltf` that climbs out with `..` or is absolute makes the whole load fail, as any malformed component does.

The user is asked to confirm first (the client shows them a question). If the client cannot ask, the call is refused with the question: ask the user yourself and call again with `confirm: true` only if they agree.
