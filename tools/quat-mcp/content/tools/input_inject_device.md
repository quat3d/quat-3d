Press keys, click or move the mouse, or push gamepad buttons and sticks for some frames, as raw device input. Use it to playtest scripts that read the devices directly (`input.key`, `input.key_pressed`, `input.mouse_delta`, `input.mouse_position`, `input.mouse_wheel`, `input.gamepad_button`, `input.gamepad_axis`); for scripts that read named actions, `input_inject` is simpler. Injected input also drives every action bound to that key or button.

- `{"device": "keyboard", "key": "space"}` presses space for one frame; `"frames": 120` holds it for about two seconds at 60 fps.
- `{"device": "mouse", "button": "left"}` clicks; `{"device": "mouse", "axis": "delta", "value": [40, 0], "frames": 10}` moves the mouse 40 px right every frame for 10 frames; `"axis": "position"` places the pointer (window coordinates); `"axis": "wheel"` scrolls (steps per frame, + away from the user).
- `{"device": "gamepad", "axis": "left_y", "value": -1, "frames": 60}` pushes the left stick forward (y down is positive); `{"device": "gamepad", "button": "south"}` presses A. A gamepad injection makes the gamepad read as connected.
- `"value": false` holds a key or button released for those frames, overriding the real device.

Injected keys and mouse input are read even while the editor UI has focus (a text field the user was typing in, a panel under the pointer), which would otherwise swallow them. It reads exactly like real input: the first frame is "pressed", the following ones "held", and the frame after the last one "released". Injecting the same key or axis again replaces the earlier injection. `{"clear": true}` stops every injection (`"device"` limits it to one device); the next frame reads the real devices again.

Run the simulation (`sim_play`) and check the effect with `debug_watch`, `debug_log` or `screenshot`.
