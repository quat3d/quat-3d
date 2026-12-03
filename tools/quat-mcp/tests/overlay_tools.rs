//! The debug overlay tools (`debug_overlays`, `debug_shapes`) and the
//! `screenshot` `overlays` list end to end against the mock engine (#277).

mod common;

use std::sync::Arc;
use std::time::Duration;

use common::{Action, MockEngine};
use quat_mcp::{EngineClient, EngineConfig, QuatServer};
use rmcp::model::{CallToolRequestParams, CallToolResult};
use rmcp::service::RunningService;
use rmcp::{RoleClient, ServiceExt};
use serde_json::{Value, json};

/// A mock engine implementing debug.overlays, debug.shapes and render.screenshot.
fn handler(method: &str, params: &Value) -> Action {
    match method {
        "debug.overlays" => Action::Reply(json!({"colliders": params.get("colliders").cloned()
            .unwrap_or(json!(false)), "static_bodies": true, "dynamic_bodies": true,
            "sensors": true, "navmesh": false, "joints": false, "routes": false})),
        "debug.shapes" => Action::Reply(json!({"segments": [{"a": [0.0, 0.0, 0.0],
            "b": [1.0, 0.0, 0.0], "kind": "collider", "color": "#5ADC5AC8", "entity": 3}],
            "count": 1, "truncated": false})),
        "render.screenshot" => Action::Reply(json!({"mime": "image/png", "width": 1,
            "height": 1, "data": "iVBORw0KGgo="})),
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
    for name in ["debug_overlays", "debug_shapes"] {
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
async fn overlay_tools_forward_their_parameters() {
    let engine = MockEngine::start(None, handler).await;
    let client = connect(&engine.addr_string()).await;

    let r = call(
        &client,
        "debug_overlays",
        json!({"colliders": true, "sensors": false}),
    )
    .await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(
        engine.last_params("debug.overlays"),
        Some(json!({"colliders": true, "sensors": false}))
    );
    assert!(text(&r).contains("\"colliders\": true") || text(&r).contains("\"colliders\":true"));

    let args = json!({"entity": "crate", "kinds": ["colliders", "joints"], "max": 50});
    let r = call(&client, "debug_shapes", args.clone()).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(engine.last_params("debug.shapes"), Some(args));

    let r = call(
        &client,
        "screenshot",
        json!({"overlays": ["navmesh", "routes"]}),
    )
    .await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(
        engine.last_params("render.screenshot"),
        Some(json!({"overlays": ["navmesh", "routes"]}))
    );
    client.cancel().await.unwrap();
}

#[tokio::test]
async fn unknown_overlays_are_refused_before_the_engine() {
    let engine = MockEngine::start(None, handler).await;
    let client = connect(&engine.addr_string()).await;
    let before = engine.methods().len();
    assert!(rejected(&client, "screenshot", json!({"overlays": ["wireframe"]})).await);
    assert!(rejected(&client, "debug_shapes", json!({"kinds": ["ghosts"]})).await);
    assert!(rejected(&client, "debug_overlays", json!({"colliders": "yes"})).await);
    assert!(rejected(&client, "debug_overlays", json!({"wireframe": true})).await);
    assert_eq!(engine.methods().len(), before, "refused before the engine");
    client.cancel().await.unwrap();
}
