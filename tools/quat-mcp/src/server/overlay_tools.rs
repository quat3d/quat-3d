//! Debug overlay tools (ROADMAP A14.1/A14.2, issue #277): the collider,
//! navmesh, skeleton and patrol-route overlays the renderer draws over the
//! frame (and into `screenshot`), and the same geometry as data.
//! Descriptions live in `content/tools/<tool>.md`; the engine methods are
//! documented in docs/remote-control.md ("Debug overlays").

use rmcp::handler::server::wrapper::Parameters;
use rmcp::model::CallToolResult;
use rmcp::{tool, tool_router};

use super::QuatServer;
use super::results::to_params;
use crate::params::{DebugOverlaysParams, DebugShapesParams};

#[tool_router(router = overlay_tools, vis = "pub(super)")]
impl QuatServer {
    #[doc = include_str!("../../content/tools/debug_overlays.md")]
    #[tool]
    async fn debug_overlays(&self, params: Parameters<DebugOverlaysParams>) -> CallToolResult {
        self.run("debug.overlays", Some(to_params(&params.0)))
            .await
    }

    #[doc = include_str!("../../content/tools/debug_shapes.md")]
    #[tool]
    async fn debug_shapes(&self, params: Parameters<DebugShapesParams>) -> CallToolResult {
        self.run("debug.shapes", Some(to_params(&params.0))).await
    }
}

// ---- policy (annotations, icons, outputs, confirmation: super::policy) ----

use super::icons::Group::Debug;
use super::policy::{Policy, read, write};

/// The policy row of every tool in this group.
pub(super) const POLICIES: &[Policy] = &[
    // Toggles what is drawn over the frame; the scene is untouched.
    write("debug_overlays", "Debug overlays", Debug, true),
    read("debug_shapes", "Debug shapes", Debug).large(),
];
