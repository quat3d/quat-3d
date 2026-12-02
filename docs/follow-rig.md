# Follow rig (G15.2)

The follow rig is the third-person camera. A `FollowRig` component on a
camera entity follows a target entity, usually the player, and drives the
camera's `Transform`. A `Camera` on the same entity stays the lens. The rig
works out of the box. A game shapes it further from Lua: it can write any
field at runtime, or adjust each frame's pose in an `on_camera` hook.

```json
"components": {
  "camera": {"fov_deg": 60},
  "follow_rig": {"target": "Player", "pivot_offset": [0, 0.8, 0], "shoulder_offset": 0.5,
                 "yaw_deg": -90, "pitch_deg": -20, "distance": 7,
                 "min_distance": 2.5, "max_distance": 12, "look_ahead_s": 0.25},
  "follow_rig_input": {"orbit": "look_x", "pitch": "look_y",
                       "orbit_delta": "camera.orbit_mouse", "pitch_delta": "camera.pitch_mouse",
                       "zoom": "camera.zoom"}
}
```

The Coin Collector (`games/coin-collector`) is the worked example: the
engine rig with a short Lua behaviour on top
(`assets/scripts/coin_collector/follow_camera.lua`).

## What it follows

`target` is the entity to follow, given as a unique name or an entity id.
Scene files keep the name. When the entity is gone, or not loaded yet, the
rig looks the name up again each frame, so a respawned player with the same
name is followed again. A rig without a live target leaves the camera where
it is.

- **Pivot.** The camera orbits a pivot at the target's position plus
  `pivot_offset`. The offset is in the target's frame: it turns with the
  target but ignores its scale. `[0, 1.6, 0]` puts the pivot over the
  head.
- **Shoulder.** `shoulder_offset` moves the pivot to the camera's right, in
  metres; a negative value is the left shoulder. The camera looks parallel
  to its heading, so the target sits off-centre, as in an over-the-shoulder
  view. Negate the offset to swap shoulders; the shoulder spring makes the
  swap glide.
- **Look height.** `look_height` aims the camera this far above the pivot,
  without moving the eye.

## How it moves

The authored `yaw_deg`, `pitch_deg` and `distance` are **targets**, kept
within `min_pitch_deg`..`max_pitch_deg` and `min_distance`..`max_distance`.
The rig's damped state chases them with the exact critically damped springs
of `engine/core/spring.hpp`, as the orbit rig does
([`camera-rig.md`](camera-rig.md)). The springs never overshoot and give the
same motion at any frame rate. Yaw takes the shortest arc, and distance is
damped on a log scale.

| Half-life | Smooths |
|---|---|
| `position_halflife_s` | The pivot, horizontally |
| `vertical_halflife_s` | The pivot, vertically, so a jump bobs the view less |
| `rotation_halflife_s` | Yaw and pitch |
| `zoom_halflife_s` | Distance |
| `shoulder_halflife_s` | The shoulder offset |

A half-life of 0 makes that part rigid.

- **Look-ahead.** The pivot leads the target along its horizontal velocity
  by `look_ahead_s` seconds, at most `look_ahead_max` metres, smoothed by
  `look_ahead_halflife_s`. The rig measures the velocity itself from the
  target's motion, so any target works, character or not.
- **Cuts.** When the target moves farther than `snap_distance` in one update,
  for example on a respawn or a teleport, the rig cuts to it instead of
  gliding across the level. A cut on the rig that drives the view also
  restarts temporal history (TAA, R11), as a camera switch does; the first
  frame and remote `immediate` are cuts too.
- **Lens.** With `focus_lens` (the default), the `Camera`'s depth of field
  (R20) stays focused on the aim point.

## Collision

With `collision` on (the default), the rig sweeps a sphere of
`collision_radius` against the physics world. It uses the A10.1 shape cast
against static and dynamic bodies; characters and triggers do not block the
camera.

Collision is a chain of casts, target → pivot → shoulder → camera, and no
link may pass a hit (Haigh-Hutchinson, *Real-Time Cameras*, 2009, ch. 7):

1. The pivot is cast from the anchor: the target's position plus
   `pivot_offset`, undamped. Spring lag, look-ahead and the `on_camera` hook
   can each move the pivot into or past a wall; this cast brings it back to
   the target's side.
2. The shoulder is cast sideways from the pivot, so a shoulder against a
   wall stops a radius short of it.
3. The camera is cast from the shouldered pivot back to the desired
   distance. A hit shortens the distance. The camera never goes past the
   hit, however close it is. When the camera ends up closer to the pivot
   than `collision_min_distance`, the rig reports `current.too_close` so the
   game can fade or hide the target, as shipping cameras do.
4. **Pull in at once, ease out slowly.** A hit closer than the current
   distance moves the camera there in the same frame, so the camera never
   shows the inside of a wall. When the obstruction clears, the camera
   returns on a spring with `collision_ease_out_halflife_s`, so it does not
   pop back. This is the standard occlusion response (Haigh-Hutchinson,
   *Real-Time Cameras*, 2009, ch. 7; Nesky, *50 Game Camera Mistakes*,
   GDC 2014).

The cast ignores the camera, the target and the target's children, up to
256 entities (`follow_max_ignored`); deeper descendants of a larger hierarchy
can block the camera. Because
the sphere is swept rather than sampled, thin obstacles such as poles,
railings and thin walls stop it too. A rig without a physics world, as in
edit mode, has no collision.

The CI row `follow-wall` renders `assets/scenes/follow_wall.json`. In that
scene the rig's desired spot is behind a wall, and collision pulls the camera
in front of it.

## Order in a frame

The rig runs after physics, character movement, scripts and the transform
pass, and before anything renders (WorldRuntime's `pre_render` hook). The
camera therefore shows the target where this frame draws it, never a frame
late. Each update runs these steps in order:

1. **Input.** `follow_rig_input` moves the targets.
2. **Solve.** The springs and look-ahead advance.
3. **Hook.** The camera entity's script runs `on_camera(self, dt, pose)`,
   which may edit the solved pose.
4. **Collision** runs on the pose the hook left.
5. **Placement.** The camera's transform and its children are written.

The hook runs after the solve so that it edits the output, never the
spring state: a script cannot fight the springs, and nothing it does
accumulates. It runs before collision so that whatever it asks for, the
camera still stays out of walls. To change the targets themselves, smoothed,
a script writes the component: `self.entity:set("follow_rig", {distance =
3})`. The rig runs on real time, so a paused game's camera still settles and
orbits.

## Input

`follow_rig_input` names the G5 actions that drive the rig
([`input.md`](input.md)):

| Field | Action | Meaning |
|---|---|---|
| `orbit` | axis1d, rate | Positive turns right; `orbit_speed_deg` per second (a stick: `look_x`) |
| `pitch` | axis1d, rate | Positive looks up; `pitch_speed_deg` per second (`look_y`) |
| `orbit_delta` | axis1d, per frame | e.g. `mouse:delta_x` with `"with": "mouse:right"`; `orbit_delta_deg` per unit |
| `pitch_delta` | axis1d, per frame | e.g. `mouse:delta_y`; moving the mouse down looks down (`invert_pitch` flips both pitch inputs) |
| `zoom` | axis1d, per frame | Wheel steps; positive zooms in by `zoom_step` |

The rig only takes input while the game view is live: always in a
non-editor build, and in the editor during Play through the game camera.
The mouse is captured the way Play captures it for the fly camera: binding
the mouse deltas `with` the right button makes a right-drag orbit.

## The game camera

The scene's active camera (`camera.active`) is the camera the game renders
through. Choosing it is one code path, `scene::set_active_camera`, which
every caller uses:

- the Inspector's *Active* box;
- Lua: `camera.set_active(e)`;
- remote: `camera.active.set {entity}`, and the quat-mcp tool
  `camera_active_set`.

In the editor, Play looks through the active camera when the *Game camera*
box is ticked. `QUAT_GAME_CAMERA=1` ticks it at startup, and remote
`camera.active.set {view: true}` ticks it too, so `render.screenshot` shows
what the player sees (`src/app/game_camera.hpp`).

## Remote and MCP

- `camera.follow.get {entity?}` returns the rig's fields and `current`: the
  damped pivot, yaw, pitch and distance, plus `eye`, `aim`,
  `collision_distance`, `blocked` and `too_close`.
- `camera.follow.set {entity?, immediate?, input?, ...follow_rig fields}`
  attaches a rig, adding one to `entity` if it has none, or drives an
  existing one. `immediate` cuts there at once.
- `camera.active.get` and `camera.active.set {entity?, view?}` read and set
  the game camera.

The quat-mcp tools are `camera_follow_get`, `camera_follow_set`,
`camera_active_get` and `camera_active_set`.

## Not here yet

- Lock-on framing (G14). It will aim yaw and pitch at a second target
  through the same solve → hook → collision order. Until then, a script can
  do it in `on_camera`.
- Cutscene tracks (G15.3).
