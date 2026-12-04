//! Decal tools (ROADMAP R24.1): place, edit, remove and find deferred
//! box-projected decals. Descriptions live in `content/tools/<tool>.md`; the
//! engine methods are documented in docs/remote-control.md ("Decals").

use rmcp::handler::server::wrapper::Parameters;
use rmcp::model::CallToolResult;
use rmcp::{tool, tool_router};

use super::QuatServer;
use super::results::{invalid_input, to_params};
use crate::params::{DecalEditParams, DecalPlaceParams, DecalQueryParams, DecalRemoveParams};

#[tool_router(router = decal_tools, vis = "pub(super)")]
impl QuatServer {
    #[doc = include_str!("../../content/tools/decal_place.md")]
    #[tool]
    async fn decal_place(&self, params: Parameters<DecalPlaceParams>) -> CallToolResult {
        self.run("decal.place", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/decal_edit.md")]
    #[tool]
    async fn decal_edit(&self, params: Parameters<DecalEditParams>) -> CallToolResult {
        self.run("decal.edit", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/decal_remove.md")]
    #[tool]
    async fn decal_remove(&self, params: Parameters<DecalRemoveParams>) -> CallToolResult {
        self.run("decal.remove", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/decal_query.md")]
    #[tool]
    async fn decal_query(&self, params: Parameters<DecalQueryParams>) -> CallToolResult {
        let p = &params.0;
        if p.at.is_some() && p.near.is_some() {
            return invalid_input("decal_query: give either at or near, not both.");
        }
        self.run("decal.query", Some(to_params(p))).await
    }
}

// ---- policy (annotations, icons, outputs, confirmation: super::policy) ----

use super::icons::Group::World;
use super::policy::{Policy, destroy, read, write};

/// The policy row of every tool in this group.
pub(super) const POLICIES: &[Policy] = &[
    // Creates a new entity each call.
    write("decal_place", "Place decal", World, false),
    // Sets fields to the values given; repeating it changes nothing more.
    write("decal_edit", "Edit decal", World, true),
    // Deletes the decal (and its entity when nothing else is on it).
    destroy("decal_remove", "Remove decal", World, true),
    read("decal_query", "Find decals", World),
];
