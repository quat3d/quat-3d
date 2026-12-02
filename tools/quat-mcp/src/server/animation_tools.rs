//! Animation inspection (ROADMAP A14.1, issue #333): `animation_pose` reads
//! a skinned model's current skeleton pose. Descriptions live in
//! `content/tools/<tool>.md`; the engine method is documented in
//! docs/remote-control.md ("Animation").

use rmcp::handler::server::wrapper::Parameters;
use rmcp::model::CallToolResult;
use rmcp::{tool, tool_router};

use super::QuatServer;
use super::results::to_params;
use crate::params::AnimationPoseParams;

#[tool_router(router = animation_tools, vis = "pub(super)")]
impl QuatServer {
    #[doc = include_str!("../../content/tools/animation_pose.md")]
    #[tool]
    async fn animation_pose(&self, params: Parameters<AnimationPoseParams>) -> CallToolResult {
        self.run("animation.pose", Some(to_params(&params.0))).await
    }
}

// ---- policy (annotations, icons, outputs, confirmation: super::policy) ----

use super::icons::Group::Scene;
use super::policy::{Policy, read};

/// The policy row of every tool in this group.
pub(super) const POLICIES: &[Policy] = &[read("animation_pose", "Skeleton pose", Scene).large()];
