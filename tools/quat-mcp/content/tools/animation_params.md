Read an animation state machine's live state: the state it is in, how long it has been there, its parameters' values, and the clip the animator is playing. Use it to check why a character is in the wrong animation ("is `speed` what I think it is?") or to follow a machine between `debug_step`s.

Give `entity`, the model root carrying the `anim_state_machine` component (author the machine itself with `scene_update`; the `anim_state_machine` entry in the components reference describes the format).

Returns `{entity, current, state_time, parameters: {name: value}, states: [names], clip?}`. `current` is `null` until the machine starts: machines run in play mode only (`sim_play`), and enter their initial state on the first simulated frame.
