Point the viewport camera so an entity (or, with no entity, the whole scene) fills the view; returns the new camera. Handy right before a screenshot.

Fails with "the game owns the view" while a running game owns its camera (see `camera_set`).
