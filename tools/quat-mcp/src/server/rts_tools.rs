//! Deterministic-simulation tools (ROADMAP G21.0, A14.4; docs/design/rts.md
//! §12): units, ticks, state hashes, record and replay. Descriptions live in
//! `content/tools/<tool>.md`; the engine methods are documented in
//! docs/remote-control.md ("Simulation"). `sim_play` / `sim_stop` (play mode)
//! stay in `sim_tools`.

use rmcp::handler::server::wrapper::Parameters;
use rmcp::model::CallToolResult;
use rmcp::{tool, tool_router};

use super::QuatServer;
use super::results::to_params;
use crate::params::{
    RtsMapBakeParams, RtsMapJobParams, RtsMapStatusParams, SimHashParams, SimPauseParams, SimRecordParams, SimReplayParams, SimSpeedParams, SimStepParams,
    UnitsQueryParams, UnitsSpawnParams,
};

#[tool_router(router = rts_tools, vis = "pub(super)")]
impl QuatServer {
    #[doc = include_str!("../../content/tools/rts_map_bake.md")]
    #[tool]
    async fn rts_map_bake(&self, params: Parameters<RtsMapBakeParams>) -> CallToolResult {
        self.run("rts.map.bake", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/rts_map_job.md")]
    #[tool]
    async fn rts_map_job(&self, params: Parameters<RtsMapJobParams>) -> CallToolResult {
        self.run("rts.map.job", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/rts_map_cancel.md")]
    #[tool]
    async fn rts_map_cancel(&self, params: Parameters<RtsMapJobParams>) -> CallToolResult {
        self.run("rts.map.cancel", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/rts_map_status.md")]
    #[tool]
    async fn rts_map_status(&self, params: Parameters<RtsMapStatusParams>) -> CallToolResult {
        self.run_long("rts.map.status", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/sim_status.md")]
    #[tool]
    async fn sim_status(&self) -> CallToolResult {
        self.run("sim.status", None).await
    }

    #[doc = include_str!("../../content/tools/sim_step.md")]
    #[tool]
    async fn sim_step(&self, params: Parameters<SimStepParams>) -> CallToolResult {
        self.run("sim.step", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/sim_speed.md")]
    #[tool]
    async fn sim_speed(&self, params: Parameters<SimSpeedParams>) -> CallToolResult {
        self.run("sim.speed", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/sim_pause.md")]
    #[tool]
    async fn sim_pause(&self, params: Parameters<SimPauseParams>) -> CallToolResult {
        self.run("sim.pause", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/sim_hash.md")]
    #[tool]
    async fn sim_hash(&self, params: Parameters<SimHashParams>) -> CallToolResult {
        self.run("sim.hash", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/sim_record.md")]
    #[tool]
    async fn sim_record(&self, params: Parameters<SimRecordParams>) -> CallToolResult {
        self.run("sim.record", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/sim_replay.md")]
    #[tool]
    async fn sim_replay(&self, params: Parameters<SimReplayParams>) -> CallToolResult {
        self.run_long("sim.replay", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/units_spawn.md")]
    #[tool]
    async fn units_spawn(&self, params: Parameters<UnitsSpawnParams>) -> CallToolResult {
        self.run("units.spawn", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/units_query.md")]
    #[tool]
    async fn units_query(&self, params: Parameters<UnitsQueryParams>) -> CallToolResult {
        self.run("units.query", Some(to_params(&params.0))).await
    }
}

// ---- policy (annotations, icons, outputs, confirmation: super::policy) ----

use super::icons::Group::Sim;
use super::policy::{Policy, destroy, read, write};

/// The policy row of every tool in this group.
pub(super) const POLICIES: &[Policy] = &[
    destroy("rts_map_bake", "Bake RTS map", Sim, true),
    read("rts_map_job", "RTS map bake job", Sim),
    write("rts_map_cancel", "Cancel RTS map bake", Sim, true),
    read("rts_map_status", "RTS map status", Sim),
    read("sim_status", "Simulation status", Sim),
    write("sim_step", "Step simulation ticks", Sim, false),
    write("sim_speed", "Set simulation speed", Sim, true),
    write("sim_pause", "Pause simulation", Sim, true),
    read("sim_hash", "Simulation state hashes", Sim),
    destroy("sim_record", "Record simulation replay", Sim, false),
    destroy("sim_replay", "Replay simulation", Sim, false),
    write("units_spawn", "Spawn simulation units", Sim, false),
    read("units_query", "Query simulation units", Sim).large(),
];
