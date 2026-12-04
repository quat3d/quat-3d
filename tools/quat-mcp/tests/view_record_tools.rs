//! `view_record` end to end against the mock engine: what it sends to
//! `view.record`, how it reports the reply and the engine's refusals.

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
        "view.record" if params["count"] == 3601 => {
            Action::Error(-32602, "count: expected an integer in [1, 3600]".into())
        }
        "view.record" if params["directory"] == "busy" => {
            Action::Error(-32004, "view.record: a recording is already running".into())
        }
        "view.record" => Action::Reply(json!({
            "directory": params["directory"],
            "files": ["out/frame_00000.png", "out/frame_00001.png"],
            "count": params["count"], "stride": params["stride"].as_u64().unwrap_or(1),
            "first_frame": 12, "width": 1280, "height": 720, "format": "png", "bytes": 4096,
        })),
        "view.record_cancel" => Action::Reply(json!({"cancelled": true})),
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
async fn view_record_sends_the_engine_fields_and_returns_the_reply() {
    let engine = MockEngine::start(None, handler).await;
    let client = connect(&engine.addr_string()).await;

    let r = call(
        &client,
        "view_record",
        json!({"count": 2, "stride": 3, "directory": "out", "prefix": "clip_", "format": "ppm"}),
    )
    .await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(
        engine.last_params("view.record"),
        Some(
            json!({"count": 2, "stride": 3, "directory": "out", "prefix": "clip_", "format": "ppm"})
        )
    );
    let reply: Value = serde_json::from_str(&text(&r)).expect("the reply is JSON text");
    assert_eq!(reply["files"].as_array().map(Vec::len), Some(2));
    assert_eq!(reply["width"], 1280);
    assert_eq!(reply["bytes"], 4096);

    // Defaults are left to the engine.
    let r = call(
        &client,
        "view_record",
        json!({"count": 1, "directory": "out"}),
    )
    .await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(
        engine.last_params("view.record"),
        Some(json!({"count": 1, "directory": "out"}))
    );
    client.cancel().await.unwrap();
}

#[tokio::test]
async fn view_record_cancel_calls_the_engine() {
    let engine = MockEngine::start(None, handler).await;
    let client = connect(&engine.addr_string()).await;
    let r = call(&client, "view_record_cancel", json!({})).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert!(text(&r).contains("\"cancelled\":true"), "{}", text(&r));
    assert!(engine.methods().contains(&"view.record_cancel".to_owned()));
    client.cancel().await.unwrap();
}

#[tokio::test]
async fn view_record_refuses_bad_arguments_and_relays_engine_errors() {
    let engine = MockEngine::start(None, handler).await;
    let client = connect(&engine.addr_string()).await;

    // A field of the wrong type or an unknown one never reaches the engine.
    for bad in [
        json!({"count": "ten", "directory": "out"}),
        json!({"count": 5, "directory": "out", "format": "gif"}),
        json!({"count": 5, "directory": "out", "fps": 30}),
        json!({"directory": "out"}),
    ] {
        let r = call(&client, "view_record", bad.clone()).await;
        assert_eq!(r.is_error, Some(true), "{bad}");
    }
    assert_eq!(engine.last_params("view.record"), None);

    // The engine's own limits come back with the engine's wording and a hint.
    let r = call(
        &client,
        "view_record",
        json!({"count": 3601, "directory": "out"}),
    )
    .await;
    assert_eq!(r.is_error, Some(true));
    assert!(
        text(&r).contains("count: expected an integer in [1, 3600]"),
        "{}",
        text(&r)
    );
    let r = call(
        &client,
        "view_record",
        json!({"count": 2, "directory": "busy"}),
    )
    .await;
    assert_eq!(r.is_error, Some(true));
    assert!(text(&r).contains("already running"), "{}", text(&r));
    client.cancel().await.unwrap();
}
