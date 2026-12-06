//! Undo-history tools (ROADMAP E1.3): take back (or redo) scene edits, the
//! person's and your own, and read the history. Descriptions live in
//! `content/tools/<tool>.md`.

use rmcp::handler::server::wrapper::Parameters;
use rmcp::model::CallToolResult;
use rmcp::{tool, tool_router};

use super::QuatServer;
use super::results::to_params;
use crate::params::{EditHistoryParams, EditStepsParams};

#[tool_router(router = edit_tools, vis = "pub(super)")]
impl QuatServer {
    #[doc = include_str!("../../content/tools/edit_undo.md")]
    #[tool]
    async fn edit_undo(&self, params: Parameters<EditStepsParams>) -> CallToolResult {
        self.run("edit.undo", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/edit_redo.md")]
    #[tool]
    async fn edit_redo(&self, params: Parameters<EditStepsParams>) -> CallToolResult {
        self.run("edit.redo", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/edit_history.md")]
    #[tool]
    async fn edit_history(&self, params: Parameters<EditHistoryParams>) -> CallToolResult {
        self.run("edit.history", Some(to_params(&params.0))).await
    }
}

// ---- policy (annotations, icons, outputs, confirmation: super::policy) ----

use super::icons::Group::Scene;
use super::policy::{Policy, read, write};

/// The policy row of every tool in this group.
pub(super) const POLICIES: &[Policy] = &[
    // Undo changes the scene, and what the person at the editor sees; it is
    // not destructive in the sense of losing the history (redo restores it).
    write("edit_undo", "Undo", Scene, false),
    write("edit_redo", "Redo", Scene, false),
    read("edit_history", "Edit history", Scene),
];
