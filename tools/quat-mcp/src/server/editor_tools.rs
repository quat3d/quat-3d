//! Editor tools (issue #279): read and set the selection of the editor a
//! person is using, so a model and the person can point at the same entity.
//! Editor builds only. Descriptions live in `content/tools/<tool>.md`.

use rmcp::handler::server::wrapper::Parameters;
use rmcp::model::CallToolResult;
use rmcp::{tool, tool_router};

use super::QuatServer;
use super::results::to_params;
use crate::params::EditorSelectParams;

#[tool_router(router = editor_tools, vis = "pub(super)")]
impl QuatServer {
    #[doc = include_str!("../../content/tools/editor_selection.md")]
    #[tool]
    async fn editor_selection(&self) -> CallToolResult {
        self.run("editor.selection.get", None).await
    }

    #[doc = include_str!("../../content/tools/editor_select.md")]
    #[tool]
    async fn editor_select(&self, params: Parameters<EditorSelectParams>) -> CallToolResult {
        self.run("editor.select", Some(to_params(&params.0))).await
    }
}

// ---- policy (annotations, icons, outputs, confirmation: super::policy) ----

use super::icons::Group::Scene;
use super::policy::{Policy, read, write};

/// The policy row of every tool in this group.
pub(super) const POLICIES: &[Policy] = &[
    read("editor_selection", "Editor selection", Scene),
    // Changes what the person at the editor has selected (and, with frame,
    // their viewport camera).
    write("editor_select", "Select in editor", Scene, true),
];
