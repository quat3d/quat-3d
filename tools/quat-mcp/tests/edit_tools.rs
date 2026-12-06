//! The undo-history tools (`edit_undo`, `edit_redo`, `edit_history`, ROADMAP
//! E1.3) end to end against the mock engine.

mod common;

use std::sync::Arc;
use std::time::Duration;

use common::{Action, MockEngine};
use quat_mcp::{EngineClient, EngineConfig, QuatServer};
use rmcp::model::{CallToolRequestParams, CallToolResult};
use rmcp::service::RunningService;
use rmcp::{RoleClient, ServiceExt};
use serde_json::{Value, json};

fn handler(method: &str, params: &Value) -> Action {
    match method {
        "edit.undo" | "edit.redo" if params["steps"] == 0 => {
            Action::Error(-32602, "steps: expected 1..=100".into())
        }
        "edit.undo" => Action::Reply(json!({"done": ["Create Entity"], "can_undo": false})),
        "edit.redo" => Action::Error(-32004, "edit.redo: nothing to redo".into()),
        "edit.history" => Action::Reply(json!({"undo": ["Create Entity"], "redo": []})),
        _ => Action::Error(-32601, format!("unknown method '{method}'")),
    }
}

async fn connect(engine_addr: &str) -> RunningService<RoleClient, ()> {
    let mut cfg = EngineConfig::new(engine_addr);
    cfg.timeout = Duration::from_secs(5);
    let server = QuatServer::new(Arc::new(EngineClient::new(cfg)), Duration::from_secs(10));
    let (server_io, client_io) = tokio::io::duplex(1 << 20);
    tokio::spawn(async move {
        let running = server.serve(server_io).await.expect("server starts");
        let _ = running.waiting().await;
    });
    common::client(client_io).await
}

async fn call(client: &RunningService<RoleClient, ()>, tool: &str, args: Value) -> CallToolResult {
    let mut req = CallToolRequestParams::new(tool.to_owned());
    if let Value::Object(map) = args {
        req = req.with_arguments(map);
    }
    client.call_tool(req).await.expect("tools/call succeeds")
}

fn text(result: &CallToolResult) -> String {
    result
        .content
        .iter()
        .filter_map(|c| c.as_text().map(|t| t.text.clone()))
        .collect::<Vec<_>>()
        .join("\n")
}

#[tokio::test]
async fn edit_tools_forward_their_arguments() {
    let engine = MockEngine::start(None, handler).await;
    let client = connect(&engine.addr_string()).await;

    let r = call(&client, "edit_undo", json!({})).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert!(text(&r).contains("Create Entity"), "{}", text(&r));
    assert_eq!(engine.last_params("edit.undo"), Some(json!({})));

    let r = call(&client, "edit_undo", json!({"steps": 3})).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(engine.last_params("edit.undo"), Some(json!({"steps": 3})));

    let r = call(&client, "edit_redo", json!({})).await;
    assert_eq!(r.is_error, Some(true));
    assert!(text(&r).contains("nothing to redo"), "{}", text(&r));

    let r = call(&client, "edit_history", json!({"limit": 5})).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(
        engine.last_params("edit.history"),
        Some(json!({"limit": 5}))
    );
    client.cancel().await.unwrap();
}
