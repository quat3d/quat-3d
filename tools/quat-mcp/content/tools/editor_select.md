Select an entity in the editor, so the person sees which one you mean in the hierarchy, inspector and viewport: `{"entity": 12}` or `{"entity": "Watchtower"}`; `{"entity": null}` clears the selection. Returns `{entity, name}`.

`"frame": true` also moves the editor's viewport camera to frame the entity and returns the new `camera`. That changes what the person is looking at, so use it when they asked to be shown something; for your own checks use `screenshot` with a `camera`, which leaves their view alone.

Editor builds only; elsewhere the tool reports that it is unavailable in this build.
