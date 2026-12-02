//! Viewport picking (ROADMAP A14.1, issue #333): `render_pick` says what the
//! view shows at a point. The description lives in
//! `content/tools/render_pick.md`; the engine method is documented in
//! docs/remote-control.md ("Viewport picking").

use rmcp::handler::server::wrapper::Parameters;
use rmcp::model::CallToolResult;
use rmcp::{tool, tool_router};

use super::QuatServer;
use super::results::{invalid_input, to_params};
use crate::params::RenderPickParams;

#[tool_router(router = pick_tools, vis = "pub(super)")]
impl QuatServer {
    #[doc = include_str!("../../content/tools/render_pick.md")]
    #[tool]
    async fn render_pick(&self, params: Parameters<RenderPickParams>) -> CallToolResult {
        let p = &params.0;
        if !(0.0..=1.0).contains(&p.x) || !(0.0..=1.0).contains(&p.y) {
            return invalid_input(
                "render_pick: x and y are viewport fractions in [0, 1] (0, 0 = top left).",
            );
        }
        self.run("render.pick", Some(to_params(p))).await
    }
}

// ---- policy (annotations, icons, outputs, confirmation: super::policy) ----

use super::icons::Group::Render;
use super::policy::{Policy, read};

/// The policy row of every tool in this group.
pub(super) const POLICIES: &[Policy] = &[read("render_pick", "Pick in the view", Render)];
