//! Ocean tools (ROADMAP R16.1, R16.2, R16.3): the FFT ocean's sea state,
//! look and buoyancy, the water height buoyancy floats on, the waves'
//! orbital velocity, and what the water does to a floating body. Descriptions live in
//! `content/tools/<tool>.md`; the engine methods are documented in
//! docs/remote-control.md ("Ocean").

use rmcp::handler::server::wrapper::Parameters;
use rmcp::model::CallToolResult;
use rmcp::{tool, tool_router};

use super::QuatServer;
use super::results::{invalid_input, to_params};
use crate::params::{EntityParams, OceanGetParams, OceanHeightParams, OceanSetParams};

#[tool_router(router = ocean_tools, vis = "pub(super)")]
impl QuatServer {
    #[doc = include_str!("../../content/tools/ocean_get.md")]
    #[tool]
    async fn ocean_get(&self, params: Parameters<OceanGetParams>) -> CallToolResult {
        self.run("ocean.get", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/ocean_set.md")]
    #[tool]
    async fn ocean_set(&self, params: Parameters<OceanSetParams>) -> CallToolResult {
        self.run("ocean.set", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/ocean_height.md")]
    #[tool]
    async fn ocean_height(&self, params: Parameters<OceanHeightParams>) -> CallToolResult {
        let p = &params.0;
        let single = p.x.is_some() || p.z.is_some();
        if single == p.points.is_some() {
            return invalid_input("ocean_height: give either x and z, or points.");
        }
        if single && (p.x.is_none() || p.z.is_none()) {
            return invalid_input("ocean_height: give both x and z.");
        }
        self.run("ocean.height", Some(to_params(p))).await
    }

    #[doc = include_str!("../../content/tools/ocean_velocity.md")]
    #[tool]
    async fn ocean_velocity(&self, params: Parameters<OceanHeightParams>) -> CallToolResult {
        let p = &params.0;
        let single = p.x.is_some() || p.z.is_some();
        if single == p.points.is_some() {
            return invalid_input("ocean_velocity: give either x and z, or points.");
        }
        if single && (p.x.is_none() || p.z.is_none()) {
            return invalid_input("ocean_velocity: give both x and z.");
        }
        self.run("ocean.velocity", Some(to_params(p))).await
    }

    #[doc = include_str!("../../content/tools/ocean_buoyancy.md")]
    #[tool]
    async fn ocean_buoyancy(&self, params: Parameters<EntityParams>) -> CallToolResult {
        self.run("ocean.buoyancy", Some(to_params(&params.0))).await
    }
}

// ---- policy (annotations, icons, outputs, confirmation: super::policy) ----

use super::icons::Group::World;
use super::policy::{Policy, read, write};

/// The policy row of every tool in this group.
pub(super) const POLICIES: &[Policy] = &[
    read("ocean_get", "Read ocean", World),
    // Creates or edits the scene's one ocean; every field can be set back.
    write("ocean_set", "Set ocean", World, true),
    read("ocean_height", "Sample water height", World),
    read("ocean_velocity", "Sample water velocity", World),
    read("ocean_buoyancy", "Read buoyancy", World),
];
