//! Animation (ROADMAP A14.1 / A14.3, issues #333 and #336): `animation_pose`
//! reads a skinned model's current skeleton pose; `animation_params` /
//! `animation_set_params` read and drive an animation state machine, and
//! `audio_mix` / `audio_set_mix` the scene's audio buses. Descriptions live in
//! `content/tools/<tool>.md`; the engine method is documented in
//! docs/remote-control.md ("Animation").

use rmcp::handler::server::wrapper::Parameters;
use rmcp::model::CallToolResult;
use rmcp::{tool, tool_router};

use super::QuatServer;
use super::results::to_params;
use crate::params::{
    AnimationParamsParams, AnimationPoseParams, AnimationSetParamsParams, AudioSetMixParams,
};

#[tool_router(router = animation_tools, vis = "pub(super)")]
impl QuatServer {
    #[doc = include_str!("../../content/tools/animation_pose.md")]
    #[tool]
    async fn animation_pose(&self, params: Parameters<AnimationPoseParams>) -> CallToolResult {
        self.run("animation.pose", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/animation_params.md")]
    #[tool]
    async fn animation_params(&self, params: Parameters<AnimationParamsParams>) -> CallToolResult {
        self.run("animation.params", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/animation_set_params.md")]
    #[tool]
    async fn animation_set_params(
        &self,
        params: Parameters<AnimationSetParamsParams>,
    ) -> CallToolResult {
        self.run("animation.set_params", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/audio_mix.md")]
    #[tool]
    async fn audio_mix(&self) -> CallToolResult {
        self.run("audio.mix", None).await
    }

    #[doc = include_str!("../../content/tools/audio_set_mix.md")]
    #[tool]
    async fn audio_set_mix(&self, params: Parameters<AudioSetMixParams>) -> CallToolResult {
        self.run("audio.set_mix", Some(to_params(&params.0))).await
    }
}

// ---- policy (annotations, icons, outputs, confirmation: super::policy) ----

use super::icons::Group::Scene;
use super::policy::{Policy, read, write};

/// The policy row of every tool in this group.
pub(super) const POLICIES: &[Policy] = &[
    read("animation_pose", "Skeleton pose", Scene).large(),
    read("animation_params", "Animation state machine", Scene),
    write("animation_set_params", "Set animation parameters", Scene, true),
    read("audio_mix", "Audio bus mix", Scene),
    write("audio_set_mix", "Set audio bus mix", Scene, true),
];
