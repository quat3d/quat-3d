//! Entity queries (ROADMAP A14.2, issue #326): `scene_query` finds entities
//! by component set, field predicates and position. Descriptions live in
//! `content/tools/<tool>.md`; the engine method is documented in
//! docs/remote-control.md ("Entity queries").

use rmcp::handler::server::wrapper::Parameters;
use rmcp::model::CallToolResult;
use rmcp::{tool, tool_router};

use super::QuatServer;
use super::results::to_params;
use crate::params::SceneQueryParams;

#[tool_router(router = query_tools, vis = "pub(super)")]
impl QuatServer {
    #[doc = include_str!("../../content/tools/scene_query.md")]
    #[tool]
    async fn scene_query(&self, params: Parameters<SceneQueryParams>) -> CallToolResult {
        self.run("scene.query", Some(to_params(&params.0))).await
    }
}

// ---- policy (annotations, icons, outputs, confirmation: super::policy) ----

use super::icons::Group::Scene;
use super::policy::{Policy, read};

/// The policy row of every tool in this group.
pub(super) const POLICIES: &[Policy] = &[read("scene_query", "Query entities", Scene).large()];
