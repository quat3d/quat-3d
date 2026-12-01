Choose the game camera and look through it. `entity` makes that camera the scene's active camera, the one the game renders through. Lua's `camera.set_active` and the Inspector's Active box do the same. `view: true` makes the editor's Play view, and so `screenshot`, look through the active camera (the "Game camera" box); `view: false` returns to the editor's free camera.

To see what the player sees: `camera_active_set {"entity": "Camera", "view": true}`, `sim_play`, then `screenshot`. Without the editor the view always looks through the game camera, so `view: false` fails there.
