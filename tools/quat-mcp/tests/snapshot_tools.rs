//! The snapshot tools (`scene_snapshot`, `scene_snapshots`, `scene_diff`)
//! end to end against the mock engine.

mod common;

use std::sync::Arc;
use std::time::Duration;

use common::{Action, MockEngine};
use quat_mcp::{EngineClient, EngineConfig, QuatServer};
use rmcp::model::{CallToolRequestParams, CallToolResult};
use rmcp::service::RunningService;
use rmcp::{RoleClient, ServiceExt};
use serde_json::{Value, json};

/// A mock engine implementing scene.snapshot / snapshots / diff.
fn handler(method: &str, params: &Value) -> Action {
    match method {
        "scene.snapshot" => Action::Reply(json!({"id": 1, "label": params["label"], "entities": 3,
                                                 "bytes": 900, "expires_in_s": 1800, "evicted": []})),
        "scene.snapshots" => Action::Reply(json!({"snapshots": [], "bytes": 0,
                                                  "limits": {"count": 16, "bytes": 268_435_456, "ttl_s": 1800}})),
        "scene.diff" if params["a"] == 9 => Action::Error(
            -32602,
            "a: no snapshot 9 (expired or never taken; live: 1 'before')".into(),
        ),
        "scene.diff" => Action::Reply(json!({
            "a": {"id": 1}, "b": "now", "added": [], "removed": [{"entity": 4, "name": "doomed"}],
            "changed": [{"entity": 2, "name": "crate", "components": [
                {"component": "transform", "op": "changed", "path": "position",
                 "old": [0.0, 0.0, 0.0], "new": [0.0, 1.0, 0.0]}]}],
            "counts": {"added": 0, "removed": 1, "changed": 1, "field_changes": 1}, "truncated": false})),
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
    ().serve(client_io).await.expect("client connects")
}

async fn call(client: &RunningService<RoleClient, ()>, tool: &str, args: Value) -> CallToolResult {
    let mut req = CallToolRequestParams::new(tool.to_owned());
    if let Value::Object(map) = args {
        req = req.with_arguments(map);
    }
    client.call_tool(req).await.expect("tools/call succeeds")
}

async fn rejected(client: &RunningService<RoleClient, ()>, tool: &str, args: Value) -> bool {
    let mut req = CallToolRequestParams::new(tool.to_owned());
    if let Value::Object(map) = args {
        req = req.with_arguments(map);
    }
    match client.call_tool(req).await {
        Err(_) => true,
        Ok(r) => r.is_error == Some(true),
    }
}

fn text(r: &CallToolResult) -> String {
    r.content
        .iter()
        .filter_map(|c| c.as_text().map(|t| t.text.clone()))
        .collect::<Vec<_>>()
        .join("\n")
}

#[tokio::test]
async fn tools_are_listed_with_descriptions() {
    let engine = MockEngine::start(None, handler).await;
    let client = connect(&engine.addr_string()).await;
    let tools = client.list_all_tools().await.unwrap();
    for name in ["scene_snapshot", "scene_snapshots", "scene_diff"] {
        let tool = tools
            .iter()
            .find(|t| t.name == name)
            .unwrap_or_else(|| panic!("missing tool {name}"));
        assert!(
            tool.description.as_deref().is_some_and(|d| d.len() > 120),
            "{name} needs an LLM-oriented description"
        );
    }
    client.cancel().await.unwrap();
}

#[tokio::test]
async fn snapshot_then_diff_forwards_parameters() {
    let engine = MockEngine::start(None, handler).await;
    let client = connect(&engine.addr_string()).await;

    let r = call(&client, "scene_snapshot", json!({"label": "before"})).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(
        engine.last_params("scene.snapshot"),
        Some(json!({"label": "before"}))
    );

    let args = json!({"a": "before", "entities": [2, "crate"], "components": ["transform"],
                      "epsilon": 0.001, "max_changes": 50});
    let r = call(&client, "scene_diff", args.clone()).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(engine.last_params("scene.diff"), Some(args));
    assert!(text(&r).contains("\"position\""), "{}", text(&r));

    let r = call(&client, "scene_snapshots", json!({"delete": "all"})).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(
        engine.last_params("scene.snapshots"),
        Some(json!({"delete": "all"}))
    );
    client.cancel().await.unwrap();
}

#[tokio::test]
async fn bad_references_are_refused() {
    let engine = MockEngine::start(None, handler).await;
    let client = connect(&engine.addr_string()).await;
    let before = engine.methods().len();
    assert!(rejected(&client, "scene_snapshot", json!({"label": "now"})).await);
    assert!(rejected(&client, "scene_snapshots", json!({"delete": "some"})).await);
    assert!(rejected(&client, "scene_diff", json!({"a": ""})).await);
    assert!(rejected(&client, "scene_diff", json!({})).await);
    assert_eq!(engine.methods().len(), before, "refused before the engine");

    // The engine's own error comes back as a tool error with its message.
    let r = call(&client, "scene_diff", json!({"a": 9})).await;
    assert_eq!(r.is_error, Some(true));
    assert!(text(&r).contains("no snapshot 9"), "{}", text(&r));
    client.cancel().await.unwrap();
}
