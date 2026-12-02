//! The game-camera and follow-rig tools (ROADMAP G15.2, issue #309) end to
//! end against the mock engine: what each tool sends and how it reports the
//! engine's errors.

mod common;

use std::sync::Arc;
use std::time::Duration;

use common::{Action, MockEngine};
use quat_mcp::{EngineClient, EngineConfig, QuatServer};
use rmcp::model::{CallToolRequestParams, CallToolResult};
use rmcp::service::RunningService;
use rmcp::{RoleClient, ServiceExt};
use serde_json::{Value, json};

/// A mock engine for camera.active.* and camera.follow.*.
fn handler(method: &str, params: &Value) -> Action {
    match method {
        "camera.active.set" if params["entity"] == "Lamp" => {
            Action::Error(-32602, "entity: the entity has no camera component".into())
        }
        "camera.active.get" | "camera.active.set" => Action::Reply(json!({
            "entity": 4, "name": "Camera", "view": params.get("view").cloned().unwrap_or(json!(true)),
            "viewing": true, "playing": true})),
        "camera.follow.get" | "camera.follow.set" => Action::Reply(json!({
            "entity": 4, "follow_rig": {"target": "Player", "distance": 5.0}})),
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
async fn camera_active_set_sends_entity_and_view() {
    let engine = MockEngine::start(None, handler).await;
    let client = connect(&engine.addr_string()).await;

    let r = call(
        &client,
        "camera_active_set",
        json!({"entity": "Camera", "view": true}),
    )
    .await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(
        engine.last_params("camera.active.set"),
        Some(json!({"entity": "Camera", "view": true}))
    );
    assert!(text(&r).contains("viewing"), "{}", text(&r));

    // The engine's reason reaches the model.
    let r = call(&client, "camera_active_set", json!({"entity": "Lamp"})).await;
    assert_eq!(r.is_error, Some(true));
    assert!(text(&r).contains("no camera component"), "{}", text(&r));

    // Nothing to do is refused before reaching the engine.
    let r = call(&client, "camera_active_set", json!({})).await;
    assert_eq!(r.is_error, Some(true));

    let r = call(&client, "camera_active_get", json!({})).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    client.cancel().await.unwrap();
}

#[tokio::test]
async fn camera_follow_set_flattens_fields() {
    let engine = MockEngine::start(None, handler).await;
    let client = connect(&engine.addr_string()).await;

    let r = call(
        &client,
        "camera_follow_set",
        json!({"entity": "Camera", "target": "Player", "distance": 4, "immediate": true,
               "input": {"orbit": "look_x"}, "more": {"look_ahead_s": 0.25}}),
    )
    .await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(
        engine.last_params("camera.follow.set"),
        Some(
            json!({"entity": "Camera", "target": "Player", "distance": 4.0, "immediate": true,
                    "input": {"orbit": "look_x"}, "look_ahead_s": 0.25})
        )
    );

    let r = call(&client, "camera_follow_get", json!({"entity": 4})).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(
        engine.last_params("camera.follow.get"),
        Some(json!({"entity": 4}))
    );
    client.cancel().await.unwrap();
}
