Drive an animation state machine the way gameplay code does: set its parameters and/or jump to a state. Transitions read the parameters on the next simulated frame (play mode), so `{"parameters": {"speed": 3}}` on a walking character moves it to its run state if a transition says `speed > 2`.

- `parameters`: values by name, numbers or booleans (booleans are stored as 1 / 0). Every name must be declared in the machine's `parameters`; the error lists the declared ones.
- `state`: a state name to jump to; the machine enters it (switching the animator's clip) on its next update. Naming the state that is already running restarts its clip from the start (a hard cut: the transition blend applies to a change of clip). A transition from a state to itself does the same.

Nothing changes when any part of the request is invalid. Returns the same report as `animation_params`. Scripts do the same with `e:set_anim_param(name, value)` and `e:set_anim_state(name)`; to change the machine's structure (states, transitions, which parameters exist), use `scene_update` on its `anim_state_machine` component.
