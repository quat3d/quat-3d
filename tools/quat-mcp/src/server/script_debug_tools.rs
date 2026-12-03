//! Script debugging (ROADMAP A10.3 / A14.2, issue #327): read a running
//! script's state, call its functions and run Lua in the play session.
//! Descriptions live in `content/tools/<tool>.md`; the engine methods are
//! documented in docs/remote-control.md ("Script debugging") and the
//! sandbox in docs/scripting.md ("Debugging scripts").

use rmcp::handler::server::wrapper::Parameters;
use rmcp::model::CallToolResult;
use rmcp::{tool, tool_router};

use super::QuatServer;
use super::results::to_params;
use crate::params::{ScriptCallParams, ScriptEvalParams, ScriptInspectParams};

#[tool_router(router = script_debug_tools, vis = "pub(super)")]
impl QuatServer {
    #[doc = include_str!("../../content/tools/script_inspect.md")]
    #[tool]
    async fn script_inspect(&self, params: Parameters<ScriptInspectParams>) -> CallToolResult {
        self.run("script.inspect", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/script_call.md")]
    #[tool]
    async fn script_call(&self, params: Parameters<ScriptCallParams>) -> CallToolResult {
        self.run("script.call", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/script_eval.md")]
    #[tool]
    async fn script_eval(&self, params: Parameters<ScriptEvalParams>) -> CallToolResult {
        self.run("script.eval", Some(to_params(&params.0))).await
    }
}

// ---- policy (annotations, icons, outputs, confirmation: super::policy) ----

use super::icons::Group::Code;
use super::policy::{Policy, destroy, read};

/// The policy row of every tool in this group.
pub(super) const POLICIES: &[Policy] = &[
    read("script_inspect", "Inspect script state", Code).large(),
    destroy("script_call", "Call script function", Code, false)
        .confirm(include_str!("../../content/confirm/script_call.md")),
    destroy("script_eval", "Run Lua in the game", Code, false)
        .confirm(include_str!("../../content/confirm/script_eval.md")),
];
