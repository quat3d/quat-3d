//! The MCP-parity tools of issues #275, #276 and #278 (`scene_duplicate`,
//! `input_inject_device`, `asset_list`) end to end against the mock engine.

mod common;

use std::sync::Arc;
use std::time::Duration;

use common::{Action, MockEngine};
use quat_mcp::{EngineClient, EngineConfig, QuatServer};
use rmcp::model::{CallToolRequestParams, CallToolResult};
use rmcp::service::RunningService;
use rmcp::{RoleClient, ServiceExt};
use serde_json::{Value, json};

/// A mock engine implementing the three methods.
fn handler(method: &str, params: &Value) -> Action {
    match method {
        "scene.duplicate" if params["entity"] == "nobody" => {
            Action::Error(-32004, "entity: no entity named 'nobody'".into())
        }
        "scene.duplicate" => Action::Reply(json!({"id": 9, "name": "lamp copy", "ids": [9, 10]})),
        "input.inject_device" => {
            Action::Reply(json!({"device": params["device"], "frames": 1, "active": 1}))
        }
        "asset.list" => Action::Reply(json!({
            "assets": [{"path": "assets/audio/hit.wav", "kind": "audio", "bytes": 100}],
            "searched": ["assets"]})),
        "asset.missing" => Action::Reply(json!({
            "manifests": [{"manifest": "assets/showcase/x/assets.json",
                           "fetch": "python3 scripts/fetch-polyhaven.py assets/showcase/x/assets.json",
                           "referenced": 2,
                           "missing": [{"asset": "oak", "path": "assets/meshes/polyhaven/oak/oak.glb"}]}],
            "missing_total": 1, "referenced_total": 2})),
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
async fn parity_tools_are_listed_with_descriptions() {
    let engine = MockEngine::start(None, handler).await;
    let client = connect(&engine.addr_string()).await;
    let tools = client.list_all_tools().await.unwrap();
    for name in [
        "scene_duplicate",
        "input_inject_device",
        "asset_list",
        "asset_list_models",
        "asset_missing",
    ] {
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
async fn scene_duplicate_keeps_null_parent_apart_from_absent() {
    let engine = MockEngine::start(None, handler).await;
    let client = connect(&engine.addr_string()).await;

    let r = call(&client, "scene_duplicate", json!({"entity": "lamp"})).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(
        engine.last_params("scene.duplicate"),
        Some(json!({"entity": "lamp"}))
    );

    let args = json!({"entity": 4, "parent": null, "name": "lamp 2", "position": [1.0, 0.0, 2.0],
                      "recursive": false});
    let r = call(&client, "scene_duplicate", args.clone()).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(engine.last_params("scene.duplicate"), Some(args));

    let r = call(&client, "scene_duplicate", json!({"entity": "nobody"})).await;
    assert_eq!(r.is_error, Some(true));
    assert!(
        text(&r).contains("no entity named 'nobody'"),
        "{}",
        text(&r)
    );
    client.cancel().await.unwrap();
}

#[tokio::test]
async fn input_inject_device_forwards_and_needs_a_device() {
    let engine = MockEngine::start(None, handler).await;
    let client = connect(&engine.addr_string()).await;

    let args = json!({"device": "gamepad", "axis": "left_y", "value": -1.0, "frames": 60});
    let r = call(&client, "input_inject_device", args.clone()).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(engine.last_params("input.inject_device"), Some(args));

    let r = call(&client, "input_inject_device", json!({"clear": true})).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(
        engine.last_params("input.inject_device"),
        Some(json!({"clear": true}))
    );

    // No device and no clear: refused before the engine.
    let before = engine.methods().len();
    let r = call(&client, "input_inject_device", json!({"key": "space"})).await;
    assert_eq!(r.is_error, Some(true));
    assert!(text(&r).contains("give `device`"), "{}", text(&r));
    assert_eq!(engine.methods().len(), before);
    client.cancel().await.unwrap();
}

#[tokio::test]
async fn asset_list_forwards_filters() {
    let engine = MockEngine::start(None, handler).await;
    let client = connect(&engine.addr_string()).await;

    let args = json!({"kind": "audio", "under": "assets", "glob": "*.wav", "limit": 50});
    let r = call(&client, "asset_list", args.clone()).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert!(text(&r).contains("assets/audio/hit.wav"), "{}", text(&r));
    assert_eq!(engine.last_params("asset.list"), Some(args));

    let r = call(&client, "asset_list", json!({})).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(engine.last_params("asset.list"), Some(json!({})));
    client.cancel().await.unwrap();
}

#[tokio::test]
async fn asset_missing_reports_the_manifest_and_its_fetch_command() {
    let engine = MockEngine::start(None, handler).await;
    let client = connect(&engine.addr_string()).await;

    let r = call(&client, "asset_missing", json!({})).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert!(text(&r).contains("fetch-polyhaven.py"), "{}", text(&r));
    assert!(text(&r).contains("oak.glb"), "{}", text(&r));
    // The tool takes no parameters: the engine receives none (null).
    assert_eq!(engine.last_params("asset.missing"), Some(Value::Null));
    client.cancel().await.unwrap();
}
