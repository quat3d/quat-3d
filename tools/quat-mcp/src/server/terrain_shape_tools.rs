//! Terrain shape tools (ROADMAP R27.1): read and edit the terrain's synthesis
//! parameters (classic or vista: relief, ridge sharpness, erosion, world
//! seed). Descriptions live in `content/tools/<tool>.md`; the engine methods
//! are documented in docs/remote-control.md ("Terrain shape").

use rmcp::handler::server::wrapper::Parameters;
use rmcp::model::CallToolResult;
use rmcp::{tool, tool_router};

use super::QuatServer;
use super::results::{invalid_input, to_params};
use crate::params::{TerrainGetParams, TerrainSetParams};

#[tool_router(router = terrain_shape_tools, vis = "pub(super)")]
impl QuatServer {
    #[doc = include_str!("../../content/tools/terrain_get.md")]
    #[tool]
    async fn terrain_get(&self, params: Parameters<TerrainGetParams>) -> CallToolResult {
        self.run("terrain.get", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/terrain_set.md")]
    #[tool]
    async fn terrain_set(&self, params: Parameters<TerrainSetParams>) -> CallToolResult {
        if params.0.fields.is_empty() {
            return invalid_input(
                "terrain_set: nothing to change; give at least one field, e.g. \
                 {\"fields\": {\"synthesis\": \"vista\", \"relief\": 2500}}.",
            );
        }
        self.run("terrain.set", Some(to_params(&params.0))).await
    }
}

// ---- policy (annotations, icons, outputs, confirmation: super::policy) ----

use super::icons::Group::World;
use super::policy::{Policy, read, write};

/// The policy row of every tool in this group.
pub(super) const POLICIES: &[Policy] = &[
    read("terrain_get", "Read terrain shape", World),
    write("terrain_set", "Set terrain shape", World, true),
];
