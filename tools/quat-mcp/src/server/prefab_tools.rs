//! Prefab tools (ROADMAP E3.1, docs/design/prefabs.md §8): read a prefab document or its resolved
//! node list, and derive a variant. Descriptions live in `content/tools/<tool>.md`; the engine
//! methods are documented in docs/remote-control.md ("Prefabs").

use rmcp::handler::server::wrapper::Parameters;
use rmcp::model::CallToolResult;
use rmcp::{tool, tool_router};

use super::QuatServer;
use super::results::to_params;
use crate::params::{PrefabCreateVariantParams, PrefabReadParams};

#[tool_router(router = prefab_tools, vis = "pub(super)")]
impl QuatServer {
    #[doc = include_str!("../../content/tools/prefab_read.md")]
    #[tool]
    async fn prefab_read(&self, params: Parameters<PrefabReadParams>) -> CallToolResult {
        self.run("prefab.read", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/prefab_create_variant.md")]
    #[tool]
    async fn prefab_create_variant(
        &self,
        params: Parameters<PrefabCreateVariantParams>,
    ) -> CallToolResult {
        self.run("prefab.create_variant", Some(to_params(&params.0)))
            .await
    }
}

// ---- policy (annotations, icons, outputs, confirmation: super::policy) ----

use super::icons::Group::Asset;
use super::policy::{Policy, read, write};

/// The policy row of every tool in this group.
pub(super) const POLICIES: &[Policy] = &[
    read("prefab_read", "Read prefab", Asset).large(),
    write("prefab_create_variant", "Create prefab variant", Asset, false),
];
