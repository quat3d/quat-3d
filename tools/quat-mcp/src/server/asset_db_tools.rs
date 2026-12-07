//! Asset identity tools (ROADMAP E2.1, docs/design/asset-db.md §7): an asset's
//! stable GUID, its current path and import settings, and the resolution of
//! references that name an asset by GUID and path hint. Descriptions live in
//! `content/tools/<tool>.md`; the engine methods are documented in
//! docs/remote-control.md ("Asset database").

use rmcp::handler::server::wrapper::Parameters;
use rmcp::model::CallToolResult;
use rmcp::{tool, tool_router};

use super::QuatServer;
use super::results::to_params;
use crate::params::{
    AssetCookJobParams, AssetDeleteParams, AssetDuplicateParams, AssetInfoParams, AssetMigrateParams,
    AssetMintParams, AssetMoveParams, AssetReferencesParams, AssetResolveParams, AssetSetImportParams,
};

#[tool_router(router = asset_db_tools, vis = "pub(super)")]
impl QuatServer {
    #[doc = include_str!("../../content/tools/asset_info.md")]
    #[tool]
    async fn asset_info(&self, params: Parameters<AssetInfoParams>) -> CallToolResult {
        self.run("asset.info", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/asset_mint.md")]
    #[tool]
    async fn asset_mint(&self, params: Parameters<AssetMintParams>) -> CallToolResult {
        self.run("asset.mint", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/asset_move.md")]
    #[tool]
    async fn asset_move(&self, params: Parameters<AssetMoveParams>) -> CallToolResult {
        self.run("asset.move", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/asset_duplicate.md")]
    #[tool]
    async fn asset_duplicate(&self, params: Parameters<AssetDuplicateParams>) -> CallToolResult {
        self.run("asset.duplicate", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/asset_delete.md")]
    #[tool]
    async fn asset_delete(&self, params: Parameters<AssetDeleteParams>) -> CallToolResult {
        self.run("asset.delete", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/asset_set_import.md")]
    #[tool]
    async fn asset_set_import(&self, params: Parameters<AssetSetImportParams>) -> CallToolResult {
        self.run("asset.set_import", Some(to_params(&params.0)))
            .await
    }

    #[doc = include_str!("../../content/tools/asset_cook_job.md")]
    #[tool]
    async fn asset_cook_job(&self, params: Parameters<AssetCookJobParams>) -> CallToolResult {
        self.run("asset.cook_job", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/asset_references.md")]
    #[tool]
    async fn asset_references(&self, params: Parameters<AssetReferencesParams>) -> CallToolResult {
        self.run("asset.references", Some(to_params(&params.0)))
            .await
    }

    #[doc = include_str!("../../content/tools/asset_migrate.md")]
    #[tool]
    async fn asset_migrate(&self, params: Parameters<AssetMigrateParams>) -> CallToolResult {
        self.run_long("asset.migrate", Some(to_params(&params.0)))
            .await
    }

    #[doc = include_str!("../../content/tools/asset_resolve.md")]
    #[tool]
    async fn asset_resolve(&self, params: Parameters<AssetResolveParams>) -> CallToolResult {
        self.run("asset.resolve", Some(to_params(&params.0))).await
    }
}

// ---- policy (annotations, icons, outputs, confirmation: super::policy) ----

use super::icons::Group::Asset;
use super::policy::{Policy, destroy, read, write};

/// The policy row of every tool in this group.
pub(super) const POLICIES: &[Policy] = &[
    read("asset_info", "Asset identity", Asset),
    write("asset_mint", "Give asset a GUID", Asset, true),
    destroy("asset_move", "Move or rename asset", Asset, false),
    write("asset_duplicate", "Duplicate asset", Asset, false),
    destroy("asset_delete", "Delete asset", Asset, true).confirm_when("force"),
    write("asset_set_import", "Set asset import settings", Asset, true),
    write("asset_cook_job", "Follow or cancel a re-cook", Asset, false),
    read("asset_references", "Find asset referrers", Asset).large(),
    write("asset_migrate", "Migrate assets to GUIDs", Asset, true).large(),
    read("asset_resolve", "Resolve asset references", Asset).large(),
];
