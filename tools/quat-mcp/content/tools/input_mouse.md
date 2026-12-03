Check whether the engine window holds the mouse, and hand it back to the user. The window captures the mouse while the editor's viewport camera flies with the right mouse button held (the cursor is hidden and every motion turns the view); releasing the button, or the window losing focus, ends it.

Use it when a person playtesting says the mouse or the editor UI stopped responding: `{"release": true}` ends the capture as releasing the right button does (the cursor comes back where the look began). Without `release` it only reports.

Returns `{captured, released}`: whether the window holds the mouse after the call, and whether this call released it. Fails with `unavailable` in a build without a window.
