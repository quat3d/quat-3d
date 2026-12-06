//! Inputs of the deterministic-simulation tools (`sim_status` .. `sim_replay`,
//! `units_spawn`, `units_query`; docs/remote-control.md "Simulation",
//! docs/design/rts.md §12). Positions are on the ground plane: `[x, z]` in
//! world metres.

use schemars::JsonSchema;
use serde::{Deserialize, Serialize};

#[derive(Debug, Clone, Default, PartialEq, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct SimStepParams {
    /// Ticks to run now, 1..1000 (default 1). A tick is 1/`tick_hz` seconds of game time (50 ms at 20 Hz).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub ticks: Option<u32>,
}

#[derive(Debug, Clone, PartialEq, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct SimSpeedParams {
    /// Game speed, 1/16..16 (1 = real time, 2 = twice as fast). Ticks keep their length; more of them run per second.
    pub factor: f64,
}

#[derive(Debug, Clone, PartialEq, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct SimPauseParams {
    /// true stops the ticks (`sim_step` still runs them one by one); false resumes.
    pub paused: bool,
}

#[derive(Debug, Clone, Default, PartialEq, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct SimHashParams {
    /// One tick's hash (default: the current tick). The engine keeps the last 1000 ticks.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub tick: Option<u32>,
    /// `[first, last]` ticks (inclusive, at most 1000); instead of `tick`.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub range: Option<[u32; 2]>,
}

/// What `sim_record` does.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, JsonSchema)]
#[serde(rename_all = "snake_case")]
pub enum RecordOp {
    /// Start recording from the current tick.
    Start,
    /// Stop and write the replay to `path`.
    Stop,
}

#[derive(Debug, Clone, PartialEq, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct SimRecordParams {
    /// "start" or "stop".
    pub op: RecordOp,
    /// With "stop": where to write the replay, relative to the project root (e.g. "replays/bug.qreplay").
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub path: Option<String>,
}

/// How `sim_replay` plays a file.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, JsonSchema)]
#[serde(rename_all = "snake_case")]
pub enum ReplayMode {
    /// Simulate the whole replay now and report (default).
    Run,
    /// Load it and let the frame loop play it at the simulation's speed.
    Play,
}

#[derive(Debug, Clone, PartialEq, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct SimReplayParams {
    /// The replay file, relative to the project root.
    pub path: String,
    /// Stop at this tick instead of the replay's end ("run" mode).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub until_tick: Option<u32>,
    /// Stop at the first tick whose state hash differs from the recording (default true). false runs to the end and still reports the first mismatch.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub verify: Option<bool>,
    /// "run" (default) or "play".
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub mode: Option<ReplayMode>,
}

/// A grid of spawn positions on the ground plane.
#[derive(Debug, Clone, PartialEq, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct SpawnGrid {
    /// The first unit's position `[x, z]`; the grid grows toward +x (columns) and +z (rows).
    pub origin: [f64; 2],
    /// Columns, 1..10000.
    pub cols: u32,
    /// Rows, 1..10000 (cols * rows at most 10000).
    pub rows: u32,
    /// Metres between neighbours (default 2).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub spacing: Option<f64>,
}

#[derive(Debug, Clone, PartialEq, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct UnitsSpawnParams {
    /// Unit definition name (1..128 characters), e.g. `"rifle_squad"`.
    pub def: String,
    /// Team 0..255 (who is friend or foe).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub team: Option<u32>,
    /// Owning player slot 0..255 (who may command the units); also the command's issuer.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub player: Option<u32>,
    /// Positions `[[x, z], ...]` (1..10000, each coordinate within ±16000 m). Give this or `grid`.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub positions: Option<Vec<[f64; 2]>>,
    /// A grid of positions instead of `positions`.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub grid: Option<SpawnGrid>,
    /// Facing in degrees from +X toward +Z (default 0: facing +X).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub facing_deg: Option<f64>,
    /// Unit radius in metres, 0.01..1000 (default 0.5).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub radius: Option<f64>,
}

/// A circle on the ground plane.
#[derive(Debug, Clone, PartialEq, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct QueryCircle {
    /// Centre `[x, z]`.
    pub center: [f64; 2],
    /// Radius in metres.
    pub radius: f64,
}

/// Where units must be: give exactly one of `rect` or `circle`.
#[derive(Debug, Clone, Default, PartialEq, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct QueryRegion {
    /// `[x0, z0, x1, z1]` corners (inclusive, any order).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub rect: Option<[f64; 4]>,
    /// A circle.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub circle: Option<QueryCircle>,
}

#[derive(Debug, Clone, Default, PartialEq, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct UnitsQueryParams {
    /// Only this team.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub team: Option<u32>,
    /// Only units owned by this player slot.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub player: Option<u32>,
    /// Only this unit definition.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub def: Option<String>,
    /// Only these sim ids (at most 10000).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub ids: Option<Vec<u32>>,
    /// Only units inside this region.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub region: Option<QueryRegion>,
    /// Page cursor: only sim ids after this one (pass the previous result's `next_after`).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub after: Option<u32>,
    /// At most this many units in the result, 1..10000 (default 1000).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub limit: Option<u32>,
}

#[derive(Debug, Clone, PartialEq, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct RtsMapBakeParams {
    /// Where to write the map, relative to the project root and ending in `.rtsmap` (e.g. `"maps/skirmish.rtsmap"`). An existing file is replaced.
    pub path: String,
    /// The map's minimum corner `[x, z]` in world metres (rounded down to a whole metre). Default: the terrain's.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub origin: Option<[f64; 2]>,
    /// The map's size `[width, height]` in 1 m cells, each 1..4096. Default: the terrain's extent. A scene without terrain needs `origin` and `size`.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub size: Option<[u32; 2]>,
    /// true marks cells outside the baked navmesh unwalkable, so the grid and the navmesh agree (needs `nav_bake` first; default false).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub navmesh: Option<bool>,
    /// The four size classes' radii in centimetres (default `[50, 150, 300, 600]`: infantry, light vehicle, heavy, one for the game).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub radii_cm: Option<[u32; 4]>,
    /// Cells steeper than this are impassable: height difference to a neighbour in centimetres per metre (default 119, about 50 degrees).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub max_slope_cm_per_m: Option<u32>,
    /// true starts the bake without blocking the frame and returns `{job}` at once; follow it with `rts_map_job` (default false: the call returns when the file is written).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub r#async: Option<bool>,
}

#[derive(Debug, Clone, PartialEq, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct RtsMapStatusParams {
    /// The map file, relative to the project root.
    pub path: String,
    /// true runs the check without blocking the frame and returns `{job}` at once; follow it with `rts_map_job` (default false).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub r#async: Option<bool>,
}

#[derive(Debug, Clone, Default, PartialEq, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct RtsMapJobParams {
    /// The job's id, from `rts_map_bake` / `rts_map_status` with `async: true`. Omit to list the jobs.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub id: Option<u32>,
    /// true stops the job first (a running bake stops at its next check).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub cancel: Option<bool>,
}
