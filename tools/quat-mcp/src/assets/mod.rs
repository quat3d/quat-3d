//! CC0 model search and download from Poly Haven (ROADMAP A9, issue #42).
//! Runs in quat-mcp, not the engine: the engine only ever loads files that
//! are already in the project.
//!
//! - [`http`]: the download trait and its reqwest client.
//! - [`polyhaven`]: API types and search.
//! - [`fetch`]: confined, size-capped, verified downloads with provenance.
//! - [`paths`]: id and path validation.
//! - [`terrain_set`]: cooking project terrain texture sets (#295).

pub mod archive;
pub mod dns;
pub mod fbx;
pub mod fetch;
pub mod http;
pub mod import;
pub mod importer;
pub mod license;
pub mod paths;
pub mod polyhaven;
pub mod sources;
pub mod terrain_set;
pub mod validate;

#[cfg(test)]
mod fake;
#[cfg(test)]
mod tests;

pub use fetch::{FetchOptions, FetchReport, fetch};
pub use http::{Http, HttpError, ReqwestHttp, UrlPolicy};
pub use polyhaven::{AssetError, PolyHaven, SearchResult};

/// The public API.
pub const POLYHAVEN_API: &str = "https://api.polyhaven.com";
