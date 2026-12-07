# Gameplay scripting (Lua)

quat-3d runs gameplay code written in **Lua 5.4**. A script is a `.lua` file
under `assets/scripts/`; an entity runs it through its `script` component.
Scripts run while the game plays (Play mode: the editor's Play button,
`sim.play`, `QUAT_PLAY=1`, or a `QUAT_SCENE` game in the non-editor build)
and reload when their file changes. This page is the full
reference of what a script can do; AI assistants read it through quat-mcp
(`quat://docs/scripting`).

## A first script

```lua
-- assets/scripts/spinner.lua
local Spinner = {
    properties = { speed = 90 }, -- degrees per second, editable per entity
}

function Spinner:on_start()
    print("spinning", self.entity:name())
end

function Spinner:on_update(dt)
    self.entity:rotate(quat.angle_axis(self.speed * dt, vec3(0, 1, 0)))
end

return Spinner
```

Attach it: in the editor, *Add component → Script* and pick the file; over
the remote API / MCP, `scene.update {entity, components: {script: {path:
"spinner.lua"}}}`; in a scene file, `"script": {"path": "spinner.lua"}`.

## Script files

- A script returns a table of callbacks (`return Spinner`). A script that
  returns nothing works too: its global functions are the callbacks
  (`function on_update(self, dt) ... end`).
- Each file has its own globals; one file runs once per play session and all
  entities using it share that module (top-level `local`s are shared too).
- Each entity gets its own instance table, `self`. `self.entity` is the
  entity; declared properties are fields of `self`; anything else you store
  on `self` is per-entity state. Callbacks not defined on `self` are looked up
  on the script's table.
- Paths are relative to `assets/scripts/` and use `/`: `"coin_collector/coin.lua"`.
- `require("<name>")` of a game's native Lua module (G17.1,
  [`game-modules.md`](game-modules.md)) returns the module's functions instead
  of loading a file.
- `require("lib.util")` (or `"lib/util"`) loads `assets/scripts/lib/util.lua`
  once and returns what it returns. Nothing outside `assets/scripts/` can be
  loaded.

## Callbacks

| Callback | When |
|---|---|
| `on_start(self)` | Once, before the instance's first update (the frame after the entity got its script). |
| `on_fixed_update(self, dt)` | At a fixed 60 Hz (`dt` = 1/60), before `on_update`; up to 5 per frame. |
| `on_update(self, dt)` | Every simulated frame; `dt` is the simulation time step (seconds). |
| `on_trigger_enter(self, other)` | A sensor overlap began: either this entity's sensor collider was entered by `other`, or this entity entered `other`'s sensor. |
| `on_trigger_exit(self, other)` | That overlap ended. |
| `on_destroy(self)` | The instance ends: the entity was destroyed, its script removed, disabled or pointed at another file, or the file was hot-reloaded. |
| `on_camera(self, dt, pose)` | A camera with a `follow_rig` (G15.2): every rendered frame, after the rig's springs and before its collision. Edit `pose` in place; see [Cameras](#cameras-camera). |

Order within a frame: physics steps, trigger callbacks fire, new instances
start (`on_start`), `on_fixed_update`, `on_update`, then the destroys
requested during the frame happen. Movement commands a script gives
(`move`, impulses) take effect at the next physics step.

While the simulation clock is paused (`debug_pause`), scripts are paused too;
`debug_step` advances them one frame per step.

Characters (`character` component) take part in triggers: walking a
character into a sensor fires both entities' callbacks.

## Errors

A callback that raises an error stops that entity's script (the others keep
running). The error, with the file and line (`coin.lua:12: attempt to index
a nil value`) and a short traceback, goes to the engine log (category
`script`, level `error`; `debug_log`) and to the script's status (editor
*Stats → Scripts*, `script.list`). Fixing and saving the file restarts the
stopped instances.

Engine calls report misuse the same way: `e:position()` on a destroyed
entity raises `stale.lua:14: entity 42 no longer exists`; `e:set("collider",
{radius = 2})` raises the codec's message (`collider.radius: unknown field
(known: shape, half_extents, offset, sensor)`). Use `pcall` to handle an
error yourself.

## Limits and sandbox

- Each callback (and each file's first run) may execute at most **5 million
  Lua instructions** and grow the heap by at most **64 MiB**; all scripts
  together use at most **256 MiB**. A script past a limit is stopped with
  `instruction limit exceeded (…): an endless loop?` or `memory limit
  exceeded`; `pcall` cannot catch these.
- Available: `assert error ipairs next pairs pcall xpcall select tonumber
  tostring type rawequal rawget rawset rawlen setmetatable getmetatable
  require print _VERSION` and the `string`, `table`, `math`, `utf8`,
  `coroutine` libraries. **Not available:** `io`, `os`, `package`, `debug`,
  `load`, `loadfile`, `dofile`, `collectgarbage`. Engine and library tables are
  read-only (`rawset` on them fails too); `getmetatable` returns nothing for
  engine values; `setmetatable` refuses a metatable with `__gc` (finalizers
  would run outside the limits — clean up in `on_destroy`). An error object
  that is not a string or number is reported by its type, without calling its
  `__tostring`.
- Use `time` instead of `os.clock`, and the log instead of `io.write`.

## Debugging scripts

While the game plays, a model or a tool can read and drive running scripts
over the remote endpoint (ROADMAP A10.3, issue #327; quat-mcp
`script_inspect`, `script_call`, `script_eval`; [remote-control.md](remote-control.md#script-debugging-a142)):

- **`script.inspect {entity, path?}`** returns a script's `self` as JSON.
  The read is raw (no metamethod and no script code runs), bounded in depth
  and size, and cycle-safe.
- **`script.call {entity, fn, args?}`** calls `fn(self, args...)`. `fn` is
  only a function the script itself defines on `self` or its module, looked
  up raw by a plain name: never a dotted path, a global, or a library or
  engine function. It runs under the callback limits, and an error disables
  the instance as an error in `on_update` would.
- **`script.eval {code, entity?}`** runs a snippet in the play session.
  `self` is bound when an entity is given, and `print` is captured into the
  reply.

### Breakpoints and watches

Issue #331; quat-mcp `script_break`, `script_watch`, `script_debug`
([remote-control.md](remote-control.md#breakpoints-and-watches-331)).

- **Breakpoints** name a file and line (and optionally a condition). While
  any exist, the VM's line hook is installed (it costs every script line,
  so it is removed with the last breakpoint). When a breakpoint's line runs,
  the hook records the call stack with each frame's locals, read raw (no
  metamethod runs, nothing is allocated in Lua). At most 64 hits per frame
  are kept, and an unconditional breakpoint keeps only its first.
- **The stop:** a callback cannot be suspended mid-frame (it runs inside a
  protected call in the frame loop), so it runs to its end. At the end of
  the update the first recorded hit whose condition holds becomes the stop:
  the simulation clock pauses, so the frame finishes and the game holds
  before the next one. A frame the loop splits into simulation slices
  (a long or time-scaled frame) holds after the stop too: no script runs
  in its later slices. Continuing (`debug.resume`) or stepping
  (`debug.step`) resumes exactly where the game was. A stop drops any
  `debug.step` steps still queued (their reply says `cut_short`), or the game
  would step on past it. Breakpoints fire only in simulated frames: a line
  that `script.call` or `script.eval` runs outside `update()` (for instance
  while the game is paused) is neither a hit nor counted in `hits`.
- **Paths:** a breakpoint's file is read through the confined walk
  (`core::read_confined` below `assets/scripts/`), so `..`, absolute paths
  and symlinks leading out of the folder are refused.
- **Watches** are expressions over a running script's `self`, evaluated
  once per simulated frame after the callbacks. `change` stops when the
  value differs from the previous frame's, `true` while it holds, `never`
  only records it.
- **Conditions and watches cannot change the game.** They compile as text
  (`return (<expr>)`), run in an environment over the pure libraries only
  (`string`, `table`, `math`, `utf8` and the side-effect-free base
  functions: no engine API, `require` or `print`), on copies of the values
  (locals two levels deep, `self` three), and under a 100,000-instruction
  budget. An error is recorded on the breakpoint or watch and never stops
  the game.


Who can reach these calls:

- **Network:** the endpoint listens on loopback only. A `QUAT_REMOTE_TOKEN`
  gates it, and quat-mcp passes the token on.
- **Build:** remote control is compiled out of the shipping player
  (`quat-player-shipping`, what `quat-pack --config shipping` ships).
- **Session:** the calls work only in play mode, on the game's own Lua
  state. There is none outside play.
- **Consent:** quat-mcp asks the user to confirm every `script_call` and
  `script_eval`.

What a snippet can do: exactly what a game script can do, and no more.

- **The sandbox:** it compiles as text, never bytecode. It runs in a fresh
  environment over the scripts' sandbox ([Limits and
  sandbox](#limits-and-sandbox)): no `io`, `os`, `debug`, `package`,
  `load`, `loadfile`, `dofile` or `collectgarbage`, and `require` reaches
  only `assets/scripts/`.
- **Shared tables stay unchanged:** the library and engine tables are
  read-only proxies, so `string.rep = nil`, `rawset(string, …)` and their
  like fail, and every game script keeps seeing the real library.
  `getmetatable` returns nothing for engine values (`vec3`, entities) and
  `false` for environments, so their metatables cannot be reached either.
- **Globals do not leak:** globals the snippet defines live in its own
  environment and are gone when it ends.
- **The limits hold:** a snippet runs under at most the callback's
  instruction budget (the `instructions` parameter can only lower it) and
  the callback's memory budget. Hitting a limit is sticky until the call
  returns, so `pcall`, `xpcall` and coroutines inside the snippet cannot
  catch their way past it, and the session survives.

## Math: `vec3`, `quat`

```lua
local v = vec3(1, 2, 3)      -- also vec3() == (0,0,0), vec3(s) == (s,s,s)
v.x = 4                      -- fields x, y, z
local w = v * 2 + vec3(1) - v / 4   -- + - with vec3; * / with numbers (or vec3, per component)
-v, v == w, tostring(v)      -- "vec3(4, 2, 3)"
v:length()  v:length_squared()  v:normalized()  v:dot(w)  v:cross(w)
v:distance(w)  v:lerp(w, 0.5)  v:copy()

local q = quat()                         -- identity; quat(x, y, z, w)
quat.euler(vec3(pitch, yaw, roll))       -- degrees; yaw about Y, then pitch about X, then roll about Z
quat.angle_axis(degrees, vec3(0, 1, 0))
quat.look_rotation(forward, up?)         -- -Z looks along `forward`
q * q2, q * v                            -- compose, rotate a vector (also q:rotate(v))
q:to_euler()  q:inverse()  q:normalized()  q:slerp(q2, t)
q.x, q.y, q.z, q.w
```

Conventions: Y is up, distances are metres, angles are degrees. An entity's
forward is **-Z** (`e:forward()`), right is +X, up is +Y.

`vec3` / `quat` values are copies: changing `p` after `local p =
e:position()` does not move the entity — call `e:set_position(p)`.

## Entity

Entities are handles (`Entity`). `self.entity` is the script's own; others
come from `scene.find`, `scene.spawn`, trigger callbacks, `e:parent()` and
so on. Two handles to the same entity are `==`. A handle outlives its entity:
calls on a destroyed entity raise an error, except `valid()`.

### Identity and hierarchy

| Call | Returns / does |
|---|---|
| `e.id` | Integer id (the id remote tools / MCP use). |
| `e:valid()` | False once the entity is destroyed. |
| `e:name()`, `e:set_name(s)` | Name (may be empty). |
| `e:parent()` | Parent entity or `nil`. |
| `e:set_parent(p)` | Re-parent under `p` (`nil` = root), keeping the world pose. Refuses cycles. |
| `e:children()` | Array of child entities. |
| `e:destroy()` | Destroy `e` and its children at the end of the current phase (`on_destroy` runs first). The handle stays valid until then. |
| `e:script()` | The `self` table of `e`'s running script, or `nil` — call its functions to talk to other scripts: `scene.find("Game"):script():collect(1)`. |

### Transform

| Call | Notes |
|---|---|
| `e:position()`, `e:set_position(v)` | World position. Setting it also moves the entity's physics body / character controller (a teleport). |
| `e:local_position()`, `e:set_local_position(v)` | Relative to the parent. |
| `e:translate(v)` | Move by `v` in world space. |
| `e:rotation()`, `e:set_rotation(q)` | World rotation (`quat`). |
| `e:rotate(q)` | Apply `q` on top of the current world rotation. |
| `e:look_at(target, up?)` | Turn so forward (-Z) points at the world point `target`. |
| `e:scale()`, `e:set_scale(v or number)` | Local scale. Physics shapes keep the scale they were created with. |
| `e:forward()`, `e:right()`, `e:up()` | World axes (-Z, +X, +Y rotated). |

Children follow their parent immediately.

### Skeleton

| Call | Notes |
|---|---|
| `e:joint(name, space?)` | Pose of the skeleton joint `name` in the skinned meshes under `e` (a model root or one skinned mesh), as the animation system last posed it: `{position, rotation, scale}` (`vec3`, `quat`, `vec3`). `space` is `"world"` (default) or `"local"` (relative to the parent joint; a root joint relative to the model's frame). `nil` before the first animation tick; an error when no skin under `e` has that joint. The first skin with the name wins. |

```lua
local foot = hero:joint("LeftFoot")
if foot and foot.position.y > 0.05 then print("foot is off the ground") end
```

Remote tools read the same data with `animation.pose` (docs/remote-control.md).

### Components

Every component of the engine's codec can be read and written as a Lua
table: `transform`, `primitive`, `dynamic_mesh`, `instanced_mesh`, `scatter`, `scatter_masks`,
`scatter_brush`, `point_light`,
`dir_light`, `camera`, `collider`, `rigidbody`, `character`, `nav_agent`,
`behavior`, `patrol`, `script`, `terrain`, `net_replicated`, `ocean`, `buoyancy`, `decal`,
`audio_source`, `audio_listener`, `animator` (edit only; on an animated
model's root, it drives every skin and animated node of the model),
`morph_weights` (a mesh's blend-shape weights, one per morph target), `mesh`
and `model_node` (read only). Field names
and values are exactly those of the remote API / MCP component reference
(`scene.components`, docs/remote-control.md).

| Call | Notes |
|---|---|
| `e:get(name)` | The component as a table, or `nil` when the entity lacks it. Arrays of three numbers become `vec3` (positions, colours). |
| `e:set(name, fields)` | Add the component or merge `fields` into it. Unknown fields and bad values raise the codec's error and change nothing. `vec3` values are accepted wherever `[x, y, z]` is. |
| `e:has(name)` | True if the entity carries it. |
| `e:remove(name)` | Remove it (`transform` cannot be removed); returns whether it was there. |

```lua
e:set("point_light", { color = vec3(1, 0.6, 0.2), radius = 6, lumens = 800 })
e:set("primitive", { color = "#ff0000" })        -- recolour
local body = e:get("rigidbody")                   -- { motion = "dynamic", mass = 1.0 }
```

Prefer the direct calls (transform, physics below) every frame; `get`/`set`
go through JSON and suit occasional changes.

### Physics

Physics exists while playing. Bodies come from `collider` + `rigidbody`
(a collider without a rigidbody becomes a static body on Play); a sensor is a
collider with `sensor = true`.

| Call | Notes |
|---|---|
| `e:add_impulse(v)` | Push a **dynamic** body (N·s). Works right after `scene.spawn` too. |
| `e:set_velocity(v)` | Set a dynamic body's linear velocity (m/s). |
| `e:velocity()` | A dynamic body's or a character's velocity. |
| `e:move(dir)` | Character controller: walk direction (x/z, length ≤ 1, scaled by the character's `speed`). Hold it every frame; `vec3(0)` stops. |
| `e:jump(speed)` | Character: launch upwards at `speed` m/s if on the ground; returns whether it jumped. |
| `e:on_ground()` | Character: standing on something. |

### Navigation and audio

| Call | Notes |
|---|---|
| `e:set_nav_target(v)` | Send a `nav_agent` to the world point `v` (a navmesh is baked on Play when needed). |
| `e:stop_nav()` | Hold the agent where it stands. |
| `e:nav_arrived()` | The agent reached its target. |
| `e:play_sound()`, `e:stop_sound()` | Play / stop the entity's `audio_source` clip. |

### Animation state machines

An `anim_state_machine` component (A14.3, #336) on a model root switches its
`animator`'s clips in play mode when transitions over named parameters hold.
Scripts drive it through its parameters:

| Call | Notes |
|---|---|
| `e:anim_param(name)` | A parameter's value (an error names the declared ones when `name` is not). |
| `e:set_anim_param(name, value)` | Set a declared parameter: a number, or a boolean (1 / 0). Transitions read it this frame. |
| `e:anim_state()` | The state the machine is in, or `nil` before it starts. |
| `e:set_anim_state(name)` | Jump to a state (entered on the machine's next update). Jumping to the state already running restarts its clip from the start. |

A state starts its clip from the beginning when the clip changes or when the same state is entered again (a transition from a state to itself, or a jump to the running state). Two different states that share one clip (walk and jog as one clip at two speeds) hand the clip over where it is.

### The audio mix

`audio.mix()` returns the scene's bus mix, `{master = {volume, muted},
music = ..., sfx = ..., ui = ..., ambience = ...}`; `audio.set_bus(name,
{volume?, muted?})` changes one bus (volume is a linear gain, 0..4) and
returns its new settings. The mix is scene data: saved with the scene, and
reverted on Stop like everything else changed during play.

## `scene`

| Call | Returns / does |
|---|---|
| `scene.find(name)` | The first entity with that exact name, or `nil`. Cache it in `on_start`. |
| `scene.find_all(name)` | Array of every entity with that name. |
| `scene.with_component(name)` | Array of every entity carrying that component. |
| `scene.query(spec)` | Array of the entities matching a query: component sets, field predicates, `near` / `box` and `sort`, the language of the remote `scene.query` ([remote-control.md](remote-control.md#entity-queries-a142)). Up to 10 000 per call (`limit`, default 10 000; `offset` pages). A bad spec raises an error naming the parameter. |
| `scene.spawn(spec)` | Create an entity. `spec` keys: `name`, `parent` (Entity), and any component (`transform` is local to the parent). Fails without leaving anything behind when a component is wrong. |
| `scene.spawn_model(path, spec?)` | Instantiate a `.gltf` / `.glb` (path relative to the project root, e.g. `"assets/meshes/crate.glb"`); several root nodes are grouped under one entity. `spec` as for `spawn`. Returns the root, which carries the `animator` of an animated model (`root:get("animator").clips` lists its clips; `root:set("animator", {clip = "Run"})` switches every part of the model). |
| `scene.clone(e)` | Copy `e` and its children (a prefab-style duplicate), as a sibling. Physics bodies, sounds and scripts of the copy start fresh. |
| `scene.destroy(e)` | Same as `e:destroy()`. |
| `scene.count()` | Number of entities. |

```lua
local coin = scene.spawn({
    name = "Coin",
    transform = { position = vec3(3, 1, 0), scale = vec3(0.6, 0.08, 0.6) },
    primitive = { shape = "cylinder", color = "#ffc832", metallic = 1 },
    collider = { shape = "sphere", half_extents = vec3(1.5), sensor = true },
    rigidbody = { motion = "kinematic" },
    script = { path = "coin_collector/coin.lua", properties = { value = 5 } },
})
```

## `physics`

`physics.raycast(origin, direction, max_distance?, include_sensors?)` returns
the closest hit as `{ entity, point, normal, distance, sensor }` (`entity` is
`nil` for terrain and other unowned bodies) or `nil`. `max_distance`
defaults to 1000 m; sensors are skipped unless `include_sensors` is true.

## `terrain`

The terrain's edit stamps (G19.1, [`terrain-edits.md`](terrain-edits.md)),
world space, the same fields as the remote `terrain.edit.*` commands:

```lua
local plinth = terrain.edit.add({ shape = "polygon",
    points = { {10, 4}, {18, 4}, {18, 10}, {10, 10} }, radius = 1, falloff = 3,
    op = "flatten", height = 22.5 })
local path = terrain.edit.add({ shape = "capsule", points = { {0, 0}, {12, 3}, {25, 2} },
    radius = 1.2, op = "paint", channel = "grass", value = 0 })
terrain.edit.update(plinth, { height = 23 })
```

| Function | Returns |
|---|---|
| `terrain.edit.add(stamp, before?)` | the new stamp's id (inserted before stamp `before` when given) |
| `terrain.edit.update(id, fields)` | nothing; the other fields are kept |
| `terrain.edit.remove(id)` | `true` when a stamp was removed |
| `terrain.edit.list()` | the stamps in order, each with its `id` |
| `terrain.edit.clear()` | how many stamps were removed |

A bad field raises an error naming it (`shape: expected one of circle,
capsule, polygon`); without a terrain every call errors. Edits apply on the
next frame.

## `input`

Keyboard, mouse and the first gamepad, sampled once per frame, plus the
named **actions** of the project's action map (G5, [`input.md`](input.md)).
While an editor text field has focus, keys and key-bound actions read as
released.

| Call | Notes |
|---|---|
| `input.key(name)`, `input.key_pressed(name)`, `input.key_released(name)` | Held now; went down this frame; went up this frame. |
| `input.mouse_button(b)`, `input.mouse_pressed(b)`, `input.mouse_released(b)` | `b` = `"left"`, `"middle"`, `"right"`, `"x1"`, `"x2"`. |
| `input.mouse_position()` | `x, y` in window pixels. |
| `input.mouse_delta()` | `dx, dy` moved this frame. |
| `input.mouse_wheel()` | Wheel steps this frame. |
| `input.gamepad_connected()` | A gamepad is connected. |
| `input.gamepad_button(b)`, `input.gamepad_pressed(b)`, `input.gamepad_released(b)` | `south`/`a`, `east`/`b`, `west`/`x`, `north`/`y`, `back`, `guide`, `start`, `left_stick`, `right_stick`, `left_shoulder`, `right_shoulder`, `dpad_up`, `dpad_down`, `dpad_left`, `dpad_right`. |
| `input.gamepad_axis(a)` | `left_x`, `left_y`, `right_x`, `right_y` in [-1, 1] (y down positive), `left_trigger`, `right_trigger` in [0, 1]. |
| `input.axis(name)` (alias `input.value`) | The value of a button / axis1d **action** ([input actions](input.md)). The default map has `move_x` (A/D, ←/→, left stick), `move_y` (W/S, ↑/↓, left stick; forward positive), `look_x`, `look_y` (right stick; up positive), in [-1, 1]. |
| `input.vector(name)` | An axis2d action as `vec3(x, y, 0)` (y up / forward). |
| `input.move_vector()` | `vec3(move_x, 0, -move_y)` clamped to length 1: a world-space walk direction (forward = -Z) ready for `e:move`. |
| `input.action(name)`, `input.action_pressed(name)`, `input.action_released(name)` | An action is active / its trigger started / ended. Defaults: `jump` (Space, gamepad A), `fire` (Ctrl, left mouse, right trigger), `aim` (right mouse, left trigger), `interact` (E, gamepad X), `sprint` (Shift, left stick click), `pause` (P, Start); a project adds its own in `assets/input/actions.json`. In `on_fixed_update` each press is seen by exactly one fixed step. |
| `input.held_time(name)` | Seconds the action has been held (0 when released). |
| `input.push_context(name)`, `input.pop_context(name)` | Push / pop an input context (applies from the next frame); `pop_context` returns whether it was on the stack. |

Key names: `a`–`z`, `0`–`9`, `f1`–`f12`, `space`, `enter` (`return`),
`escape`, `tab`, `backspace`, `up`, `down`, `left`, `right`, `left_shift`,
`right_shift`, `left_ctrl`, `right_ctrl`, `left_alt`, `right_alt`, `insert`,
`delete`, `home`, `end`, `page_up`, `page_down`, `minus`, `equals`,
`left_bracket`, `right_bracket`, `backslash`, `semicolon`, `apostrophe`,
`grave`, `comma`, `period`, `slash`, `caps_lock`. Unknown names raise an
error listing what exists.

## Cameras: `camera`

| Call | Does |
|---|---|
| `camera.active()` | The scene's active camera, the one the game renders through (an `Entity`), or `nil`. |
| `camera.set_active(e)` | Makes `e`, which needs a `camera` component, the active camera, and every other camera inactive. The Inspector's *Active* box and remote `camera.active.set` do the same. |

A third-person camera is a `follow_rig` component on a camera entity
([`follow-rig.md`](follow-rig.md)). The engine follows the target with
springs, look-ahead and wall collision. A script on that camera entity
changes the rig in two ways:

- **Targets** (smoothed by the springs): `self.entity:set("follow_rig",
  {distance = 3, shoulder_offset = -0.5})` and `self.entity:get("follow_rig")`
  reach every field. Do this on events, such as a button press, not every
  frame.
- **The frame's pose**: `on_camera(self, dt, pose)` runs each rendered frame
  between the rig's springs and its collision. It edits `pose` in place and
  returns nothing. `pose` has `pivot` (vec3, world), `yaw`, `pitch`
  (degrees), `distance`, `shoulder` and `look_height` (metres). The edits
  shape only this frame's camera and never feed back into the springs.
  Collision runs afterwards, from the target outward (target → pivot →
  shoulder → camera), so the camera stays on the target's side of every
  wall whatever the hook asks for, the pivot included. The engine passes the same `pose` object every frame and
  allocates nothing for the call; reading `pose.pivot` creates a vec3. Input
  reads in `on_camera` see the frame's last `on_update` sample. `dt` is
  real time, so the hook runs, with `dt` > 0, even while the game is paused.

A third-person player camera with a shoulder swap and an aim zoom. The
scene puts `camera`, `follow_rig` (target `"Player"`) and this script on
one entity:

```lua
local Cam = {
    properties = { shoulder = 0.5, aim_distance = 2.0, aim_shoulder = 0.8 },
}

function Cam:on_start()
    self.side = 1
    self.aim = 0 -- 0..1, eased so aiming glides in and out
    camera.set_active(self.entity)
end

function Cam:on_update(dt)
    if input.action_pressed("swap_shoulder") then -- a button in the project's action map
        self.side = -self.side
        -- A target: the rig's shoulder spring glides it across.
        self.entity:set("follow_rig", { shoulder_offset = self.side * self.shoulder })
    end
end

function Cam:on_camera(dt, pose)
    -- Aim zoom: blend the solved pose toward a close over-the-shoulder view.
    local want = input.action("aim") and 1 or 0
    self.aim = self.aim + (want - self.aim) * (1 - math.exp(-12 * dt))
    pose.distance = pose.distance + (self.aim_distance - pose.distance) * self.aim
    pose.shoulder = pose.shoulder + (self.side * self.aim_shoulder - pose.shoulder) * self.aim
end

return Cam
```

## `spline`

Queries on an entity's spline (G18, [`splines.md`](splines.md)) in world
space. Edit the spline itself through the codec: `e:set("spline", {...})`.

| Call | Notes |
|---|---|
| `spline.length(e)` | Length in metres. |
| `spline.at(e, distance)` | `{ position, tangent, up, right, width, height, tags, distance }` at that distance from the start (up-locked frame). |
| `spline.sample(e, spacing, opts?)` | An array of samples every `spacing` metres (at most 4096); `opts`: `phase`, `fit_to_ends`, `frames` (`"up_locked"` or `"rotation_minimising"`: adds `up` / `right`). A spline that follows the ground is draped through its cached samples. |
| `spline.closest(e, point, xz?)` | `{ position, distance, gap, param }`, or `nil` on an empty spline. |
| `spline.fit(points, opts?)` | Fits a stroke (`vec3`s, or `{ position = vec3, straight = true }` for a straight segment) into a `spline` component table for `e:set("spline", t)`; `opts`: `fit_tolerance`, `jitter_tolerance`, `sample_spacing`, `corner_cos`, `close_radius`, `min_length`, `width`, `output` (`"catmull_rom"` or `"cubic_bezier"`). |

```lua
-- Lamps every 6 m along the path this entity carries.
for _, s in ipairs(spline.sample(self.entity, 6, { fit_to_ends = true })) do
    local lamp = scene.spawn({ name = "lamp", point_light = { radius = 8 } })
    lamp:set_position(s.position + s.right * (s.width * 0.5 + 0.3) + vec3(0, 2.5, 0))
end
```

## `scatter`

Paint scatter-brush layers (R9.5, [`scatter.md`](scatter.md)). The
`scatter`, `scatter_masks` and `scatter_brush` components are edited through
the codec like any other (`e:set("scatter", { area = "curve", curve = {...} })`).

| Call | Notes |
|---|---|
| `scatter.stroke(e, centre, opts?)` | Appends a stroke to `e`'s `scatter_brush` (added when missing); `centre` is a world `vec3` (its y is ignored). `opts`: `op` (`"add"` or `"erase"`), `radius`, `density`, `strength`, `seed` (default: derived from the strokes so far). Returns the seed. Placements regenerate next frame. |
| `scatter.undo(e, count?)` | Removes the last `count` (1) strokes; returns how many. The layer regenerates exactly as before them. |
| `scatter.info(e)` | `{ instances, strokes, generation, warning? }`, or `nil` without a scatter or brush. |

```lua
-- A ring of flower clumps around this entity, then thin the middle one.
local p = self.entity:position()
for i = 0, 7 do
    local a = i * math.pi / 4
    scatter.stroke(self.entity, p + vec3(math.cos(a) * 6, 0, math.sin(a) * 6), { radius = 1.5, density = 2 })
end
scatter.stroke(self.entity, p, { op = "erase", radius = 3, strength = 0.5 })
```

## `time`, `log`, `print`

| Call | Returns |
|---|---|
| `time.delta()` | This frame's simulation step (the `dt` of `on_update`). |
| `time.elapsed()` | Simulated seconds since Play started. |
| `time.frame()` | Simulated frames since Play started. |
| `time.fixed_delta()` | The fixed step of `on_fixed_update` (1/60). |
| `time.clock()` | The scene's world clock and sky as a table: `datetime`, `latitude_deg`, `longitude_deg`, `time_scale`, `enabled`, …, `sun` / `moon` (`azimuth_deg` compass bearing, `elevation_deg`, `direction` vec3, `illuminated_fraction`, `phase`, sunrise / sunset / moonrise / moonset times). The same fields as the remote `time.get` ([`remote-control.md`](remote-control.md#world-clock-roadmap-r221)); `in_scene` is false while the scene has no clock. |
| `time.set_clock{...}` | Change the clock (creating it if needed): any of `datetime`, `local_time` (`"hh:mm"`), `utc_offset_h`, `latitude_deg`, `longitude_deg`, `north_offset_deg`, `time_scale`, `fixed_day`, `enabled`, `drive_sun`, `sun_intensity`. Unknown or out-of-range fields raise an error; nothing changes then. Returns `time.clock()`. |
| `season.get()` | The scene's season as a table: `mode`, `year_phase` (0 = local spring equinox), `season`, `weights`, `day_length_h`, `climate`, `weather`, … The same fields as the remote `season.get` ([`remote-control.md`](remote-control.md#seasons-roadmap-r251)); `in_scene` is false while the scene has no season. |
| `season.set{...}` | Change the season (creating it if needed): any `season.set` field, e.g. `{mode = "manual", season = "autumn"}` or `{weather_preset = "storm"}`. Unknown or out-of-range fields raise an error; nothing changes then. Returns `season.get()`. |
| `time.skip(hours)` | Move the clock by `hours` (negative goes back, at most ten years). Raises an error without a clock. Returns `time.clock()`. |
| `print(...)` | Log at level `info`, category `script`, prefixed with the script path. |
| `log.debug(...)`, `log.info(...)`, `log.warn(...)`, `log.error(...)` | Log at that level. |

Arguments are converted with `tostring` and separated by tabs, as Lua's
`print` does. Read the log with quat-mcp's `debug_log` (`category:
"script"`).

## `weather`

The scene's weather (R13.1, R13.2): the same surface as the remote
`weather.*` methods ([`remote-control.md`](remote-control.md#weather-roadmap-r131-r132)).

| Call | Returns |
|---|---|
| `weather.get()` | `{present, entity, weather = {wind_speed, precipitation, precipitation_type, lightning, wetness, ...}, transition = {duration_s, elapsed_s, target}?}`. |
| `weather.set(fields[, seconds])` | Merge weather fields (creating the weather if needed); with `seconds`, ease the named fields there over that much simulated time (the roadmap's `set_weather`). Bad fields raise an error and change nothing. Returns `weather.get()`. |
| `weather.strike([options])` | A lightning strike on the next frame: `{seed = n, bearing = {x, z}, distance_m = d}`, all optional. `seed` is a whole number; the same seed repeats a bolt, and without one each strike differs. |

```lua
-- A storm rolls in over a minute when the player reaches the gate.
weather.set({ precipitation = 0.95, cloud_cover = 1, wind_speed = 16, lightning = 0.7 }, 60)
```

## `sim`, `units`

The deterministic simulation (G21.0), in scenes with a `sim_world`
component during play: the same surface as the remote `sim.*` and `units.*`
methods ([`remote-control.md`](remote-control.md#simulation-roadmap-g210)).
Scripts read the simulation and change it only through commands
(`units.spawn` submits one, applied at the next tick), so a script's floats,
timing and randomness never reach the simulation's state. Positions are
`{x, z}` pairs on the ground plane.

| Call | Returns |
|---|---|
| `sim.status()` | `{running, tick, tick_hz, speed, paused, units, pending, hash, seed, recording, replay}`; `{running = false}` without a simulation. |
| `sim.tick()` | The current tick. |
| `sim.step([ticks])` | Runs the ticks now (1..1000); `{tick, hash}`. |
| `sim.pause(paused)` / `sim.speed(factor)` | Pause or resume the ticks; set the game speed (1/16..16). |
| `sim.hash([{tick = n} or {range = {a, b}}])` | `{hashes = {{tick, hash}, ...}, oldest_tick, tick}`. |
| `sim.record{op = "start"}` / `sim.record{op = "stop", path = "..."}` | Record a replay; stop writes it under the project. |
| `sim.replay{path = "...", until_tick?, verify?, mode?}` | Replay a file (`mode = "run"` reports `ok` and `first_mismatch_tick`). |
| `units.spawn{def, team?, player?, positions or grid, facing_deg?, radius?}` | `{tick, sequence, count}`. |
| `units.query([filters])` | `{tick, total, units = {{sim_id, id, def, team, player, pos, vel, facing_deg, radius}, ...}, next_after}`. |

```lua
-- An AI opponent's thinking step: count the enemy near the base.
local q = units.query({ team = 0, region = { circle = { center = { 0, 0 }, radius = 50 } } })
if q.total > 10 then
    units.spawn({ def = "defender", team = 1, player = 1, positions = { { 5, 5 }, { 7, 5 } } })
end
```

## `rts` (G21.0b)

The RTS map bake, through the same surface as the remote `rts.map.*` methods
([`remote-control.md`](remote-control.md#rts-map-bake-roadmap-g210b): the
sim reads the baked `*.rtsmap`, never the terrain).

| Call | Result |
|---|---|
| `rts.map.bake{path, origin?, size?, navmesh?, radii_cm?, max_slope_cm_per_m?, async?}` | `{path, width, height, origin, sectors, portals, links, bytes, hash, source_hash, navmesh}`; writes the project-relative `.rtsmap`. |
| `rts.map.status{path, async?}` | The same plus `stale` (and `stale_reason`). |
| `rts.map.job{id?, cancel?}` | An async job's `{state, progress, result?, error?}` (`async = true` returns `{job}` at once); no `id` lists the jobs. |

```lua
local status = rts.map.status({ path = "maps/skirmish.rtsmap" })
if status.stale then rts.map.bake({ path = "maps/skirmish.rtsmap" }) end
```

## `prefabs` (E3.1)

Prefab documents, through the same surface as the remote `prefab.read` and
`prefab.create_variant` ([`remote-control.md`](remote-control.md), design in
[`design/prefabs.md`](design/prefabs.md)). Failures raise a Lua error.

| Call | Returns |
|---|---|
| `prefabs.read{prefab = "assets/units/rifleman.prefab.json", resolved = false}` | `{guid, path, variant, document, base?, chain = {{guid, path}, ...}, diagnostics?, resolved?}`; `prefab` is a path, `"guid:<hex>"` or `{guid, path}`; `resolved = true` adds the flattened `resolved.nodes`. |
| `prefabs.create_variant{base, path, overrides = {...}}` | `{guid, path, base}`: writes a variant prefab and its `.meta`; nothing is written for a patch that does not apply. Writes project files, so it fails in a packaged player (the project is read-only there). |

## `assets` (E2.1)

Asset identity, through the same surface as the remote `asset.info`, `asset.mint`
and `asset.resolve` methods ([`remote-control.md`](remote-control.md), design in
[`design/asset-db.md`](design/asset-db.md)): every asset file has a `.meta` sidecar
with a GUID that survives rename and move. Failures raise a Lua error.

| Call | Returns |
|---|---|
| `assets.info{path}` or `assets.info{guid}` | `{guid, path, kind, managed, import, folder?, warnings?}`; a file without a `.meta` is `{managed = false, path, kind}` (`guid` is nil). |
| `assets.mint{path}` | `{guid, path, kind, created}`; writes the `.meta` (idempotent). |
| `assets.move{from, to}` | `{moved = {{guid, from, to}, ...}, moved_total}`: moves or renames a file or folder with its `.meta`; nothing is overwritten. |
| `assets.duplicate{from, to}` | `{created = {{guid, from, to}, ...}}`: a copy with fresh GUIDs. |
| `assets.delete{path, force = false}` | `{deleted = true, ...}`, or `{deleted = false, referenced_by = {scenes, scripts}}` while something references it; `force = true` deletes anyway. |
| `assets.set_import{path, import = {...}, recook = false}` | `{guid, path, kind, import, changed, settings, cook?, stale, job?}`: replaces the asset's import settings (`{}` restores the defaults; unknown keys are errors naming the known ones). `recook = true` re-cooks a model as a background job. |
| `assets.cook_job{id, cancel = false}` | The re-cook job's `{id, path, state, error?, output?}` (`state` is `"running"`, `"done"`, `"failed"` or `"cancelled"`); no `id` lists `{jobs}`. |
| `assets.references{path}` or `{guid}` | `{guid?, path, scenes = {{scene, sites = {...}}, ...}, scripts = {...}, truncated?}`: the scene fields and scripts that name the asset. |
| `assets.migrate{dry_run = true}` | `{dry_run, changed, minted, minted_total, scenes, scenes_total, warnings}`: gives every asset a `.meta` and rewrites scene files to format 3; `dry_run = false` writes. Idempotent. |
| `assets.resolve{refs = {"assets/a.png", "guid:<hex>", {guid = "...", path = "..."}}}` | `{resolved = {{guid, path, state, managed, kind}, ...}}`; `state` is `"ok"`, `"stale_hint"` (found, the path hint is out of date) or `"missing"`. |

## `ocean`

The scene's FFT ocean (R16.1): the same surface as the remote `ocean.*`
methods ([`remote-control.md`](remote-control.md#ocean-roadmap-r161)).
Bodies with a `buoyancy` component float on it: their collider's hull is
clipped at the waves every physics tick (R16.2).

| Call | Returns |
|---|---|
| `ocean.get()` | The ocean's fields plus `in_scene`, `sea_level`, `time_s`, `effective_wind_speed`, `significant_height_m`, `peak_period_s`. |
| `ocean.set{...}` | Merge ocean fields (creating the ocean if needed), e.g. `{wind_from_weather = false, wind_speed = 15, sea_level = -1}`. Bad fields raise an error and change nothing. Returns `ocean.get()`. |
| `ocean.height(x, z)` | The water surface's world y there, from the CPU wave model buoyancy uses. |
| `ocean.velocity(x, z)` | The water's orbital velocity there, a vec3 in m/s (R16.3): what wave-relative buoyancy drags through. |
| `ocean.buoyancy(entity)` | What the water did to the entity's `buoyancy` body at the last physics tick (R16.2): `simulated`, `submerged_fraction`, `submerged_volume_m3`, `wetted_area_m2`, `centre_of_buoyancy`, `force`, `torque`, `hydrostatic_force`, `drag_force`, `slamming_force`, `water_velocity`, `added_mass_kg`, `hull`. Raises an error without a `buoyancy` component. |

```lua
-- Keep a buoy on the water.
function on_update(self, dt)
    local p = self:position()
    self:set_position(vec3(p.x, ocean.height(p.x, p.z), p.z))
end
```

## `decals`

Deferred decals (R24.1): the same surface as the remote `decal.*` methods
([`remote-control.md`](remote-control.md#decals-roadmap-r241)), which lists
the placement and decal fields. Texture paths are not checked here. A decal
whose texture is missing is not drawn, and the log names the file.

| Call | Returns |
|---|---|
| `decals.place{...}` | A new decal entity: `position` (centre on the surface), `normal`, `size` (`{w, h}` m or one number), `depth`, `rotation_deg`, `name`, plus any decal field (`albedo`, `normal_map`, `orm`, `color`, `opacity`, `roughness`, `metallic`, `emissive_nits` (cd/m²; the `emissive` channel makes the decal glow), `channels`, `angle_fade`, `sort_order`, ...). Bad fields raise an error and create nothing. |
| `decals.edit(e, {...})` | Changes placement or decal fields of decal `e` (all or nothing); returns its report. |
| `decals.get(e)` | `{name, position, normal, size, depth, rotation_deg, decal = {fields}, entity}`; `position` and `normal` are `vec3`. |
| `decals.query{at = {x, y, z}}` / `{near = ..., radius = m}` / `{}` | Reports of the matching decals in draw order. |
| `decals.remove(e)` | Removes the decal component (the entity stays; destroy it with `e:destroy()`). |

```lua
-- Leave a scorch mark where a projectile landed (point and normal from a raycast).
local function scorch(point, normal)
    decals.place{position = point, normal = normal, size = 1.2, rotation_deg = math.random(0, 359),
                 albedo = "assets/decals/scorch.png", channels = {"albedo", "roughness"},
                 roughness = 0.9, fade_distance = 60}
end
```

## `geometry`

Runtime procedural geometry (ROADMAP R23.2): the same calls and tables as
the remote `geometry.*` / `mesh.dynamic.*` methods
([`remote-control.md`](remote-control.md#runtime-geometry-roadmap-r232)),
with generator specs as in [`geometry.md`](geometry.md#generator-specs).

| Call | Returns |
|---|---|
| `geometry.generate{spec = {...}, id = "name"}` | Runs a generator (`roof`, `sweep`, `extrude`, `stone`) and stores the mesh under `id` (info table); without `id` it only measures the result. |
| `geometry.polygon{op = "offset", subject = {...}, delta = -0.5}` | 2D polygon operations: `{polygons, area}`. |
| `geometry.set_mesh{id, positions, indices, normals?, uvs?}` | Stores raw triangles. |
| `geometry.update_vertices{id, first, positions, normals?, crease_angle?}` | Region update of a stored mesh (normals recomputed around the moved vertices when omitted). |
| `geometry.mesh_info{id = "name"}` / `geometry.remove_mesh{id = "name"}` | Info / removal. |

Show a stored mesh by giving an entity a `dynamic_mesh` component naming the
id (`e:set("dynamic_mesh", {mesh = "name"})`). Errors raise a Lua error
naming the field.

## Properties

A script declares tunable values in its `properties` table (numbers,
booleans, strings and `vec3`s). Each entity's `script` component can
override them:

```json
"script": { "path": "coin_collector/coin.lua", "properties": { "value": 5 } }
```

The editor's inspector shows the declared properties with their defaults
and edits the overrides; `scene.update` merges `properties` per name (`null`
removes an override). Values arrive on `self` before `on_start`; an edit
while playing updates `self` on the next frame. Top-level script code runs
when the inspector describes the file, so keep it free of scene access (do
that in `on_start`).

## Hot reload

Saving a script (or `script.update` over the remote API) recompiles it while
the game runs: every instance gets `on_destroy`, a fresh `self` and
`on_start` again. A compile or load error keeps the previous version running
and shows the error (with its line) in the log and the script's status.
Editing a module loaded with `require` reloads the scripts that use it.
Editor builds watch `assets/scripts/` automatically
(`QUAT_SCRIPT_HOT_RELOAD=0` turns it off, `=1` turns it on in the non-editor
game).

## The Coin Collector demo

`assets/scenes/coin_collector.json` with `assets/scripts/coin_collector/`:
a capsule player (WASD / arrows / left stick, Space / A to jump) collects a
ring of spinning coins; the score and a win message go to the log.

```sh
QUAT_SCENE=assets/scenes/coin_collector.json QUAT_PLAY=1 ./build/release/game
```

The camera is the engine's follow rig (`follow_rig` on the Camera entity,
[`follow-rig.md`](follow-rig.md)): right stick or right-drag to orbit, the
wheel to zoom, Tab or a right stick click to swap shoulders.
`follow_camera.lua` adds the game's behaviour on top: it swaps the shoulder,
and in `on_camera` it leans the camera back as the player runs.

In the editor, *File → Load* the scene, press *Play* and tick *Game camera*
to look through the follow camera. Over MCP: `scene_load`,
`camera_active_set {"entity": "Camera", "view": true}`, `sim_play`, then
`screenshot` to see what the player sees, and `debug_log` with
`category: "script"`.
