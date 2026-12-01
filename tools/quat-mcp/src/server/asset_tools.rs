//! Asset tools: search and download CC0 models from Poly Haven into the
//! project (ROADMAP A9, issue #42). They run here in quat-mcp, not in the
//! engine; `asset_spawn_model` then loads what they fetched.
//! Descriptions live in `content/tools/<tool>.md`.

use std::path::PathBuf;
use std::sync::Arc;
use std::time::Duration;

use rmcp::handler::server::wrapper::Parameters;
use rmcp::model::{CallToolResult, ContentBlock};
use rmcp::{tool, tool_router};

use super::QuatServer;
use super::results::invalid_input;
use crate::assets::archive::Limits;
use crate::assets::import::ImportError;
use crate::assets::importer::{ImportConfig, Importer};
use crate::assets::sources::{Ctx, Keys, ambientcg, polypizza, sketchfab};
use crate::assets::{
    AssetError, FetchOptions, HttpError, POLYHAVEN_API, PolyHaven, ReqwestHttp, UrlPolicy, fetch,
};
use crate::assets::fbx::FbxConverter;
use crate::params::{AssetFetchParams, AssetSearchParams, SearchSource};

/// Where the asset tools download from and to.
#[derive(Debug, Clone)]
pub struct AssetConfig {
    /// The quat-3d checkout (holds `assets/`).
    pub project_root: PathBuf,
    /// Poly Haven API base URL.
    pub api: String,
    /// Largest download per model, in bytes.
    pub max_bytes: u64,
    /// Per-request HTTP timeout.
    pub timeout: Duration,
    /// Largest `asset_import` download, in bytes.
    pub import_max_bytes: u64,
    /// Folders `asset_import` may read local files from.
    pub import_roots: Vec<PathBuf>,
    /// API keys and tokens (Poly Pizza, Sketchfab).
    pub keys: Keys,
    /// FBX converter for `asset_import` (#338): the engine's `quat-cook`.
    pub fbx: Option<Arc<dyn FbxConverter>>,
}

impl Default for AssetConfig {
    fn default() -> Self {
        Self {
            project_root: std::env::current_dir().unwrap_or_default(),
            api: POLYHAVEN_API.to_owned(),
            max_bytes: 512 * 1024 * 1024,
            timeout: Duration::from_secs(300),
            import_max_bytes: 1024 * 1024 * 1024,
            import_roots: Vec::new(),
            keys: Keys::default(),
            fbx: None,
        }
    }
}

/// The configured clients (or why there are none).
pub(super) struct AssetService {
    pub(super) config: AssetConfig,
    client: Result<PolyHaven<ReqwestHttp>, String>,
    /// `asset_import`: any public https host (sources check their own).
    importer: Result<Importer<ReqwestHttp>, String>,
}

impl std::fmt::Debug for AssetService {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        f.debug_struct("AssetService")
            .field("config", &self.config)
            .finish_non_exhaustive()
    }
}

impl AssetService {
    pub(super) fn new(config: AssetConfig) -> Arc<Self> {
        let failed = |e: reqwest::Error| format!("the HTTP client could not start: {e}");
        let client = ReqwestHttp::new(config.timeout, UrlPolicy::new(&config.api))
            .map(|http| PolyHaven::new(http, config.api.clone()))
            .map_err(failed);
        let importer = ReqwestHttp::new(config.timeout, UrlPolicy::public_https())
            .map(|http| {
                Importer::new(
                    http,
                    ImportConfig {
                        project_root: config.project_root.clone(),
                        max_bytes: config.import_max_bytes,
                        limits: Limits::default(),
                        local_roots: config.import_roots.clone(),
                        keys: config.keys.clone(),
                        fbx: config.fbx.clone(),
                    },
                )
            })
            .map_err(failed);
        Arc::new(Self {
            config,
            client,
            importer,
        })
    }

    pub(super) fn importer(&self) -> Result<&Importer<ReqwestHttp>, CallToolResult> {
        self.importer
            .as_ref()
            .map_err(|e| invalid_input(format!("asset_import is unavailable: {e}")))
    }
}

/// An import error as a tool error, with what to do about it.
pub(super) fn import_error(tool: &str, e: &ImportError) -> CallToolResult {
    let hint = match e {
        ImportError::Http(HttpError::Unreachable { .. }) => {
            "\nHint: the source cannot be reached from this machine (offline, or blocked by a \
             proxy or firewall). A file downloaded in the browser can be imported with `path`."
        }
        ImportError::Http(HttpError::Status {
            status: 401 | 403,
            url,
        }) if [sketchfab::API, polypizza::API]
            .iter()
            .any(|api| url.starts_with(api)) =>
        {
            "\nHint: the source refused the request: check the API key or token quat-mcp was \
             started with."
        }
        ImportError::Http(HttpError::Status {
            status: 401 | 403, ..
        }) => {
            "\nHint: the download server refused the file. Download links can expire or be \
             withdrawn: call asset_import with `preview: true` again for a fresh plan."
        }
        _ => "",
    };
    invalid_input(format!("{tool} failed: {e}{hint}"))
}

/// An asset error as a tool error, with what to do about it.
fn asset_error(tool: &str, e: &AssetError) -> CallToolResult {
    let hint = match e {
        AssetError::Http(HttpError::Unreachable { .. }) => {
            "\nHint: Poly Haven cannot be reached from this machine (offline, or blocked by a \
             proxy or firewall). asset_list_models lists the models already in the project; \
             primitives and instanced meshes need no downloads."
        }
        AssetError::Http(HttpError::Status { status, .. }) if *status >= 500 => {
            "\nHint: Poly Haven is having trouble; try again later."
        }
        _ => "",
    };
    invalid_input(format!("{tool} failed: {e}{hint}"))
}

impl QuatServer {
    fn polyhaven(&self) -> Result<&PolyHaven<ReqwestHttp>, CallToolResult> {
        self.assets
            .client
            .as_ref()
            .map_err(|e| invalid_input(format!("asset tools are unavailable: {e}")))
    }
}

impl QuatServer {
    /// `asset_search` on ambientCG, Sketchfab or Poly Pizza.
    async fn search_elsewhere(
        &self,
        source: SearchSource,
        query: &str,
        limit: usize,
    ) -> CallToolResult {
        let importer = match self.assets.importer() {
            Ok(i) => i,
            Err(e) => return e,
        };
        let ctx = Ctx {
            http: importer.http(),
            keys: importer.keys(),
        };
        let json = match source {
            SearchSource::Ambientcg => ambientcg::search(&ctx, query, limit)
                .await
                .map(|hits| serde_json::json!({"source": "ambientcg", "hits": hits})),
            SearchSource::Sketchfab => sketchfab::search(&ctx, query, limit)
                .await
                .map(|hits| serde_json::json!({"source": "sketchfab", "hits": hits})),
            SearchSource::Polypizza => polypizza::search(&ctx, query, limit)
                .await
                .map(|(total, hits)| {
                    serde_json::json!({"source": "polypizza", "matches": total, "hits": hits})
                }),
            SearchSource::Polyhaven => unreachable_search(),
        };
        match json {
            Ok(v) => CallToolResult::success(vec![ContentBlock::text(v.to_string())]),
            Err(e) => import_error("asset_search", &e),
        }
    }
}

/// Poly Haven searches never reach `search_elsewhere`.
fn unreachable_search() -> Result<serde_json::Value, ImportError> {
    Err(ImportError::Source("Poly Haven is searched by asset_search itself".to_owned()))
}

#[tool_router(router = asset_tools, vis = "pub(super)")]
impl QuatServer {
    #[doc = include_str!("../../content/tools/asset_search.md")]
    #[tool]
    async fn asset_search(&self, params: Parameters<AssetSearchParams>) -> CallToolResult {
        let p = params.0;
        let limit = p.limit.unwrap_or(10).clamp(1, 25) as usize;
        let source = p.source.unwrap_or_default();
        if source != SearchSource::Polyhaven {
            return self.search_elsewhere(source, &p.query, limit).await;
        }
        let ph = match self.polyhaven() {
            Ok(ph) => ph,
            Err(e) => return e,
        };
        match ph.search(&p.query, p.category.as_deref(), limit).await {
            Ok(result) => CallToolResult::success(vec![ContentBlock::text(
                serde_json::to_string(&result).unwrap_or_default(),
            )]),
            Err(e) => asset_error("asset_search", &e),
        }
    }

    #[doc = include_str!("../../content/tools/asset_fetch.md")]
    #[tool]
    async fn asset_fetch(&self, params: Parameters<AssetFetchParams>) -> CallToolResult {
        let ph = match self.polyhaven() {
            Ok(ph) => ph,
            Err(e) => return e,
        };
        let p = params.0;
        let opts = FetchOptions {
            resolution: p.resolution.unwrap_or_default().as_str().to_owned(),
            max_bytes: self.assets.config.max_bytes,
            overwrite: p.overwrite.unwrap_or(false),
            cook: p.cook.unwrap_or(true),
        };
        match fetch(ph, &self.assets.config.project_root, &p.id, &opts).await {
            Ok(report) => CallToolResult::success(vec![ContentBlock::text(
                serde_json::to_string(&report).unwrap_or_default(),
            )]),
            Err(e) => asset_error("asset_fetch", &e),
        }
    }
}

// ---- policy (annotations, icons, outputs, confirmation: super::policy) ----

use super::icons::Group::Asset;
use super::policy::{Policy, destroy, read};

/// The policy row of every tool in this group.
pub(super) const POLICIES: &[Policy] = &[
    read("asset_search", "Search Poly Haven", Asset).open_world(),
    // `overwrite: true` replaces a downloaded model's files.
    destroy("asset_fetch", "Download from Poly Haven", Asset, true).open_world(),
];

#[cfg(test)]
mod tests {
    use super::*;

    fn hint_of(url: &str, status: u16) -> String {
        let e = ImportError::Http(HttpError::Status {
            url: url.to_owned(),
            status,
        });
        import_error("asset_import", &e).content[0]
            .as_text()
            .unwrap()
            .text
            .clone()
    }

    #[test]
    fn refused_downloads_and_refused_keys_get_different_hints() {
        let api = format!("{}/models/x/download", sketchfab::API);
        assert!(hint_of(&api, 401).contains("API key or token"));
        let signed = "https://media.sketchfab.com/archives/signed/a.glb?sig=1";
        let text = hint_of(signed, 403);
        assert!(text.contains("preview: true"), "{text}");
        assert!(!text.contains("API key"), "{text}");
    }
}
