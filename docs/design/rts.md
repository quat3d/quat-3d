# RTS building blocks (G21) — design

Status: **design, for the owner's review** (2026-12-01). Scope of record:
ROADMAP **G21** (G21.1–G21.6) and its MCP half **A14.4** (#337); proposal
#325. Nothing here is built yet. Where this doc and the ROADMAP disagree, the
ROADMAP wins until the owner accepts a change, and the change is listed under
[Open questions](#18-open-questions-for-the-owner).

## 1. Goal

The owner's direction: RTS is "the engine's edge", together with a
comprehensive MCP for debugging and editing. The sample RTS skirmish (G21.5) is
v0.6.0's shipped game. Heavy work belongs on the GPU. CLAUDE.md's "GPU compute
first" applies: keep a CPU reference wherever determinism matters, and test the
GPU path against it.

G21 makes the engine able to run a modern, realistic-looking RTS with
**thousands of units**, deterministic enough for **lockstep multiplayer and
replays**, and fully drivable and debuggable from **Lua and MCP**. The engine
ships generic blocks: a fixed-tick simulation, orders, selection, movement,
fog of war, crowd rendering and lockstep. The game supplies the rules:
factions, economy, combat numbers and AI.

**Non-goals for G21:**
- RTS-specific UI widgets. They are G6.1, and G21.5 consumes them.
- Save/load. It is G11; the sim's state is designed to be serialisable,
  see §9.4.
- Rollback netcode.
- Dedicated servers.
- Cross-play against other engine versions.

### 1.1 Targets

| | v0.6.0 skirmish (G21.5) | Engine target (G21.2c/G21.4b benchmark) | Source |
|---|---|---|---|
| Units alive | 2 000 (4 players × 500) | 10 000 at 60 fps; 50 000 "crowd" stress scene with GPU avoidance | owner: "thousands" |
| Map | 1 × 1 km playable (one 2 km terrain tile's centre), vista beyond | up to 4 × 4 km | §6.1 |
| Sim tick | 20 Hz | 20 Hz | §4.1 |
| Frame rate | 60 fps at 1440p on RTX 3070; 60 fps at 1080p (upscaled) on M1/M2 | same | owner's hardware |
| Lockstep | — (G21.6, later) | 2–8 players, 100–250 ms command latency | §9 |

Frame budgets per system are in [§14](#14-budgets). They come from benchmarks
run for this doc (§14.1) and from published hardware specs. Each GPU number is
marked as an estimate until its PR measures it.

## 2. What exists today

Survey of master `57fdde43`. Each block builds on these pieces.

| Area | What exists | Gap for an RTS |
|---|---|---|
| Navigation | One single-tile Recast/Detour navmesh (`include/engine/nav/navmesh.hpp`, grid capped at 1024² voxels). `NavAgent` plus `nav_agent_system`: synchronous `plan_path` per agent, no budget. Hashed-grid separation (`src/scene/nav_separation.cpp`) that is bit-identical to an all-pairs reference. | No crowd, no tile cache, no shared goals; float and variable-dt. Hundreds of agents at most. |
| Determinism | `engine::geometry::det` (`src/geometry/det_math.hpp`): fdlibm-style double trig built with `-ffp-contract=off`. Golden mesh hashes and ocean hashes are checked on Linux, MSVC and macOS arm64 (`tests/water/ocean_golden_test.cpp`). | No fixed-point type, no fixed sim tick, no world state hash. |
| Time | `SimClock` uses a variable dt, sliced for physics (`src/core/sim_clock.cpp`). Lua `on_fixed_update` runs at 60 Hz. | No fixed tick with render interpolation. |
| Behaviour trees (G2) | JSON trees with C++ leaves (`src/scene/behavior.cpp`). Each tree ticks every physics slice and is re-parsed per entity. | Fine for a few commander-level trees; too heavy per unit. |
| Instancing and culling | 112-byte `InstanceData`. Per-view GPU cull with compacted lists, indirect draws, 4 LODs with a dithered crossfade (R9.4.1/2). CPU reference plus GPU tests. | Skinned meshes are never instanced or culled; no occlusion culling (R9.4.3). |
| Skinning and animation | One compute dispatch per skinned entity (`skinning_pass.cpp`), recorded outside the render graph, with its own buffers. ACL-compressed clips, inertialization, `AnimStateMachine` (not wired to a component). | Cost scales per entity; no animation LOD, no sharing. |
| Render graph | `RenderGraph` with compute passes, reads/writes and barriers; `detail::ComputeKernel` with reflected bindings. | — |
| Remote and MCP | 132 tools in 24 groups. `scene.duplicate`, a non-atomic `scene.batch` (4096 commands), `editor.select` (one entity), `debug.nav_path` (query only), `sim.play` / `sim.stop`. | No bulk spawn, no game-side selection, no debug-draw API (#277), no replay. |
| Lua | sol2 + Lua 5.4, per-entity callbacks, 5 M instruction budget per call. `entity:get` encodes every component. | Per-unit Lua does not scale to thousands. |
| Net | GameNetworkingSockets (UDP, reliable and unreliable). 20 Hz server-authoritative Transform snapshots; prediction for one character. | No lockstep, no command stream. |
| Picking and camera | Editor ray-vs-AABB pick. G15.1 strategy rig with `rig_pointer_ray`, edge pan, zoom to cursor. | No marquee select, no ID buffer, no `render.pick` (#333). |
| Terrain | 2 km tiles at 1025², GPU synthesis with CPU readback; bilinear `Heightmap::sample`. | GPU-synthesised heights are not bit-identical across vendors (§4.5). |
| Game modules (G17.1) | Components with field tables (codec, schema, Lua, inspector), systems by phase, schema-validated methods, Lua modules. | No fixed-tick phase. |

Three conclusions shape the design:

1. **The sim is new code next to `WorldRuntime`, not an extension of
   `nav_agent_system`.** Variable dt, floats, per-agent planning and Jolt
   characters cannot become lockstep-deterministic.
2. **Per-entity costs must go.** Per-entity skinning dispatches, per-entity
   path plans, per-entity Lua and per-entity BT parsing are each fine at 50
   units and fatal at 5 000.
3. **Much of the GPU side already exists.** GPU culling, LOD, compute
   kernels with CPU references and the render graph are in place. G21's new
   GPU work is mostly new *kernels* on that machinery.

## 3. Architecture overview

```
                 ┌─────────── commands (orders, build, ...) ─────────────┐
 player input ─► │  CommandQueue  (tick-stamped; lockstep exchanges it)  │ ◄─ AI (Lua/BT), MCP, replay
                 └──────────────────────────┬─────────────────────────────┘
                                            ▼  every 50 ms (20 Hz)
 ┌──────────────────────── RTS SIM (deterministic, fixed-point) ───────────────────────────┐
 │ apply_commands → orders → targeting → movement (flow field ▸ steering ▸ avoidance ▸     │
 │ integrate) → visibility (fog) → game systems (combat, economy: game module) → hash      │
 │ data-parallel stages: CPU reference or GPU integer kernel, bit-identical (§4.4)         │
 └──────────────┬───────────────────────────────────────────────────────────────┬─────────┘
                │ SimState(t-1), SimState(t)                                    │ state hash, command log
                ▼  every frame (60–144 Hz)                                      ▼
 ┌──────────── PRESENTATION (float, free to differ per machine) ────────────┐   replay / desync dump
 │ interpolate α = (now - t-1)/50 ms → Transform; anim state → pose buckets │
 │ GPU: instance cull ▸ pose-instanced skinning ▸ GBuffer ▸ fog-of-war      │
 │ masking ▸ selection rings ▸ minimap ▸ debug overlays (flow, fog, ORCA)   │
 └──────────────────────────────────────────────────────────────────────────┘
```

The sim owns **sim components** (fixed-point, `Sim*`). Presentation owns
`Transform`, `InstancedMesh` rows, animation and VFX. The sim never reads
presentation state, so a machine can render, cull or animate however it likes
without desyncing.

## 4. Simulation model and determinism

### 4.1 Fixed tick, rendered with interpolation

**Decision D1: a 20 Hz fixed sim tick (50 ms), decoupled from rendering.
Presentation interpolates between the last two sim states.**

- RTS games tick slowly. StarCraft II runs 16 game loops per game second,
  22.4 per real second at "Faster" (s2client-proto documentation). Age of
  Empires used fixed simulation turns too (Bettner & Terrano, GDC 2001).
- A slow tick makes per-tick work (avoidance, fog, combat) 3× cheaper than
  ticking at 60 Hz. It also leaves room for a GPU round trip inside a tick
  (§4.4).
- 20 Hz divides 60 Hz evenly, so every third frame is a tick frame. At
  other refresh rates, interpolation hides the uneven cadence.
- The accumulator follows Fiedler's *Fix Your Timestep!*, which is already
  in the reading list.
  - `RtsSim::advance(real_dt)` runs 0..N ticks, at most 4 per frame. A
    longer hitch slows the game rather than spiralling.
  - It exposes `alpha = accumulator / tick_dt` for interpolation.
  - Game speed (0.5×–2×) scales the accumulator, not the tick length, so a
    game runs the same ticks whatever its speed.
- **Interpolation.** Each sim-driven entity keeps `SimPose{prev, curr}`.
  - Each frame it computes `Transform = lerp(prev, curr, alpha)`, using slerp
    for facing, from the fixed-point values converted to float.
  - Visual smoothing, such as a turn-rate limit on the mesh or root-motion
    feet, is presentation-only.
  - TAA motion vectors come from the interpolated transforms of consecutive
    frames, as today (`InstanceMotion`).
- **Order latency in single player** is at most one tick (50 ms) plus a
  frame. Instant feedback hides it: the click marker, the voice line and
  the selection ring flash are presentation and fire on input.
- The sim runs in `WorldRuntime` as a new module phase, `Phase::sim_tick`.
  - It sits after `input` and before the physics slices, which still run
    for presentation-only physics such as debris and ragdolls.
  - Game modules register sim systems with `SystemDesc{phase = sim_tick,
    after = ...}`.
  - The sim runs on the main thread, with data-parallel stages fanned out to
    the thread pool (§4.4). Running it ahead on a worker thread is possible
    later, because presentation only reads the immutable `prev/curr`, but it
    is not needed at the target counts (§14).

### 4.2 What is deterministic

| Deterministic (sim, hashed) | Presentation only (float, per machine) |
|---|---|
| Unit identity (`SimId`), team, unit definition | Transform, interpolation, mesh LOD, culling |
| Position, velocity, facing, size class | Animation clip, phase, blend, pose bucket, IK |
| Order queues, current order state, formation slots | Selection, control groups, hover, UI (local player state) |
| Flow-field contents, the movement grid and its dynamic blockers | Debug overlays, minimap image, fog *rendering* (smoothing, fade) |
| Visibility grid per team (fog *logic*), explored bits | Projectile and impact VFX, decals, sounds |
| Health, cooldowns, targets, projectiles (ballistic, integer) | Ragdolls and debris (Jolt), camera |
| Resources, production queues, tech (game module) | Weather, time of day (unless the game makes them rules) |
| The sim RNG state | Lua AI thinking (it acts through commands, §10.3) |

Rule: **a presentation value never flows back into the sim.** The one path
from the player to the sim is a command. A test enforces it: run the sim
headless, then again with full rendering and random frame times, and compare
the hashes (§17).

### 4.3 Number format: fixed point

**Decision D2: the sim uses integer fixed point, not floats.**

- **Positions and velocities** are `Fix32`: Q16.16 in `int32`. That spans
  ±32 km at a resolution of 15 µm, ample for a 4 km map.
- **Products and accumulations** use `int64`.
- **Angles** are 16-bit binary angles (65 536 per turn).
  `sin`/`cos` come from a 1 024-entry quarter-wave table with linear
  interpolation in integers, and `atan2` from an integer CORDIC.
- **Square root** is an integer `isqrt` (bit-by-bit, or Newton with a fixed
  iteration count). Division is one helper that divides magnitudes as unsigned
  integers and applies the sign (round toward zero). It never relies on a
  target's signed-division rules for negative operands.
- **Health and resources** are plain integers.

Why not floats with care, the way `det_math` does it?

- `det_math` gets bit-identical doubles across MSVC, clang and gcc by
  avoiding libm and FMA contraction. It works, and the golden tests prove
  it on three OSes. But it only covers **CPU** code compiled with the right
  flags.
- **GPU floats are not bit-reproducible across vendors.**
  - Vulkan allows relaxed precision for division, `sqrt` and transcendentals.
  - Drivers may fuse multiply-adds.
  - MoltenVK and Metal add a further compiler.
  - So a float sim forces the CPU-only option of §4.4, and the "heavy work
    on the GPU" direction would never reach the sim.
- **Integer arithmetic is exact everywhere.**
  - SPIR-V integer add, multiply, shifts and unsigned division are defined
    bit-exactly.
  - `int64` (`shaderInt64`) is supported on NVIDIA, AMD and Intel desktop
    GPUs. MSL's `long` gives the same on Apple GPUs.
  - Fixed point is the standard lockstep answer for exactly this reason
    (Fiedler, *Floating Point Determinism*, 2010).
- **The cost is ergonomics.** Every sim formula needs care with overflow and
  rounding.
  - Mitigation: a small `engine/sim/fixed.hpp` with `Fix32`, `FixVec2`,
    `Angle16`, overflow-checked operations in debug builds, and an exhaustive
    test suite.
  - Only engine sim code and game sim systems use it. Presentation converts
    once per frame.

`det_math` stays the tool for deterministic *geometry* (meshes, ocean). G21
adds a separate fixed-point module and does not stretch `det_math`.

### 4.4 GPU work inside a lockstep sim

The brief asks for one of three options:

- GPU for presentation and acceleration, with the CPU authoritative;
- the CPU reference authoritative;
- a proof of bitwise determinism.

**Decision D3 combines them.** Each data-parallel sim stage is an **integer
kernel with an order-independent result**. That makes its GPU and CPU
implementations **bit-identical by construction**, and tests check it. The
**CPU implementation is the specification and the authority**: it runs
headless, in CI, in replays and on any machine without the GPU feature. The
GPU implementation is an **accelerator** that any peer may choose
independently, because it cannot change the result.

Each stage has a property that guarantees one result regardless of execution
order:

| Stage | Why the result is unique | GPU form |
|---|---|---|
| Flow-field integration (§6.3) | Shortest-path distances with integer edge weights are unique. Dijkstra (CPU) and Bellman-Ford relaxation to a fixed point (GPU) give the same numbers. Directions break ties by a fixed neighbour order. | Per-sector relaxation in shared memory, iterated across sectors until nothing changes |
| Visibility (§7.2) | A cell is visible if *any* unit sees it: a bitwise OR, which is commutative. Line of sight is an integer Bresenham walk over an integer height grid. | One thread per (unit, ring cell), `atomicOr` into the team's bit-plane |
| Avoidance, ORCA (§6.5) | Each agent's new velocity depends only on the previous tick's state (a Jacobi update; nobody reads a value written this tick). Neighbour choice is "k nearest, ties by `SimId`". Everything is integer. | One thread per agent |
| Target acquisition (§5.5) | Nearest visible enemy in range: a min over `(distance², SimId)`, which is commutative | One thread per unit over the same spatial grid |

Pipelining:

- A tick has three phases: **A** (CPU: commands, orders, requests),
  **B** (the data-parallel stages) and **C** (CPU: integrate, combat, game
  systems, hash).
- With the GPU path, B's input is uploaded at the start of a frame, runs in
  that frame's render graph as compute passes, and is read back at the
  frame's fence.
- C for tick *t* runs on the next frame, still inside the same 50 ms tick
  window (three frames at 60 fps).
- If the readback is not ready when C must run, the sim **waits**. It never
  proceeds without the data, so timing cannot change results.
- A runtime switch can still make a peer fall back to the CPU for a stage at
  any tick, because both give the same bits.

When it pays off, from the benchmarks in §14.1:

- The CPU handles the v0.6.0 skirmish (2 000 units) comfortably: ORCA is
  about 0.6 µs per agent per tick on one core.
- The GPU path is for the 10k–50k engine target and for the owner's
  direction.
- Flow-field *batches* go to the GPU first, because a building placed or
  destroyed can invalidate dozens of fields at once (§6.3). Then ORCA and
  visibility follow.

Driver bugs are the residual risk: a GPU that computes an integer kernel
wrongly. The per-tick state hash (§9.3) detects that like any desync. The
desync dump then names the stage, because each stage's output is hashed in
debug builds. A match setting `sim.gpu = off` forces the CPU everywhere.

### 4.5 Sim inputs: baked, never regenerated

A deterministic sim needs deterministic **inputs**. The engine synthesises
terrain on the GPU and reads heights back as floats (§2). Different GPUs
produce slightly different heights. Recast's float voxelisation of those
heights differs again.

**Decision D4:** a map is **baked once** in the editor or with `quat-cook`
into a `*.rtsmap` sidecar next to the scene. The sim reads only that file:

- the movement grid (§6.1): passability per size class, a terrain cost per
  cell, and a quantised height in integer centimetres for line of sight;
- static blockers, footprints and the sector/portal graph (§6.2);
- the map's xxhash64, which lockstep peers compare before the match starts.

The rendered terrain and the Recast navmesh still come from the usual
pipeline. They only need to *look* consistent with the bake, and the bake
records the source terrain's hash so the editor can flag a stale bake.

### 4.6 Identity, order, randomness

- **`SimId`.** A `u32` allocated by the sim in creation order. It never
  reuses entt ids, which differ as soon as presentation creates entities
  such as VFX or UI.
  - The sim stores its entities in **dense arrays sorted by `SimId`**
    (structure of arrays inside `SimWorld`), mirrored to entt components for
    the editor, Lua and MCP.
  - Iteration order is always `SimId` order, never entt storage order.
- **RNG.** One PCG32 stream in `SimState`, seeded from the match seed, with
  one draw site per rule. Presentation randomness uses its own streams.
- **Containers.** No unordered-map iteration in sim code. Sorted vectors or
  flat maps only.
- **Floats.** A lint test (`tests/sim/sim_rules_test.cpp`) greps
  `src/sim/**` and game sim sources for `float` and `double` and for
  `<cmath>`, with an allow-list for conversion helpers. This follows the
  model of `vendored_math_rule_test.cpp`.

## 5. Selection and orders (G21.1)

### 5.1 Selection

Selection is **local player state**: presentation, not sim, and never
hashed. It is a list of `SimId`s plus a "primary type" for the unit panel.

- **Box selection.** The CPU projects each candidate's bounding-sphere centre
  through the current view-projection and tests it against the screen
  rectangle.
  - Measured here (§14.1): **0.1 ms for 10 000 units and 1.4 ms for 100 000**
    on one core of a 2.1 GHz Xeon.
  - Candidates are the local player's units. If that set is empty, the
    single nearest enemy or neutral unit is picked, as RTS convention.
  - A unit counts if its centre is inside the rectangle, or if its
    projected sphere overlaps the rectangle and covers at least a few
    pixels; the second rule matters for big vehicles.
  - Units hidden by fog are excluded.
  - Double-click selects all units of that type on screen. Shift adds,
    Ctrl removes.
- **Click picking and the GPU-assisted path.**
  - A **GPU ID buffer**: the GBuffer pass writes a `R32_UINT` entity id for
    instanced and skinned draws (the instance index maps to `SimId`). A
    1-pixel readback the next frame gives silhouette-exact picking of units
    standing in a crowd.
  - The same buffer serves #333's `render.pick`. For a rectangle, a compute
    pass reduces the ID buffer region to a unique-id bitset (one bit per
    instance slot) and reads it back. That is "select what you can see",
    including partly occluded units.
  - Box selection uses the CPU rule by default, because it is fast enough at
    every target count (measured). The GPU rect path is used only when
    `selection.box_mode = "visible"` asks for occlusion-aware selection.
    Both paths ship in G21.1b, and the ID buffer is shared with #333.
- **Control groups.** Ten groups of `SimId`s per player, plus "add to group".
  Recalling a group selects it; a double-tap centres the G15.1 camera rig on
  the group's centroid (`camera.rig` focus). Dead units are pruned lazily.
  Control groups are local state; the replay records them as UI events only
  if the owner wants spectator-perfect replays (§18).
- **Presentation.**
  - Selection rings are projected terrain decals when R24 lands. Until then
    they are an instanced ring mesh draped by a vertex offset sampled from
    the terrain height (a procedural offset, not skinning).
  - Health bars are a G6.1 world-space widget batch.
  - The marquee rectangle is a G6.1 overlay.

### 5.2 Commands and the command queue

**Every change a player, an AI, MCP or a replay makes to the sim is a
`Command`.** This is the lockstep backbone, and it exists from G21.0 even in
single player (§9.5).

```cpp
// engine/sim/command.hpp (sketch)
struct Command {
    u32 tick;            // execution tick (assigned by the scheduler, §9.1)
    u8  player;          // issuing player slot
    u16 kind;            // engine kinds below; game modules register more
    u16 flags;           // queue (shift), formation, ...
    SmallVec<SimId, 16> units;  // or a selection snapshot id for big groups
    Target target;       // none | point FixVec2 | entity SimId | area
    u32 param;           // unit def to build, formation id, ability id...
};
```

The command scheduler assigns the tick. In single player it is
`current + 1`; in lockstep it is `current + input_delay` (§9.1). Commands
are applied in phase A, sorted by `(tick, player, sequence)`.

**Engine order kinds:**

- `move`, `attack_move`, `attack` (an entity), `patrol` (A↔B and
  multi-point), `stop`, `hold`, `follow`/`guard`;
- `build` (a unit definition at a point and facing; the game validates the
  placement), `gather`/`use` (generic "interact with entity", whose meaning
  the game defines);
- `ability`, a game-registered kind id with a parameter.

Game modules register further kinds with a validator and a handler
(`Registrar::sim_command`).

**Per unit:** an `OrderQueue` (sim) holds up to 16 orders in a fixed-size
ring, beyond which the newest is refused with feedback. Shift appends;
without Shift the queue is replaced. The front order drives the unit's
**order state machine**, a C++ switch per kind, not a BT (fast, data
oriented, deterministic):

```
move:         request field(goal, size class) → follow field → arrive (slot) → pop
attack_move:  move, but each tick acquire target (§5.5) → engage → resume move when none
attack:       path to range → face → fire (game weapon hook) → pop when target dead/invisible
patrol:       move to p[i] as attack_move; on arrive i = (i+1) % n (never pops)
hold:         never moves; attacks in range
stop:         clear queue, zero velocity
build:        move to footprint edge → game hook "begin_build" → pop when hook reports done
```

### 5.3 Formations

When a group receives a `move` or `attack_move` with the formation flag (the
default for groups of two or more):

1. **Shape.** Choose a shape from the command (`box` by default, `line`,
   `wedge`, `loose`). Spacing comes from the largest member radius times a
   factor, and the facing from the group centroid to the goal. All of it is
   fixed point.
2. **Slots.** Compute slot offsets in formation space, as integer layouts.
3. **Assignment.** Assign units to slots without crossings. Sort units and
   slots by their projection onto the facing axis, then onto the
   perpendicular, and pair them in order. This is O(n log n), deterministic,
   and close to the optimal (Hungarian) assignment for convex shapes. It is
   the approach of Pottinger's *Coordinated Unit Movement* (Game Developer,
   1999) for Age of Empires II.
4. **Movement.** The group shares **one flow field** to the formation's
   centre region. Each unit's preferred velocity blends the field direction
   with a spring toward its slot (goal + rotated offset) over the last
   sectors. Optionally the group moves at the speed of its slowest member
   (`flags.keep_together`).
5. **Queued orders.** Shift-queued formation moves keep the slot assignment
   of the previous leg, so a column stays a column through waypoints.

Formation slots are sim state (deterministic). Units that cannot reach their
slot, for example a blocked cell, take the nearest passable cell by a
deterministic spiral search.

### 5.4 Components and systems (G21.1)

| Component | Owner | Fields |
|---|---|---|
| `SimUnit` | sim | `SimId id; u8 team; u8 player; u16 def; u8 size_class` |
| `SimBody` | sim | `FixVec2 pos, vel; Angle16 facing; Fix32 radius, max_speed, accel; u8 move_state` |
| `OrderQueue` | sim | `Order ring[16]; u8 head, count; u32 order_state` |
| `FormationSlot` | sim | `u32 formation; FixVec2 offset` |
| `SimPose` | presentation | `prev, curr` (float), written after each tick |
| `Selectable` | presentation | `float radius; u8 priority` |
| `PlayerView` | presentation (singleton) | `player, selection, control_groups[10], hover` |

Sim systems, in order inside `Phase::sim_tick`:

1. `apply_commands`
2. `orders_advance`
3. `target_acquire`
4. `field_requests`
5. `steer`
6. `avoid`
7. `integrate`
8. `visibility`
9. game systems (combat, economy, production)
10. `cleanup` (deaths, `SimId` retire)
11. `hash`

Presentation systems: `sim_present` (interpolate, write `Transform`),
`selection_input`, `selection_draw`.

### 5.5 Target acquisition

`attack_move`, `hold` and idle units acquire targets from the same spatial
grid used for avoidance (§6.5). The target is the minimum of
`(distance², SimId)` among enemies within weapon range that are visible to
the unit's team (§7). Each unit scans every 4 ticks, at a staggered phase
of `SimId % 4`, because target selection does not need 20 Hz. The game's
weapon hook decides damage. Damage itself (projectiles, splash) is game code
on top of engine helpers: an integer ballistic projectile, an
area query and a deterministic "hit chance" draw from the sim RNG.

## 6. Movement (G21.2)

### 6.1 The movement grid

**Decision D5: RTS movement runs on a regular grid baked from the map
(§4.5), not on the Recast navmesh.**

- **Cells are 1 m.** A 1 km map is 1024² cells, and 4 km is 4096².
- **Each cell holds:**
  - a passability bit for each of up to **4 size classes** (infantry
    0.5 m, light vehicle 1.5 m, heavy 3 m, plus one for the game);
  - a terrain cost of 1–254 (slope, road, rough);
  - a height in integer centimetres.
- **Size classes.** Passability per class is the static map eroded by the
  class radius at bake time, a distance transform. Narrow passages therefore
  close for big units automatically.
- **Dynamic blockers** are buildings and walls. Placing or removing one is a
  sim event that edits the grid's dynamic layer in the affected sectors only,
  then invalidates the flow fields that cross those sectors (§6.3).
- **How it composes with the navmesh:**
  - The bake builds passability from the same inputs as the navmesh: terrain
    heights, the max slope and static colliders.
  - Optionally it rasterises the navmesh's walkable polygons, so the two
    agree on what is walkable.
  - Non-RTS characters (`nav_agent`, heroes in a third-person game) keep
    Recast/Detour. Nothing is removed.
  - An RTS unit never queries Detour at runtime, because Detour is float and
    variable-dt and can't be part of a lockstep sim.

Why a grid:

- Flow fields, fog of war, building placement and influence maps all want
  the same regular structure.
- It maps onto GPU compute (one thread per cell).
- Integer grids are trivially deterministic.

Grid RTS pathing on navmesh-like data is the norm in the genre:
Supreme Commander 2 used flow-field tiles on a grid (Emerson, *Game AI Pro*,
2013).

### 6.2 Sectors and portals

The grid is split into **32 × 32-cell sectors**: 32² sectors for a 1 km map.
Each sector edge holds **portals**, maximal runs of passable border cells,
per size class. A small graph of portal-to-portal costs within each sector
comes from a Dijkstra run per portal at bake time, and again when a dynamic
blocker changes the sector.

A path request first runs an **integer A\*** over the portal graph:

- it is small (a few thousand nodes on a 1 km map), cheap and deterministic
  with ties broken by node id;
- its result is the **corridor**, the list of sectors the route crosses.

This is the hierarchical flow-field scheme from Emerson's chapter. In this
engine it is computed and cached per goal, as follows.

### 6.3 Flow fields

**A flow field** is defined for a `(goal cell or region, size class)` pair.
The flow field is computed only over the corridor sectors plus a one-sector
margin.

- **Integration field.** Exact 8-connected shortest-path distances to the
  goal over the corridor's cells.
  - Edge weight is `10 × cost` orthogonally and `14 × cost` diagonally,
    with no corner cutting past blocked cells.
  - `u32` per cell. Cells outside the corridor are infinite.
  - The CPU computes it with **Dial's bucket Dijkstra**. The GPU computes it
    with relaxation to a fixed point.
  - This is the "eikonal on a grid" of the brief, solved as a graph shortest
    path rather than with the fast-marching or fast-iterative methods
    (Sethian 1996; Jeong & Whitaker 2008). Those approximate the continuous
    eikonal equation with floats and give smoother, less "octile" paths, but
    their results depend on update order on the GPU. The integer graph
    version is exact and order-independent, which D3 needs.
  - Octile artefacts are hidden by the steering step: units steer toward a
    line-of-sight point a few cells down the field, not the 8-way arrow,
    and the avoidance smooths the rest.
- **Direction field.** For each cell, the neighbour with the lowest
  integrated distance, as a `u8` in 0..7. Ties are broken by a fixed
  neighbour order. Cells with a clear line of sight to the goal are marked
  "direct", and units in them steer straight at the goal.
- **Sharing.**
  - Fields are cached by `(goal cell, size class, dynamic-grid version of
    the corridor sectors)`.
  - Every unit ordered to the same goal shares one field. A 200-unit move
    is one field, not 200 paths.
  - Goals in the same cell share; formation goals use the formation centre.
  - The cache is an LRU of at most 64 fields per size class.
  - A field is one integer array per corridor sector, at most ~4 KB of
    `u32` and 1 KB of directions per sector. A 40-sector corridor is about
    200 KB.
  - The cache is sim state, because it changes results. It is hashed by key
    and contents in debug builds only; its *contents* are a pure function of
    the key and the grid, so only the keys need hashing in release.
- **Update budget.**
  - **Measured** on this machine (§14.1): Dial integration costs **about
    50 ns per cell** on one core. That is 3.6 ms for 256², 12.7 ms for 512²
    and 59 ms for a full 1024² map.
  - A typical corridor of 10–40 sectors (10k–40k cells) is **0.5–2 ms on
    one core**.
  - Requests are queued in phase A and computed on the thread pool. Each
    field is computed by one worker, so it is deterministic.
  - Results must be ready before phase C of the **same tick**. With a
    budget of 8 ms per tick of worker time, that is about 4–16 fields per
    tick, far above what players issue.
  - A **building placed or destroyed** can invalidate dozens of fields at
    once. That is the case where the GPU kernel takes over: one workgroup
    per (field, sector), relaxed in shared memory and iterated across
    sectors until stable. Many fields are recomputed in one dispatch
    batch.
  - On the GPU, a field costs the corridor length in sectors of sweeps of
    32² work per sector. **Estimate:** on an RTX 3070, 64 fields × 40
    sectors is well under 1 ms. That is roughly 2.6M cells × 32
    shared-memory sweeps of integer min-plus, against 20 TOPS of integer
    throughput and 448 GB/s, but it is bound by sweep count, not
    throughput. G21.2c measures it.
  - A field still being computed leaves its units on their previous order
    or idle for one tick; the "pending" state is part of the sim state.
- **Unit-local fallback.** A unit with no field, or alone and close to its
  goal (under 2 sectors), steers directly with a 32 × 32-cell local integer
  A\*. That covers single-unit micro.

### 6.4 Steering

Each tick, each moving unit computes its preferred velocity from three
inputs:

- the field direction at its cell, or the "direct" target;
- its formation slot spring (§5.3);
- arrival: a deceleration ramp, plus a stop when the group's goal region is
  reached.

Arrival uses a group "arrived" counter so that late units do not push early
ones forever. This is the classic *Steering Behaviours* decomposition
(Reynolds, GDC 1999), in fixed point.

### 6.5 Local avoidance

**Decision D6: ORCA (Optimal Reciprocal Collision Avoidance), in fixed point,
on the movement grid.**

| Option | For | Against |
|---|---|---|
| **ORCA / RVO2** (van den Berg, Guy, Lin, Manocha, ISRR 2009) | Collision-free by construction for agents that obey it. Smooth, no oscillation (fixes RVO's reciprocal dance). Per-agent work depends only on the previous state (Jacobi), so it is embarrassingly parallel and GPU-friendly. Reference code (RVO2) is small. Widely used in games. | A 2D LP per agent. Dense jams need a tuned time horizon. Treats static obstacles as lines (we use the grid instead, below). |
| **Detour crowd** (`dtCrowd`) | Already a Recast/Detour dependency. Handles path corridors on the navmesh. | Float and variable-dt, so not lockstep-safe. Per-agent path corridor, at most 6 neighbours (`DT_CROWDAGENT_MAX_NEIGHBOURS`). Sampled velocity obstacles, which are costlier per agent than ORCA. Designed for tens to hundreds of agents. |
| **Continuum crowds** (Treuille, Cooper, Popović, SIGGRAPH 2006) | Global and local planning in one. Beautiful dense-crowd lanes. | Re-solves a dynamic potential field (density-dependent eikonal) **per group goal every step**. Units are a fluid, so individual units can't hold or be pushed predictably, and RTS micro needs individuals. Float eikonal (see §6.3). |
| Boids-style separation only (today's `nav_separation`) | Trivial, deterministic. | Units overlap and jitter in jams; no anticipation. |

Implementation:

- **Neighbours.** A uniform grid of 4 m cells built with a counting sort each
  tick, the same layout as `nav_separation`. Each agent takes at most 10
  neighbours within 4 m, the k nearest, with ties broken by `SimId`.
- **Static obstacles.** The movement grid supplies them: the blocked cells
  around an agent, within its time horizon, become ORCA half-planes along
  their nearest edge. This replaces RVO2's obstacle polylines, which a grid
  does not have.
- **Priorities for RTS feel.**
  - Units on `hold` are immovable: they take no responsibility, and the
    others take all of it.
  - Idle units yield: a "bump" request moves them aside, the classic RTS
    behaviour. This is one weight per agent in ORCA's `0.5` responsibility
    split.
- **Fixed point.** Every ORCA quantity is computed in `Fix32`/`int64`. The LP
  uses integer cross products and an integer `isqrt`, with an integer
  epsilon for parallel lines.
  - The float version benchmarked here is the RVO2 algorithm. The fixed-point
    version must reproduce its behaviour to within resolution, and a test
    compares trajectories over a scenario suite.
- **Measured cost** (float RVO2 algorithm, packed armies at one agent per
  4 m², at most 10 neighbours; §14.1):

  | Agents | 1 core | 4 cores |
  |---|---|---|
  | 1 000 | 0.55 ms | 0.40 ms |
  | 10 000 | 6.2 ms | 2.4 ms |
  | 50 000 | 39.5 ms | 12.5 ms |

  The 4-core numbers include thread start overhead; a pool does better.
  Expect fixed point to cost 1–2× this.
  - At 20 Hz, 10 000 units on the CPU cost 2.4–5 ms per tick of worker time.
    That works but is not cheap.
  - The **GPU kernel** (one thread per agent) is the path past about 5 000
    units, and the only path to 50 000.
  - **Estimate:** 50 000 agents on an RTX 3070 is in the order of 0.5 ms.
    Each agent reads about 10 neighbours (~1 KB) and runs an LP of a few
    thousand integer operations; that is ~50 MB of traffic against
    448 GB/s, with ALU divergence dominating. ClearPath (Guy et al.,
    SCA 2009) reports parallel velocity-obstacle avoidance scaling to
    hundreds of thousands of agents on many-core hardware. G21.2c measures
    ours.

### 6.6 Integration and terrain

- `pos += vel × dt` in fixed point.
- Positions are clamped by the grid: an agent whose next cell is blocked
  for its size class slides along the blocked edge. This is a deterministic
  projection, so no agent ever stands inside a wall even if avoidance
  pushes it.
- **Height is presentation.** The sim is 2D on the grid. The presented
  height is sampled from the rendered terrain each frame, so units sit on the
  drawn surface, and the sim's integer heights are used only for line of
  sight and weapon arcs.

### 6.7 GPU path and CPU reference

| Stage | CPU reference (authority, tests, headless) | GPU kernel (G21.2c) | Equality test |
|---|---|---|---|
| Spatial grid | counting sort | prefix-sum counting sort | exact arrays |
| Flow-field integration | Dial's bucket Dijkstra | sector relaxation to a fixed point | exact `u32` arrays per field |
| ORCA | per agent, thread pool | one thread per agent | exact `FixVec2` per agent, 1 000 ticks of a scenario suite |
| Integration and grid clamp | per agent | one thread per agent | exact |

The GPU kernels run in the frame's render graph as compute passes that read a
`SimUpload` buffer and write a `SimReadback` buffer (§4.4). They compile with
`shaderInt64`; without it, the sim uses the CPU path. Tests follow the
`GpuTerrainCdlod.SelectionMatchesTheCpuReference` pattern and skip without a
device.

## 7. Fog of war (G21.3)

### 7.1 Model

- **The visibility grid** has 2 m cells (512² for a 1 km map), per team.
  - **Visible** is one bit per team per cell, recomputed every tick.
  - **Explored** is a sticky bit per team per cell (`explored |= visible`).
  - With up to 8 teams, a cell is one `u8` of visible bits and one `u8` of
    explored bits: 512 KB for a 1 km map.
- **Sight.** Each unit has a sight radius in cells (from its unit
  definition) and an eye height. A cell inside the radius is visible if an
  integer Bresenham line from the unit to the cell meets no cell whose
  integer height rises above the line by more than the eye height.
  Elevation therefore matters: high ground sees down, low ground does not
  see up, and forest blockers are "tall" cells baked into the map.
  - "Sees" means sees for gameplay. Targeting (§5.5) and selection (§5.1)
    read it.
- **Incremental update.** A unit's disc is recomputed only when it changes
  cell or its sight changes. Each team keeps a per-cell **reference count**
  of how many units see the cell. Visible means count > 0. Adding and
  removing a disc are integer increments and decrements, which are
  order-independent.
  - With 2 000 units moving, perhaps 30% change cell in a tick, at about
    300 cells per disc for a 10-cell radius: ~180k cell updates per tick,
    ~1 ms on one core. That is an estimate from the flow-field
    cells-per-ms measured here; G21.3a measures it.
- **Determinism.** It is all integer, and counts commute, so it is
  lockstep-safe (D3). The GPU kernel uses `atomicAdd` on the counts. The
  sum is the same in any order, and visibility is a pure function of the
  counts.

### 7.2 Compute pass

The GPU path (G21.3c) runs in the sim's data-parallel phase B:

- one workgroup per changed unit;
- threads over the disc's cells;
- a line-of-sight walk per cell over the integer height grid;
- `atomicAdd(±1)` on the team's count grid.

The CPU reference is the same loop. The equality test compares count grids
after a scripted scenario.

### 7.3 Rendering

Rendering is presentation and reads the **local player's** grids.

- **Fog texture.** An `R8G8` image at the grid resolution holds visible and
  explored for the local team. It is updated per tick: only changed rows
  are uploaded, at most 512 KB.
- **Smoothing.** A compute pass builds a smoothed `R8` "fog amount"
  texture:
  - a separable blur of about 2 cells;
  - a temporal fade at the frame rate, so revealed areas fade in over about
    150 ms, not per tick.
  - This is the approach Riot described for League of Legends (*A Story of
    Fog and War*, Riot Games technology blog): a gameplay grid, rendered
    through upsampling and blur.
- **Terrain and world masking.** The lighting pass multiplies by the fog
  term: unexplored is near-black, explored but not visible is desaturated
  and darkened. It is one texture sample per pixel at world XZ, the same
  pattern as the wind field's world-anchored image.
- **Units.**
  - **Enemy units** in non-visible cells are culled. The instance cull pass
    (R9.4.1) gets one more test: if the instance belongs to another team and
    the fog texel at its position is not visible, it is not drawn. One
    texture read per instance, in the pass that already exists.
  - **Enemy buildings** seen once leave a **ghost**, a presentation-only
    snapshot drawn desaturated, until the cell is seen again. This is local
    player state.
  - **VFX** (muzzle flashes, explosions) in fogged cells are suppressed by
    the same test.
- **Minimap.** A compute pass writes a 256² RGBA8 image each tick, sampled
  by the G6.1 minimap widget:
  - the terrain colour from a baked top-down render;
  - fog darkening;
  - one dot per visible unit in its team colour (a scatter with
    `atomicMax` by priority);
  - the camera frustum trapezoid.
- **Debug view.** Fog off, a team's view, or the raw visible and explored
  bits (§12).

### 7.4 Queries

- **Lua:** `fow.visible(team, pos)`, `fow.explored(team, pos)`,
  `fow.reveal(team, pos, radius, ticks)` (a sim command for scans and
  flares).
- **MCP:** `fow.get` (§12).
- Both read the sim's grids. Reveal is a command, so it stays deterministic.

## 8. Crowd rendering and animation (G21.4)

### 8.1 Options

| Option | Per-frame cost | Memory | Quality | Fits the engine rules? |
|---|---|---|---|---|
| **Vertex animation textures (VAT)** (positions and normals baked per frame per clip; Dudash, *GPU Gems 3* ch. 2, 2007, does the bone-texture variant) | Nearly zero: the vertex shader fetches the baked vertex | Per clip × LOD × vertex × frame. A 10k-vertex LOD0 soldier, 30 fps, 2 s clip, 8 B per sample is **4.8 MB per clip per LOD**. 10 unit types × 8 clips is about **400 MB** at LOD0. | No blending between clips beyond a cross-sample. No IK or attachments without extra textures. Normals quantised. | Position VAT is playback, not skinning. Bone-texture VAT *is* vertex-shader skinning, which CLAUDE.md forbids. |
| **Per-unit compute skinning with animation LOD** (today's pass plus update-rate throttling) | One dispatch per unit (batched), skin every visible vertex every frame | One skinned buffer per unit: 10 000 units × 5k vertices × 32 B is **1.6 GB** | Best: full blending, IK, unique poses | Yes, but it does not scale |
| **Shared poses per (mesh LOD, clip, time bucket): "pose instancing"** | Skin each *distinct pose* once, draw it instanced for every unit in that pose | Pose buffers only for buckets in view (§8.3) | Units in a bucket move in sync; with 8–16 buckets per clip it is invisible at RTS distance. Blends get private slots. | **Yes.** Compute skinning, instanced draws, existing cull and LOD |
| **Octahedral impostors at distance** (Brucks 2018) | A quad per unit | An atlas per unit type × animation frame | Fine beyond about 150 m. Animated impostors multiply atlas size by frames. | Yes |

### 8.2 Decision D7: pose instancing, with a per-unit tier for close-ups

Every animated unit is in one of three tiers, chosen per frame by projected
size, with hysteresis like R9.4.2's LOD:

1. **Hero tier.** At most 64 units: selected, close to the camera, or in a
   cinematic.
   - Today's full path: per-unit ACL sampling, the state machine,
     inertialised blends, foot IK, and a private skinned buffer.
   - The skinning pass gains a batched dispatch: one dispatch over a table
     of (unit, joint range, vertex range).
2. **Crowd tier.** The default.
   - The sim's animation state maps to a clip: idle, walk and run by speed;
     attack and die by event.
   - Each unit gets a **phase bucket**: `bucket = (anim_start_tick × 7 +
     SimId) mod B`, with B = 8 by default. A unit therefore keeps its bucket
     and its motion is continuous.
   - Each frame, for each `(skinned mesh LOD, clip, bucket)` *in view* (from
     the cull pass's visible list), the CPU samples the ACL clip once at
     `(now + bucket × clip_len / B)`. The skinning pass skins that pose
     **once** into a pose slot.
   - The draw is an **instanced** draw of the pose slot's vertex buffer with
     per-instance transforms, culled and LOD-selected by the existing GPU
     instance cull.
   - **Transitions.** For a walk→attack crossfade, a unit takes a short-lived
     private slot, at most 256 at a time, LRU-recycled, for the 0.2 s blend.
     Then it joins the target clip's bucket.
3. **Far tier.** The lowest LOD, with B = 4 and the clip's sample rate
   halved.
   - **No impostors in v0.6.0.** The strategy camera (G15.1) keeps units
     within about 40–250 m, and LOD2/LOD3 meshes of 300–1 000 triangles
     cover that.
   - Octahedral impostors are a later item (R-track, shared with the
     planned impostors for trees) if the owner wants "zoomed out to the
     whole map".

**Vehicles and buildings are not skinned.** They are rigid parts (hull,
turret, barrel, wheels) driven by node transforms. They go through the
**instanced mesh** path with per-part instance transforms written by
presentation from the sim's facing and turret angle. A tank is about 4
instances of rigid meshes, culled like scatter. This is the largest single
saving: realistic modern-military armies are mostly vehicles, and none of
them need skinning.

**Pose-instancing cost.**

- With 10 infantry types × 6 clips × 8 buckets × 3 LODs, at most 1 440
  poses could exist. Only the ones in view are skinned.
- A typical skirmish view has 2 types × 3 clips × 8 buckets × 2 LODs = 96
  poses × about 5k vertices = **0.5 M skinned vertices per frame**.
  - That is a few percent of one frame's vertex work. Today the engine skins
    one buffer per entity, so 300 soldiers at 5k vertices would be 1.5 M
    vertices in 300 dispatches.
- The CPU side is at most one ACL sample per pose, instead of one per unit.
  Its cost is measured in G21.4b, against the ≤ 0.5 ms budget in §14.2.

### 8.3 Memory and draw-call budget

| Item | Budget | Notes |
|---|---|---|
| Pose slots (crowd tier) | 512 slots × up to 8k vertices × 32 B (position, octahedral normal, tangent sign, packed) = **128 MB** pool, sized per quality preset | A slot is reused when its (mesh, clip, bucket) leaves view for more than 2 s |
| Previous-pose buffers for motion vectors | Same as the slots, 128 MB, or 0 by deriving motion from the previous bucket time (skinned twice for slots that move: a few % more ALU) | Recommend re-skinning the previous pose for moving slots instead of storing it. Decided in G21.4a with measurements. |
| Hero tier | 64 × private buffers (as today) | |
| Draw calls | One indirect draw per (pose slot × material) that has visible instances, plus one per rigid part type. Target **under 600 draws** for the skirmish view. | GPU cull compacts. `drawIndirectCount` where available, as today. |
| Instance data | 112 + 64 B per instance (existing layout) + 16 B (R23.2.2 custom data: team colour, damage tint, fog-hidden flag) | 10 000 units × ~4 instances × 192 B ≈ 7.7 MB per frame slot |

### 8.4 Fit with the skinning pass and the render graph

G21.4a moves skinning **into the render graph**. Today it is recorded
outside it with its own barrier, so the change also brings it in line with
the CLAUDE.md frame structure ("[Compute] SkinningPass" first).

1. `crowd_pose_upload` (transfer): this frame's sampled joint palettes for
   every live pose slot and hero unit.
2. `skinning` (compute): batched over the slot table, which writes pose
   slots and hero buffers.
3. `instance_cull` (compute, existing). Its draw lists now include pose
   slots as instanced "meshes". This is the second consumer of the per-slot
   indirect draw path; shadows reuse the same cull views.
4. GBuffer, velocity and shadow passes read the slots.

**Skinned instancing then works for every game, not just RTS.** It is the
same mechanism as a crowd of NPCs in a town, so G21.4 lifts the `never_cull`
restriction for skinned meshes in general.

## 9. Lockstep multiplayer (G21.6)

### 9.1 Command lockstep

**Decision D8: deterministic command lockstep with a scheduled input delay,
peer-to-peer through a relay host.**

- This is the model of Age of Empires (Bettner & Terrano, GDC 2001) and of
  most RTS games since.
- **Peer to peer through a host.** One peer, the lobby host, is the hub:
  it collects each turn's commands and broadcasts the merged turn. This is
  the "relay" variant. It avoids NAT meshes, and with GameNetworkingSockets
  the relay can later become Valve's SDR without a protocol change.
- **The host is not authoritative over state.** It only orders commands, so
  hosting gives no advantage beyond latency.
- **Turns.** A turn is 2 ticks (100 ms).
  - A command issued during turn *n* executes at the start of turn
    *n + d*, where the delay *d* is 2–5 turns.
  - *d* adapts to the measured round-trip time (p95 RTT plus the slowest
    peer's frame time, rounded up to whole turns). It changes only through
    a command, so all peers switch at the same tick.
  - Expected command latency is 200 ms on a LAN-like connection and
    250–400 ms over the internet. Age of Empires measured that 250 ms of
    command latency is unnoticeable in RTS play and 500 ms is tolerable
    (Bettner & Terrano).
  - Click feedback hides it (§4.1).
- **Stalls.** A peer missing turn *n + d*'s commands from any player when it
  reaches that tick **stalls**. The game shows "waiting for player" after
  about 1 s. The host drops a peer after a timeout, and the drop itself is
  a command.
- **Wire format.** Commands are serialised with a versioned binary codec.
  A turn packet carries `{turn, player, crc, commands[]}`, and an empty
  turn is still sent as a heartbeat. It travels on the reliable ordered
  channel of the existing transport (`src/net/transport.cpp`).
- **Bandwidth.** The command stream is tiny: 10 commands per second per
  player at about 40 B is 0.4 KB/s. It does not depend on unit count, which
  is why RTS games use lockstep.

### 9.2 Joining and starting

- Every peer must have the same engine build hash, game build hash,
  `*.rtsmap` hash, unit-definition set hash and match seed. The host checks
  them in the lobby.
- **No mid-game join in G21.6.** Reconnect is replay-based catch-up:
  re-simulate from the start with the command log at maximum speed. That is
  fast because the sim is cheap relative to rendering, and a 30-minute game
  is 36 000 ticks. A snapshot-based join needs G11's save format and is
  listed under Open questions.

### 9.3 Desync detection

- **Every tick:**
  - `hash` computes xxhash64 (`core::xxhash64`, already in the engine) over
    the canonical sim state: dense arrays in `SimId` order, RNG state,
    command-queue head, field-cache keys, fog counts and game-module
    state.
  - Game modules register state with
    `Registrar::sim_state<T>(name, serialise_fn)`. That one function serves
    the hash, save/load (G11) and the desync dump.
- **Every turn:** each peer sends the hash of the turn's last tick. The host
  compares them. On a mismatch every peer writes a **desync dump**:
  - the full serialised sim state at the last matching turn and at the
    first mismatch;
  - the command log;
  - per-stage hashes for the mismatching tick, in debug or `sim.verbose`
    builds.
  - The game then ends, with a "desync" report.
- `quat-mcp` can diff two dumps (§12), which names the first differing
  component and `SimId`.
- **Cost.** About 100 bytes of state per unit at xxhash64's ~10 GB/s is
  under 0.1 ms per tick for 10 000 units (an estimate from xxHash's
  published throughput).

### 9.4 Replays

- **A replay** is the match header plus the command log:
  - the engine, game and map hashes, the seed, and the players and their
    factions;
  - `(tick, player, command)` entries.
  - Replay = load the map, seed, and feed the log. A 30-minute replay is a
    few hundred KB.
- **Verified replays.** The log stores the per-turn hash. A replay re-checks
  it and reports the first diverging tick, which makes every replay a
  regression test.
- **Seeking** re-simulates from the start, or from periodic in-memory
  snapshots of the serialised state every 30 s of game time. A snapshot is
  about 1 MB for 10 000 units, so a 30-minute match holds about 60 MB.
  G11's save format reuses the same serialiser.
- **Single player records too.** Every v0.6.0 skirmish writes a replay. The
  AI's commands are in the log, so the replay does not need the AI to be
  deterministic (§10.3).

### 9.5 What must exist now (G21.0), so lockstep is not a retrofit

These are cheap at the start and very expensive to add later. They are
G21.0, before G21.1:

1. **The fixed-tick sim in fixed point (§4.1, §4.3)**, with `SimId`,
   `SimId`-ordered dense storage and the sim RNG.
2. **The command stream.** Every sim mutation goes through `Command`,
   including MCP (`orders.issue` builds a command) and Lua (§10.3). There is
   no "set the unit's position" outside commands during a match.
   Editor-time placement before the match starts is part of the map.
3. **The baked map** (§4.5) as the sim's only world input.
4. **`Registrar::sim_state` serialisation plus the per-tick hash**, with a
   CI test:
   - an AI-vs-AI headless skirmish of 6 000 ticks;
   - the hash at ticks 1 000 / 3 000 / 6 000 must equal a **golden value on
     Linux, MSVC and macOS arm64**;
   - this follows the model of `ocean_golden_test.cpp`.
   - This is the cross-platform determinism test lockstep depends on, and it
     runs from the first sim PR.
5. **Command-log record and replay** (`sim.record` / `sim.replay`) with hash
   verification. It is also A14.4's replay tool and a debugging tool.
6. **No sim code reads presentation**, enforced by the rules test (§4.6) and
   the headless-vs-rendered hash test (§4.2).

## 10. Game and engine split

### 10.1 Engine (generic, with Lua and MCP parity)

- **The sim core** (`src/sim/`, new `engine_sim` library, no graphics):
  `Fix32` math, the tick scheduler, `SimWorld` dense storage, commands,
  RNG, serialisation, hashing, record and replay.
- **Orders and formations**: the engine kinds and registering game kinds.
- **Movement**: the grid bake, sectors and portals, flow fields, steering,
  ORCA, the grid clamp.
- **Fog**: visibility and explored grids, line of sight, queries, reveal.
- **Targeting helpers**: nearest visible enemy in range, area queries,
  integer ballistics.
- **Presentation**: interpolation, pose-instanced crowd animation, rigid
  part instancing, fog rendering, the minimap image, selection
  (box, ID buffer, control groups), selection rings, and debug views.
- **Lockstep**: turn scheduler, relay, desync detection.
- **Unit definition loading** for engine fields (§10.2).

None of it says "RTS" in public names where a generic name fits. It is
`engine::sim`, `orders`, `fow`, `crowd`. A tactics game, a colony sim or a
crowd scene in an open-world game uses the same blocks.

### 10.2 Unit definitions: data

- `assets/units/<id>.json` is read through `core::JsonFields` and validated
  strictly: an unknown field is an error naming it.
- Engine fields are converted to fixed point at load. JSON numbers are
  parsed to double by nlohmann, which is correctly rounded, then rounded
  half-to-even to `Fix32`.
- The `"game"` object is validated by the game module's JSON schema
  (`src/game/json_schema.cpp`, as for module methods).

```json
{
  "format": 1, "id": "rifle_squad", "name": "Rifle Squad",
  "model": "assets/units/infantry/rifleman.glb",
  "lods": [ {"max_screen": 1.0}, {"max_screen": 0.25}, {"max_screen": 0.08} ],
  "size_class": "infantry", "radius": 0.45, "max_speed": 4.2, "accel": 12.0,
  "turn_rate_deg": 540, "sight": 22, "eye_height": 1.7,
  "selection": { "radius": 0.8, "priority": 1 },
  "anim": { "idle": "Idle", "walk": "Walk", "run": "Run", "attack": "Fire", "die": ["Die_A", "Die_B"],
            "run_above_speed": 3.0 },
  "parts": null,
  "game": { "cost": {"supply": 100}, "build_time_s": 18, "hp": 120,
            "weapons": [ {"id": "rifle", "range": 18, "damage": 9, "cooldown_s": 1.1} ] }
}
```

Vehicles use `"parts"` instead of `"anim"`:

- a list of rigid nodes (hull, turret, barrel);
- their pivot, yaw and pitch limits and rates;
- the sim angle each one follows: `facing`, `aim_yaw` or `aim_pitch`.

The sim keeps the integer aim angles; presentation poses the parts.

A `*.rtsfaction.json` lists a faction's units and buildings. Only the game
reads it.

### 10.3 Lua: AI and missions act through commands

Lua runs **outside** the deterministic sim:

- **The AI opponent** is a G2 behaviour tree, one per AI player, ticking at
  2–4 Hz, with Lua or C++ leaves. It reads sim state read-only:
  `sim.units{team=...}`, `fow.visible` and the game's economy queries. It
  acts **only by issuing commands** (`orders.issue`, `build`), exactly as a
  player does.
  - In single player and in replays its commands are logged.
  - In lockstep, only the AI's owner (the host) runs it, and its commands
    travel like a human's.
  - The AI's code may therefore use floats, randomness, timing and anything
    else, because its decisions are inputs, not simulation.
  - This also sidesteps today's per-entity BT cost: there is one tree per AI
    player, not per unit.
- **Mission scripts** (triggers, objectives, cinematics) work the same way:
  read state, issue commands, drive presentation.
- **Game rules that must be deterministic** (combat, economy, production)
  live in the game module as C++ sim systems by default (§18 Q2).

**The Lua surface (G21.1–G21.3):**

- `sim.tick()` and `sim.units{team, def, region}` (read-only views);
- `orders.issue{units, kind, target, queue, formation}` and
  `orders.get(unit)`;
- `selection.get/set` and `selection.groups`;
- `fow.visible/explored/reveal`;
- `crowd.field_debug(on)`.

A Lua callback is offered per *player* and per *tick batch*, not per unit:
`on_sim_tick(self, tick)` on a controller entity.

### 10.4 Game (the G21.5 skirmish module)

Factions, unit stats, weapons and damage types, economy (resources,
gathering or capture points), production and tech, victory conditions, the
AI's strategy trees, UI layout (G6.1 widgets), audio and VFX choices. The
module registers sim systems (`combat`, `economy`, `production`), command
kinds (`train`, `research`, `ability`), `sim_state` blocks and game MCP
tools (G17.2) for game-level debugging: economy and production queues.

## 11. Scene and editor integration

- A scene file gains an `rts` block:
  - the map bake path;
  - team and player slots;
  - starting units, written as placements with a unit definition and team,
    which become `SimUnit`s at match start;
  - the match seed.
- In the editor, starting units are ordinary entities with a
  `unit_spawn {def, team}` component.
- **Play** bakes the map if it is stale (with a warning) and starts the sim.
  **Stop** discards it, as `sim.play` / `sim.stop` do today.
- The editor's Inspector shows `SimUnit`, `SimBody` and `OrderQueue`
  read-only during play, through the generated field tables.

## 12. MCP surface (A14.4)

These are remote methods, each with a quat-mcp tool in a new `rts` tool
group (with `POLICIES` rows) and Markdown descriptions in `content/tools/`.
All validate every parameter and name bad fields. Writes during a match go
through commands (§9.5).

| Method | Params (sketch) | Result | Stage |
|---|---|---|---|
| `scene.instantiate_many` | `{source, positions?: [[x,y,z]…] \| grid?: {origin, cols, rows, spacing} \| formation?: {center, count, shape, spacing, facing_deg}, jitter?: {pos, yaw_deg}, seed?, parent?, components?: {…overrides}}` (at most 10 000) | `{ids}` | **now** (A14.4a): copies via `scene.duplicate`'s codec hooks, atomic (validated first) |
| `units.spawn` | `{def, team, player, positions \| grid \| formation, facing_deg?}` | `{sim_ids, ids}` | G21.0 (before the match: map placements; during it: a debug command logged in the replay) |
| `units.query` | `{team?, player?, def?, region?: {rect \| circle}, order?: kind, fields?: [...], limit≤10000, cursor?}` | `{units: [{sim_id, id, def, team, pos, vel, facing, order, hp?…}], cursor?}` | G21.0 (builds on #326 `scene.query`) |
| `orders.issue` | `{units: [sim_id] \| selection: player, kind, target?: {point \| unit \| area}, queue?: bool, formation?: shape, param?}` | `{tick}` (execution tick) | G21.1a |
| `orders.get` | `{unit}` | `{queue: [...], state, target, field?}` | G21.1a |
| `selection.get` / `selection.set` | `{player}` / `{player, units}` | `{units, primary}` | G21.1b |
| `selection.box` | `{player, rect: [x0,y0,x1,y1] (pixels) \| ndc, mode?: "centers" \| "visible", add?: bool}` | `{units}` | G21.1b |
| `selection.groups` | `{player, op: "get" \| "set" \| "add" \| "recall", index?}` | `{groups} \| {units}` | G21.1b |
| `crowd.field.list` | `{}` | `[{id, goal, size_class, sectors, users, age_ticks}]` | G21.2a |
| `crowd.field.get` | `{id, region?, format: "summary" \| "directions" \| "distances"}` | the grid (RLE or base64), capped at 256² per call | G21.2a |
| `crowd.agent` | `{unit}` | `{pref_vel, vel, neighbours, orca_lines, slot, stuck_ticks}` | G21.2b |
| `debug.overlay` | `{layers: ["flow_field", "sectors", "portals", "orca", "formation", "orders", "fog", "visibility_counts", "selection", "pose_buckets"], on, filter?: {units \| field}}` | `{on: [...]}` | with #277: overlays drawn into the frame, so `render.screenshot` shows them |
| `fow.get` | `{team, region?, format: "counts" \| "bits" \| "png", what: "visible" \| "explored"}` | `{width, height, data}` or a PNG path | G21.3a |
| `fow.set` | `{team, reveal_all?: bool, explore_all?: bool}` (debug, logged) | `{}` | G21.3a |
| `sim.status` | `{}` | `{tick, rate_hz, speed, paused, units, fields, hash, gpu_stages: {...}, timings_ms: {stage: p50/p95}}` | G21.0 |
| `sim.step` / `sim.speed` / `sim.pause` | `{ticks}` / `{factor}` / `{paused}` | `{tick}` | G21.0 (`debug.step` steps frames; this steps ticks) |
| `sim.hash` | `{tick?: n \| range?: [a,b]}` | `{hashes, stages?}` | G21.0 (a ring of the last 1 000 ticks) |
| `sim.record` | `{path, op: "start" \| "stop"}` | `{path, ticks, bytes}` | G21.0 |
| `sim.replay` | `{path, until_tick?, speed?, verify?: bool}` | `{ok, first_mismatch_tick?, stage?}` | G21.0 |
| `sim.diff` | `{a: dump_path, b: dump_path}` | `{first: {sim_id, component, field, a, b}, count}` | G21.6 (desync dumps); useful earlier for replays |
| `sim.perf` | `{}` | per-stage CPU/GPU ms, field cache hit rate, ORCA neighbour stats, pose slots in use, draws | G21.4b (also exported as `profile.*` zones `sim.*`) |
| `lockstep.status` | `{}` | `{peers: [{rtt, delay_turns, last_hash}], stalls, turn}` | G21.6 |

The naming follows #337 (`orders.*`, `selection.*`, `fow.*`,
`sim.record/replay`). `sim.*` extends the existing `sim.play` / `sim.stop`
namespace. `crowd.*` covers movement debugging.

An **MCP skill**, `debug-rts-movement`, in `content/skills/` walks a model
through debugging movement:

- spawn a test scene;
- issue orders;
- enable overlays;
- step ticks;
- query `crowd.agent` for a stuck unit;
- screenshot.

A second skill, `investigate-desync`, walks through replaying, finding the
first mismatching tick and diffing dumps.

## 13. Art direction fit

The owner wants realistic, modern assets that match the vista terrain look
(#338): PBR, modern military, from paid packs (Fab, CGTrader, Megascans),
mostly FBX.

- **Asset needs for G21.5.** Two factions, each with:
  - 3–4 infantry types (skinned, one shared skeleton per faction);
  - 4–5 vehicles (rigid parts);
  - 6–8 buildings;
  - a construction state per building;
  - a destroyed variant or debris per vehicle and building;
  - and, shared between factions: props (sandbags, wrecks), road and wall
    splines (G18) and terrain sets (R26).
- **LOD chains.** Infantry LOD0 at 8–15k triangles, LOD1 3–5k, LOD2 about
  1k. Vehicles LOD0 30–60k, LOD1 10k, LOD2 2–3k. Packs usually ship LODs
  for vehicles. Infantry LODs can come from meshoptimizer simplification at
  cook time (#338's import path; a cook-time step, not a runtime one).
- **Animation.** Per infantry skeleton: idle, walk, run, fire standing,
  fire prone (optional), die ×2, plus a hit reaction. Mixamo-style FBX clips
  retargeted to one skeleton on import. Clips are ACL-compressed as today.
- **Rendering implications.**
  - Realistic units are small on screen from an RTS camera, so **readability
    is a rendering feature.** That means:
    - team colour through per-instance custom data (R23.2.2), tinting
      masked areas;
    - selection rings and health bars;
    - a subtle rim or outline for selected units (a post pass keyed by the
      ID buffer).
  - Hundreds of shadow casters: units cast into the near cascades only
    (`shadow_distance` per unit type, as instanced meshes already allow).
  - TAA and upscaling: small fast units smear, so per-instance motion
    vectors (`InstanceMotion`) must be correct for pose slots and rigid
    parts. G21.4a tests it.
  - Vista terrain and fog of war: the fog term darkens the playable area
    only. The vista beyond it stays lit, which frames the map naturally.
- **Licences.** Paid-pack sources are not redistributable (#338). The
  skirmish's packaged build ships cooked assets only. The public sample
  repository may need CC0 stand-ins for anyone building from source (§18
  Q5).

## 14. Budgets

### 14.1 Benchmarks run for this doc

These are single-file C++ micro-benchmarks, compiled with g++ 13 `-O2` on
this session's container (4 vCPU Intel Xeon at 2.1 GHz, Linux). The sources
are in the PR description. These are **CPU** numbers on a modest server
core; the owner's desktop CPU is faster per core. They are floats for ORCA:
expect fixed point to cost 1–2× more.

| Benchmark | Size | Time |
|---|---|---|
| Flow-field integration (Dial / bucket Dijkstra, 8-connected, integer costs, ~12% walls) plus direction field | 128² / 256² / 512² / 1024² | 1.1 / 3.6 / 12.7 / 59.5 ms (≈ 50 ns per cell) |
| ORCA (RVO2 algorithm, at most 10 neighbours within 4 m, 1 agent per 4 m²), grid build | 1k / 10k / 50k / 100k agents | 0.05 / 0.10 / 0.39 / 0.82 ms |
| ORCA solve, 1 core | same | 0.55 / 6.2 / 39.5 / 83 ms |
| ORCA solve, 4 threads (spawned per call) | same | 0.40 / 2.4 / 12.5 / 28 ms |
| Box select: project and test N points | 1k / 10k / 100k | 0.002 / 0.10 / 1.4 ms |

### 14.2 Per-system budgets

GPU figures are **estimates** from the hardware's published bandwidth until
the named PR measures them:

- RTX 3070: 448 GB/s, about 20 TFLOPS FP32.
- Apple M1: 68 GB/s. M2 and M3: 100 GB/s. M-Pro chips: 150–200 GB/s.

M-series budgets assume the base chip at 1080p with MetalFX or FSR
upscaling, as the vista look already needs.

| System | When | v0.6.0 (2 000 units), RTX 3070 / M-series | Engine target (10 000), RTX 3070 / M-series | How it's measured |
|---|---|---|---|---|
| Sim tick total (CPU, workers) | per tick (20 Hz) | ≤ 3 ms / ≤ 4 ms | ≤ 8 ms / ≤ 10 ms, or ≤ 4 ms with GPU stages | `sim.perf`; G21.0 headless bench |
| Flow fields | per request | 0.5–2 ms per field on a worker; ≤ 8 ms of worker time per tick | same; GPU batch ≤ 1 ms for 64 fields (est.) | §14.1; G21.2c |
| ORCA plus integration | per tick | ~1.5 ms CPU (4 threads) | 2.4–5 ms CPU, or ≤ 0.5 ms / ≤ 1.5 ms GPU (est.) | §14.1; G21.2c |
| Visibility | per tick | ≤ 1 ms CPU (est.) | ≤ 0.3 ms / ≤ 0.6 ms GPU (est.) | G21.3a/c |
| State hash | per tick | < 0.05 ms | < 0.1 ms | G21.0 |
| Interpolation and instance upload | per frame | ≤ 0.3 ms CPU | ≤ 1 ms CPU | G21.4b |
| Crowd pose sampling (ACL) | per frame | ≤ 0.5 ms CPU | ≤ 1 ms CPU | G21.4b |
| Skinning (pose slots plus heroes) | per frame | ≤ 0.3 ms / ≤ 0.8 ms GPU | ≤ 0.6 ms / ≤ 1.5 ms GPU | G21.4b, GPU zones |
| Unit draws (GBuffer plus shadows) | per frame | ≤ 2 ms / ≤ 4 ms GPU | ≤ 4 ms / ≤ 7 ms GPU | G21.4b |
| Fog smoothing, masking, minimap | per frame | ≤ 0.2 ms / ≤ 0.4 ms GPU | same | G21.3b |
| Selection, ID buffer and readback | per frame | ≤ 0.1 ms | ≤ 0.1 ms | G21.1b |

A **perf CI test** (`rts-crowd` benchmark scene: 10 000 units in four armies
crossing a map) reports these zones on every full-tier run, like the existing
`instance_cull_timing_test`. The doc's numbers are replaced with its numbers
when G21.4b lands.

## 15. Staging and estimates

Sizes: S ≈ 1–2 days of worker time, M ≈ 3–5, L ≈ 1–2 weeks, XL = several PRs.

| Step | Contents | Depends on | Size | Risk |
|---|---|---|---|---|
| **A14.4a** | `scene.instantiate_many` (atomic, ≤ 10 000) plus tool and docs | — | S | low |
| **G21.0** Sim core | `engine_sim`: `Fix32`/`Angle16` math and tests; tick scheduler and interpolation (`Phase::sim_tick`, `SimPose`); `SimId` dense storage; sim RNG; `Command` plus scheduler; `Registrar::sim_state` serialisation; per-tick hash; record and replay; **cross-OS golden-hash test**; `units.spawn/query`, `sim.status/step/speed/pause/hash/record/replay`; Lua `sim.*` | — | L | medium: fixed-point ergonomics |
| **G21.0b** Map bake | `*.rtsmap`: movement grid (size classes, costs, integer heights), sectors and portals, bake from terrain and colliders (and the navmesh), stale check, editor button and `rts.map.bake` | G21.0 | M | medium: matching the drawn terrain |
| **G21.1a** Orders | order queue, engine kinds, state machines, shift-queue, formations (shapes, slot assignment), target acquisition; `orders.*` (Lua and MCP) | G21.0, G21.2a for `move` | M | low |
| **G21.1b** Selection | CPU box select, the GPU ID buffer plus click pick (shared with #333 `render.pick`), the visible-rect mode, control groups, interim selection rings, `selection.*` | G21.0; G6.1 for the marquee widget (an interim overlay until then) | M | low |
| **G21.2a** Flow fields (CPU) | portal A\*, Dial integration, direction field, cache, dynamic blockers, `crowd.field.*`, overlay | G21.0b | L | medium |
| **G21.2b** Avoidance (CPU) | fixed-point ORCA, grid obstacles, hold and yield priorities, steering, integration and clamp; scenario suite; `crowd.agent` | G21.2a | L | **high**: fixed-point ORCA robustness in jams |
| **G21.3a** Fog logic | visibility counts, line of sight, explored, reveal, queries (Lua and MCP), CPU | G21.0b | M | low |
| **G21.3b** Fog rendering | fog texture, smoothing, terrain masking, enemy cull in the instance cull, ghosts, minimap image | G21.3a | M | low |
| **G21.4a** Pose instancing | skinning into the render graph; batched dispatch; pose slots; skinned instanced draws through the GPU cull (lifts `never_cull`); rigid-part instancing for vehicles; motion vectors | — (parallel with G21.0) | L | **high**: touches the skinning, cull and velocity paths |
| **G21.4b** Animation tiers and perf | hero, crowd and far tiers; buckets; transition slots; `rts-crowd` bench scene; perf CI; `sim.perf` | G21.4a, G21.2b | M | medium |
| **G21.2c / G21.3c** GPU sim stages | `SimUpload`/`SimReadback`, pipelined phase B; GPU spatial grid, flow-field batch, ORCA, visibility, each bit-identical to the CPU in tests; `sim.gpu` setting | G21.2b, G21.3a | L | **high**: pipelining, driver integer correctness, MoltenVK `int64` |
| **A14.4b** Debug overlays | `debug.overlay` layers drawn into the frame (shares #277's overlay pass) | #277, G21.2a | M | low |
| **G21.5** Skirmish | game repo or module: factions, combat, economy, production, AI (BT per AI player), UI on G6.1, assets (#338), audio, packaging; several PRs | G21.1–G21.4b, G6.1, #338 | XL | **high**: content and art volume |
| **G21.6** Lockstep | relay host, turns, adaptive delay, stalls, desync detection and dumps, `sim.diff`, `lockstep.status`, lobby on G6.1 | G21.0 (and every system staying deterministic) | L | medium (the golden-hash test de-risks it from day one) |

**Proposed order toward v0.6.0.** Blocks start during v0.5.0, alongside
G6.1, per #325.

```mermaid
flowchart LR
  A14a[A14.4a instantiate_many] --> G0
  G0[G21.0 sim core] --> G0b[G21.0b map bake]
  G0b --> G2a[G21.2a flow fields]
  G2a --> G1a[G21.1a orders]
  G0 --> G1b[G21.1b selection]
  G2a --> G2b[G21.2b ORCA]
  G0b --> G3a[G21.3a fog logic] --> G3b[G21.3b fog render]
  G4a[G21.4a pose instancing] --> G4b[G21.4b anim tiers + perf]
  G2b --> G4b
  G2b --> G2c[G21.2c/3c GPU stages]
  G3a --> G2c
  G1a & G1b & G3b & G4b --> G5[G21.5 skirmish]
  G61[G6.1 UI] --> G5
  I338[#338 FBX + licences] --> G5
  G0 --> G6[G21.6 lockstep]
```

**Parallelism.** G21.0 and G21.4a are independent and can run in parallel
from the start. G21.1b can follow G21.0 while G21.2a is in progress.
G21.2c (GPU stages) is **not on v0.6.0's critical path**: the skirmish's
2 000 units fit the CPU budget. It still lands for v0.6.0 as the engine
target and the owner's "heavy work on the GPU" direction, and the decision
on its timing is in §18 Q1.

G21.6 is after v0.6.0, but its prerequisites (§9.5) are in G21.0, and the
golden-hash test guards them on every PR from then on.

## 16. Alternatives considered

| Alternative | Why not (recommendation) |
|---|---|
| **Float sim with `det_math`-style care** | Works on the CPU across three compilers (proven by the golden tests), but GPU floats are not reproducible, so no GPU sim stage could ever join lockstep. Fixed point keeps both doors open. **Fixed point.** |
| **GPU-authoritative sim (all on GPU, CPU reads results)** | Headless servers, CI and replays need a GPU; a driver bug becomes a desync with no reference; debugging is harder. **CPU spec, GPU accelerator (D3).** |
| **Extend `nav_agent` and Detour crowd** | Float, variable-dt, per-agent corridors, 6 neighbours: built for tens to hundreds of characters. Keep it for non-RTS games. **New grid movement.** |
| **Continuum crowds** | Per-goal dynamic potential solves each step; fluid-like, with weak individual control. Possible later as a "crowd scene" mode on the same grid. **ORCA.** |
| **Navmesh flow fields (fields over navmesh polygons)** | Exists in literature and fits big open maps, but loses the shared grid with fog, placement and influence maps, and polygon fields are harder to make bit-exact on the GPU. **Grid.** |
| **VAT for crowds** | Memory blows up for realistic LOD0 meshes (§8.1), there are no blends, and the bone-texture variant breaks the compute-skinning rule. Could still serve the far tier if pose instancing proves insufficient. **Pose instancing.** |
| **Impostors for units in v0.6.0** | The RTS camera range does not need them, and animated impostors are costly to bake. Revisit with "zoom to whole map". **Not now.** |
| **Client-server (the existing G4 model) for RTS** | Bandwidth scales with units (thousands moving every tick). Lockstep's command stream does not. **Lockstep.** |
| **Rollback on top of lockstep** | RTS input latency of 200–300 ms is accepted by players. Rollback means re-simulating thousands of units several times per frame. **Not needed.** |
| **Per-unit BTs** | Today's BT ticks every slice and re-parses per entity. Unit behaviour is a fixed order state machine in C++. BTs are for AI players. **State machines per unit, BT per AI player.** |
| **GPU flow fields always (not only batches)** | Single-field latency matters more than throughput, and the CPU computes a typical corridor in 0.5–2 ms (measured). **CPU per request, GPU for batches.** |

## 17. Risks

| Risk | Impact | Mitigation |
|---|---|---|
| Fixed-point ORCA misbehaves in dense jams (overflow, degenerate LP) | Units stuck or jittering | Q16.16 with `int64` products; scenario suite (bottlenecks, crossing armies, circle swap) checked against float RVO2 trajectories within tolerance; overflow checks in debug builds |
| A determinism leak (uninitialised memory, unordered iteration, a float slips in) | Desyncs late in G21.6 | Golden-hash CI on three OSes from G21.0; headless-vs-rendered hash test; the sim-rules lint; per-stage hashes in debug builds |
| GPU integer kernel differs from the CPU (driver bug, MoltenVK `int64`) | Desync or wrong behaviour | Equality tests per stage on every CI GPU (lavapipe, macOS paravirtual), with M-series hardware runs reported; the runtime `sim.gpu = off`; GPU stages are optional |
| Pipelined GPU stages stall the sim on slow frames | Hitches at low frame rates | Phase B waits only when the readback is late; a per-stage CPU fallback when the frame time is over 2 tick windows (it is bit-identical) |
| Pose instancing looks synchronised | Visible "marching" | 8–16 buckets per clip, per-unit playback-rate variation of ±5% inside the bucket's clip (a presentation-only speed, sampled into the bucket choice), and mixed idle variants |
| Skinned instancing breaks motion vectors or shadows | TAA ghosting, missing shadows | G21.4a tests motion vectors for pose slots; shadows use the same cull views; CI screenshots of the `rts-crowd` scene |
| Bake and rendered terrain disagree | Units float, or walk through visible rock | Bake from the CPU heights the physics uses; record the source hash; stale-bake warning; a debug overlay of the passability grid |
| Content volume for realistic factions | G21.5 slips | Engine blocks are testable with stand-in assets; asset selection starts early with #338; the scope of factions and unit counts is the owner's call (§18 Q5) |
| G6.1 UI is late | No playable skirmish | Interim overlays for marquee, rings and a debug minimap; G21.5 UI PRs come last |

## 18. Open questions for the owner

Each has a recommendation; nothing here changes ROADMAP scope until the
owner decides.

1. **Do the GPU sim stages (G21.2c/G21.3c) ship in v0.6.0?** They make
   10 000 to 50 000 units possible, but the 2 000-unit skirmish does not
   need them. **Recommendation:** build the CPU path first (G21.0–G21.3a),
   start G21.2c as soon as G21.2b is green, and ship v0.6.0 with GPU stages
   on by default only if the equality tests pass on all three OSes; otherwise
   ship them off by default.
2. **Deterministic game rules: C++ module, or Lua under a determinism
   sandbox?** Lua 5.4 doubles are deterministic with contraction off and a
   `det`-math library, but the risk of a leak is higher and the cost per unit
   higher. **Recommendation:** combat, economy and production in the game's
   C++ module; Lua for AI and missions, which act through commands (§10.3).
3. **Fixed point instead of floats in the sim** (D2). It costs ergonomics in
   every sim formula, and it is what makes D3 (GPU stages usable in
   lockstep) possible. **Recommendation:** fixed point.
4. **Sim tick rate: 20 Hz?** Higher (30 Hz) gives snappier single-player
   response and costs 1.5× the sim work; lower (10–15 Hz) is cheaper and
   looks fine with interpolation. **Recommendation:** 20 Hz.
5. **Skirmish scope and art:**
   - two factions with about 8 unit types each, plus 6–8 buildings each;
   - paid modern-military packs per #338;
   - whether the public sample repository ships with CC0 stand-ins.
   **Recommendation:** two factions, about 6 unit types each (4 infantry or
   vehicle types plus 2 support) for v0.6.0. CC0 stand-ins in the public
   repository; the paid art goes only into packaged builds.
6. **Replays: spectator-perfect, or simulation-only?** Recording selection
   and camera makes a replay show what the player saw. It costs a little
   more log. **Recommendation:** simulation-only in G21.0; camera and
   selection tracks later if wanted.
7. **Scope change: G21.0 (sim core) and G21.0b (map bake) as explicit
   sub-items.** They are prerequisites for every other G21 item and for
   lockstep's "no retrofit" rule (§9.5). **Recommendation:** add them to the
   ROADMAP as G21.0 and G21.0b; the orchestrator does it when the owner
   agrees.
8. **Skinned instancing for all games** (§8.4). G21.4a lifts `never_cull`
   for skinned meshes engine-wide, which changes a renderer contract.
   **Recommendation:** yes, as part of G21.4a, with its own tests.
9. **Map size.** Is 1 km² the right skirmish size, and are 4 km² maps
   needed later? It sets the grid and fog resolutions. **Recommendation:**
   1 km² for v0.6.0, with the design sized for 4 km².

## 19. Tests (summary)

- **Unit (CPU, `tests/sim/`):**
  - fixed-point math (exhaustive over ranges for `isqrt`, the trig tables
    and CORDIC);
  - commands and the scheduler;
  - order state machines;
  - formation assignment;
  - portal A\*;
  - Dial against a reference Dijkstra;
  - ORCA scenario suite;
  - visibility against brute force;
  - hashing, serialisation round trip, record and replay.
- **Determinism:**
  - the cross-OS golden hash of a headless AI-vs-AI match;
  - headless vs rendered with random frame times;
  - a replay matches the recorded per-turn hash;
  - the sim-rules lint.
- **GPU (`tests/render/`, skip without a device):**
  - flow-field batch, ORCA, visibility and spatial grid each equal to the
    CPU bit for bit;
  - pose instancing draws the same image as per-unit skinning at bucket
    0;
  - the fog cull hides enemy instances;
  - the ID buffer picks the right unit.
- **Remote and MCP:** every method in §12 has handler tests (bad parameters
  name the field) and quat-mcp group tests (`POLICIES`).
- **CI screenshots:** `rts-crowd` (10 000 units, overlays off and on) and
  `rts-fog`.

## References

Papers, talks and articles are in [`docs/reading/README.md`](../reading/README.md)
under "RTS: simulation, movement, fog of war and crowds". The main ones:

- Bettner & Terrano, *1500 Archers on a 28.8* (GDC 2001);
- Fiedler, *Floating Point Determinism* and *Deterministic Lockstep*;
- Emerson, *Crowd Pathfinding and Steering Using Flow Field Tiles*
  (Game AI Pro, 2013);
- van den Berg et al., *Reciprocal n-Body Collision Avoidance* (ISRR 2009)
  and RVO2;
- Treuille et al., *Continuum Crowds* (SIGGRAPH 2006);
- Guy et al., *ClearPath* (SCA 2009);
- Jeong & Whitaker, *A Fast Iterative Method for Eikonal Equations* (2008);
- Pottinger, *Coordinated Unit Movement* (1999);
- Reynolds, *Steering Behaviors for Autonomous Characters* (GDC 1999);
- Riot Games, *A Story of Fog and War* (technology blog);
- Dudash, *Animated Crowd Rendering* (GPU Gems 3, 2007);
- Brucks, *Octahedral Impostors* (2018);
- the s2client-proto documentation.
