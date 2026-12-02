//! `render_pick` (issue #333) end to end against the mock engine.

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
        "render.pick" => Action::Reply(json!({"hit": true, "kind": "instance", "entity": 12,
            "name": "forest", "instance": 41, "point": [1.0, 0.0, 2.0],
            "normal": [0.0, 1.0, 0.0], "distance": 9.5})),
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
async fn render_pick_forwards_the_point_and_checks_its_range() {
    let engine = MockEngine::start(None, handler).await;
    let client = connect(&engine.addr_string()).await;
    let tools = client.list_all_tools().await.unwrap();
    let tool = tools
        .iter()
        .find(|t| t.name == "render_pick")
        .expect("render_pick is listed");
    assert!(
        tool.description
            .as_deref()
            .is_some_and(|d| d.contains("pixel-exact") && d.contains("\"terrain\"")),
        "render_pick needs its Markdown description"
    );

    let r = call(&client, "render_pick", json!({"x": 0.25, "y": 0.75})).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert!(text(&r).contains("\"forest\""));
    assert_eq!(
        engine.last_params("render.pick"),
        Some(json!({"x": 0.25, "y": 0.75}))
    );

    let before = engine.methods().len();
    let r = call(&client, "render_pick", json!({"x": 1.5, "y": 0.5})).await;
    assert_eq!(r.is_error, Some(true));
    assert!(text(&r).contains("[0, 1]"));
    assert_eq!(engine.methods().len(), before);
    client.cancel().await.unwrap();
}
