//! Script debugging (ROADMAP A10.3 / A14.2, issues #327 and #331): read a
//! running script's state, call its functions, run Lua in the play session,
//! and stop the game at breakpoints and watches.
//! Descriptions live in `content/tools/<tool>.md`; the engine methods are
//! documented in docs/remote-control.md ("Script debugging") and the
//! sandbox in docs/scripting.md ("Debugging scripts").

use rmcp::handler::server::wrapper::Parameters;
use rmcp::model::CallToolResult;
use rmcp::{tool, tool_router};

use super::QuatServer;
use super::results::to_params;
use crate::params::{
    ScriptBreakParams, ScriptCallParams, ScriptEvalParams, ScriptInspectParams, ScriptWatchParams,
};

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

    #[doc = include_str!("../../content/tools/script_break.md")]
    #[tool]
    async fn script_break(&self, params: Parameters<ScriptBreakParams>) -> CallToolResult {
        self.run("script.break", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/script_watch.md")]
    #[tool]
    async fn script_watch(&self, params: Parameters<ScriptWatchParams>) -> CallToolResult {
        self.run("script.watch", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/script_debug.md")]
    #[tool]
    async fn script_debug(&self) -> CallToolResult {
        self.run("script.debug", None).await
    }
}

// ---- policy (annotations, icons, outputs, confirmation: super::policy) ----

use super::icons::Group::Code;
use super::policy::{Policy, destroy, read, write};

/// The policy row of every tool in this group.
pub(super) const POLICIES: &[Policy] = &[
    read("script_inspect", "Inspect script state", Code).large(),
    destroy("script_call", "Call script function", Code, false)
        .confirm(include_str!("../../content/confirm/script_call.md")),
    destroy("script_eval", "Run Lua in the game", Code, false)
        .confirm(include_str!("../../content/confirm/script_eval.md")),
    // Breakpoints and watches only observe: conditions and watches run on
    // copies in a pure environment (#331), so no confirmation.
    write("script_break", "Set script breakpoint", Code, false),
    write("script_watch", "Watch script value", Code, false),
    read("script_debug", "Script debugger state", Code).large(),
];
