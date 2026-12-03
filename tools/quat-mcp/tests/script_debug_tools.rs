//! The script debugging tools (issue #327) end to end against the mock
//! engine: `script_inspect` forwards at once; `script_call` and `script_eval`
//! run only once confirmed.

mod common;

use std::sync::Arc;
use std::time::Duration;

use common::{Action, MockEngine};
use quat_mcp::{EngineClient, EngineConfig, QuatServer};
use rmcp::model::{CallToolRequestParams, CallToolResult};
use rmcp::service::RunningService;
use rmcp::{RoleClient, ServiceExt};
use serde_json::{Value, json};

fn handler(method: &str, _params: &Value) -> Action {
    match method {
        "script.inspect" => Action::Reply(json!({"entity": 3, "script": "guard.lua",
            "failed": false, "value": {"hp": 7}, "truncated": false})),
        "script.call" => Action::Reply(json!({"results": [5], "truncated": false})),
        "script.eval" => {
            Action::Reply(json!({"values": [2], "output": ["hi"], "truncated": false}))
        }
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
async fn inspect_forwards_and_mutating_tools_need_confirmation() {
    let engine = MockEngine::start(None, handler).await;
    let client = connect(&engine.addr_string()).await;
    let tools = client.list_all_tools().await.unwrap();
    for name in ["script_inspect", "script_call", "script_eval"] {
        let tool = tools.iter().find(|t| t.name == name).expect(name);
        assert!(
            tool.description.as_deref().is_some_and(|d| d.len() > 200),
            "{name} needs its Markdown description"
        );
    }

    let r = call(
        &client,
        "script_inspect",
        json!({"entity": "guard", "path": "target.x"}),
    )
    .await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(
        engine.last_params("script.inspect"),
        Some(json!({"entity": "guard", "path": "target.x"}))
    );

    // Without confirmation (this client cannot elicit) nothing reaches the engine.
    let before = engine.methods().len();
    let r = call(&client, "script_eval", json!({"code": "return 1 + 1"})).await;
    assert_eq!(r.is_error, Some(true), "{}", text(&r));
    assert_eq!(engine.methods().len(), before);

    let r = call(
        &client,
        "script_eval",
        json!({"code": "return 1 + 1", "entity": 3, "confirm": true}),
    )
    .await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(
        engine.last_params("script.eval"),
        Some(json!({"code": "return 1 + 1", "entity": 3}))
    );

    let r = call(
        &client,
        "script_call",
        json!({"entity": "guard", "fn": "hurt", "args": [2], "confirm": true}),
    )
    .await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(
        engine.last_params("script.call"),
        Some(json!({"entity": "guard", "fn": "hurt", "args": [2]}))
    );
    client.cancel().await.unwrap();
}
