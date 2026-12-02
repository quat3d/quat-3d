//! Project authoring (ROADMAP A14.3, issue #335): the project's input action
//! map, game.json and data files under assets/data/. Descriptions live in
//! `content/tools/<tool>.md`; the engine methods are documented in
//! docs/remote-control.md ("Project authoring").

use rmcp::handler::server::wrapper::Parameters;
use rmcp::model::CallToolResult;
use rmcp::{tool, tool_router};
use serde_json::Value;

use super::QuatServer;
use super::results::{invalid_input, to_params};
use crate::params::{
    AssetReadTextParams, AssetWriteTextParams, InputDefineParams, InputRemoveParams, ProjectSetParams,
};

#[tool_router(router = authoring_tools, vis = "pub(super)")]
impl QuatServer {
    #[doc = include_str!("../../content/tools/input_define.md")]
    #[tool]
    async fn input_define(&self, params: Parameters<InputDefineParams>) -> CallToolResult {
        self.run("input.define", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/input_remove.md")]
    #[tool]
    async fn input_remove(&self, params: Parameters<InputRemoveParams>) -> CallToolResult {
        self.run("input.remove", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/project_set.md")]
    #[tool]
    async fn project_set(&self, params: Parameters<ProjectSetParams>) -> CallToolResult {
        if params.0.0.is_empty() {
            return invalid_input(
                "project_set: give the game.json fields to change, e.g. {\"version\": \"1.1.0\"}.",
            );
        }
        self.run("project.set", Some(Value::Object(params.0.0)))
            .await
    }

    #[doc = include_str!("../../content/tools/asset_read_text.md")]
    #[tool]
    async fn asset_read_text(&self, params: Parameters<AssetReadTextParams>) -> CallToolResult {
        self.run("asset.read_text", Some(to_params(&params.0)))
            .await
    }

    #[doc = include_str!("../../content/tools/asset_write_text.md")]
    #[tool]
    async fn asset_write_text(&self, params: Parameters<AssetWriteTextParams>) -> CallToolResult {
        self.run("asset.write_text", Some(to_params(&params.0)))
            .await
    }
}

// ---- policy (annotations, icons, outputs, confirmation: super::policy) ----

use super::icons::Group::Project;
use super::policy::{Policy, destroy, read, write};

/// The policy row of every tool in this group.
pub(super) const POLICIES: &[Policy] = &[
    write("input_define", "Define input action", Project, true),
    destroy("input_remove", "Remove input action", Project, true),
    // Rewrites game.json in canonical form (formatting and key order of the
    // owner's file are lost): asks first.
    destroy("project_set", "Edit game.json", Project, true)
        .confirm(include_str!("../../content/confirm/project_set.md")),
    read("asset_read_text", "Read data file", Project),
    destroy("asset_write_text", "Write data file", Project, true),
];
