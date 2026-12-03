//! World-state snapshot tools (ROADMAP A14.2, issue #328): record the world,
//! then ask what changed. Descriptions live in `content/tools/<tool>.md`; the
//! engine methods are documented in docs/remote-control.md ("Snapshots and
//! diffs").

use rmcp::handler::server::wrapper::Parameters;
use rmcp::model::CallToolResult;
use rmcp::{tool, tool_router};

use super::QuatServer;
use super::results::{invalid_input, to_params};
use crate::params::{
    SceneDiffParams, SceneSnapshotParams, SceneSnapshotsParams, SnapshotDelete, SnapshotRef,
};

#[tool_router(router = snapshot_tools, vis = "pub(super)")]
impl QuatServer {
    #[doc = include_str!("../../content/tools/scene_snapshot.md")]
    #[tool]
    async fn scene_snapshot(&self, params: Parameters<SceneSnapshotParams>) -> CallToolResult {
        if params.0.label.as_deref() == Some("now") {
            return invalid_input("scene_snapshot: `now` names the live scene; pick another label.");
        }
        self.run("scene.snapshot", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/scene_snapshots.md")]
    #[tool]
    async fn scene_snapshots(&self, params: Parameters<SceneSnapshotsParams>) -> CallToolResult {
        if let Some(SnapshotDelete::All(word)) = &params.0.delete
            && word != "all"
        {
            return invalid_input("scene_snapshots: `delete` is a snapshot id or \"all\".");
        }
        self.run("scene.snapshots", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/scene_diff.md")]
    #[tool]
    async fn scene_diff(&self, params: Parameters<SceneDiffParams>) -> CallToolResult {
        let p = &params.0;
        if p.a == SnapshotRef::Label(String::new()) || p.b == Some(SnapshotRef::Label(String::new())) {
            return invalid_input("scene_diff: a snapshot reference is an id, a label or \"now\".");
        }
        self.run("scene.diff", Some(to_params(p))).await
    }
}

// ---- policy (annotations, icons, outputs, confirmation: super::policy) ----

use super::icons::Group::Debug;
use super::policy::{Policy, destroy, read, write};

/// The policy row of every tool in this group.
pub(super) const POLICIES: &[Policy] = &[
    // Adds a snapshot (may evict the oldest); the scene is untouched.
    write("scene_snapshot", "Snapshot the world", Debug, false),
    // Lists; with `delete`, drops snapshots (never the scene).
    destroy("scene_snapshots", "List snapshots", Debug, true),
    read("scene_diff", "Diff the world", Debug).large(),
];
