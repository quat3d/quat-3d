//! `asset_import` (#293): models, textures and audio from asset sites, any
//! https URL or a local file, licence-checked, validated and recorded. Two
//! steps: `preview` resolves and returns a plan (nothing written, no
//! question); `plan` runs it after the user confirms (the question names
//! the plan's licence and size, `content/confirm/asset_import.md`).
//! The logic lives in `crate::assets::importer`.

use std::path::PathBuf;

use rmcp::handler::server::wrapper::Parameters;
use rmcp::model::{CallToolResult, ContentBlock, JsonObject};
use rmcp::{tool, tool_router};

use super::QuatServer;
use super::asset_tools::import_error;
use super::results::invalid_input;
use crate::assets::importer::PreviewArgs;
use crate::assets::sources::Request;
use crate::assets::license::Commercial;
use crate::params::{AssetImportParams, DeclaredLicenseKind, LicenseParam};

fn json_result(value: &impl serde::Serialize) -> CallToolResult {
    CallToolResult::success(vec![ContentBlock::text(
        serde_json::to_string(value).unwrap_or_default(),
    )])
}

const PLAN_ALONE: &str = "asset_import: pass either `plan` alone (to import a preview) or the \
     asset with `preview: true`, not both";

/// Calls refused before the confirmation gate, so the user is never asked
/// about a call that cannot run: `asset_import` with `plan` and an asset or
/// `preview`.
pub(super) fn refuse_before_confirm(tool: &str, args: Option<&JsonObject>) -> Option<CallToolResult> {
    if tool != "asset_import" {
        return None;
    }
    let args = args?;
    let set = |k: &str| args.get(k).is_some_and(|v| !v.is_null());
    let mixed = set("plan")
        && (["url", "path", "source", "id"].iter().any(|k| set(k))
            || args.get("preview").and_then(serde_json::Value::as_bool) == Some(true));
    mixed.then(|| invalid_input(PLAN_ALONE.to_owned()))
}

impl QuatServer {
    /// Template variables for a confirmation question beyond the call's
    /// arguments: for `asset_import {plan}`, the plan (`_plan`).
    pub(super) fn confirm_context(&self, tool: &str, args: Option<&JsonObject>) -> Option<JsonObject> {
        if tool != "asset_import" {
            return None;
        }
        let id = args?.get("plan")?.as_str()?;
        let importer = self.assets.importer().ok()?;
        let (plan, overwrite) = importer.planned(id)?;
        let (_, max_unpacked) = importer.caps();
        let mut value = serde_json::to_value(plan).ok()?;
        value["overwrite"] = serde_json::Value::Bool(overwrite);
        value["max_unpacked_bytes"] = max_unpacked.into();
        let mut extra = JsonObject::new();
        extra.insert("_plan".to_owned(), value);
        Some(extra)
    }
}

#[tool_router(router = import_tools, vis = "pub(super)")]
impl QuatServer {
    #[doc = include_str!("../../content/tools/asset_import.md")]
    #[tool]
    async fn asset_import(&self, params: Parameters<AssetImportParams>) -> CallToolResult {
        let importer = match self.assets.importer() {
            Ok(i) => i,
            Err(e) => return e,
        };
        let p = params.0;
        let names_asset = p.url.is_some() || p.path.is_some() || p.source.is_some() || p.id.is_some();
        if let Some(plan) = &p.plan {
            if names_asset || p.preview == Some(true) {
                return invalid_input(PLAN_ALONE.to_owned());
            }
            return match importer.import(plan).await {
                Ok(report) => json_result(&report),
                Err(e) => import_error("asset_import", &e),
            };
        }
        if p.preview != Some(true) {
            return invalid_input(
                "asset_import works in two steps: call it with the asset and `preview: true` to \
                 see its licence, size and destination, then with the returned `plan` to import \
                 it (the user is asked to confirm)"
                    .to_owned(),
            );
        }
        let (license, commercial) = match p.license {
            None => (None, None),
            Some(LicenseParam::Id(id)) => (Some(id), None),
            Some(LicenseParam::Declared(d)) => match d.kind {
                DeclaredLicenseKind::Commercial => {
                    match Commercial::new(&d.name, d.proof.as_deref()) {
                        Ok(c) => (None, Some(c)),
                        Err(e) => return invalid_input(format!("asset_import: {e}")),
                    }
                }
            },
        };
        let args = PreviewArgs {
            request: Request {
                url: p.url,
                path: p.path.map(PathBuf::from),
                source: p.source.map(Into::into),
                id: p.id,
                license,
                commercial,
                variant: p.variant,
            },
            dest: p.dest,
            overwrite: p.overwrite.unwrap_or(false),
        };
        match importer.preview(&args).await {
            Ok(preview) => json_result(&preview),
            Err(e) => import_error("asset_import", &e),
        }
    }
}

// ---- policy (annotations, icons, outputs, confirmation: super::policy) ----

use super::icons::Group::Asset;
use super::policy::{Policy, destroy};

/// The policy row of every tool in this group.
pub(super) const POLICIES: &[Policy] = &[
    // `overwrite` replaces an earlier import; only a `plan` call writes, and
    // only after the user confirms.
    destroy("asset_import", "Import an asset", Asset, false)
        .open_world()
        .confirm(include_str!("../../content/confirm/asset_import.md"))
        .confirm_when("plan"),
];
