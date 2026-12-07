//! The prefab tools (`prefab_read`, `prefab_create_variant`) end to end against the mock engine.

mod common;

use std::sync::Arc;
use std::time::Duration;

use common::{Action, MockEngine};
use quat_mcp::{EngineClient, EngineConfig, QuatServer};
use rmcp::model::{CallToolRequestParams, CallToolResult};
use rmcp::service::RunningService;
use rmcp::{RoleClient, ServiceExt};
use serde_json::{Value, json};

const GUID: &str = "9a77e0ce2d6c4db18f3e0a5b7c8d9e10";

fn handler(method: &str, params: &Value) -> Action {
    match method {
        "prefab.read" if params["prefab"] == "assets/none.prefab.json" => Action::Error(
            -32003,
            "prefab assets/none.prefab.json is not in the project".into(),
        ),
        "prefab.read" => Action::Reply(json!({
            "guid": GUID, "path": "assets/u.prefab.json", "variant": false,
            "document": {"format": 1, "nodes": []}, "chain": []})),
        "prefab.create_variant" => Action::Reply(json!({
            "guid": GUID, "path": params["path"], "base": {"guid": GUID, "path": "assets/u.prefab.json"}})),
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
async fn prefab_tools_are_listed_with_descriptions() {
    let engine = MockEngine::start(None, handler).await;
    let client = connect(&engine.addr_string()).await;
    let tools = client.list_all_tools().await.unwrap();
    for name in ["prefab_read", "prefab_create_variant"] {
        let tool = tools
            .iter()
            .find(|t| t.name == name)
            .unwrap_or_else(|| panic!("missing tool {name}"));
        assert!(
            tool.description.as_deref().is_some_and(|d| d.len() > 200),
            "{name} needs an LLM-oriented description"
        );
    }
    let read = tools.iter().find(|t| t.name == "prefab_read").unwrap();
    assert_eq!(
        read.annotations.as_ref().and_then(|a| a.read_only_hint),
        Some(true)
    );
    let create = tools
        .iter()
        .find(|t| t.name == "prefab_create_variant")
        .unwrap();
    assert_eq!(
        create.annotations.as_ref().and_then(|a| a.read_only_hint),
        Some(false)
    );
    client.cancel().await.unwrap();
}

#[tokio::test]
async fn prefab_tools_forward_typed_params() {
    let engine = MockEngine::start(None, handler).await;
    let client = connect(&engine.addr_string()).await;

    let r = call(
        &client,
        "prefab_read",
        json!({"prefab": "assets/u.prefab.json", "resolved": true}),
    )
    .await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert!(text(&r).contains("assets/u.prefab.json"), "{}", text(&r));
    assert_eq!(
        engine.last_params("prefab.read"),
        Some(json!({"prefab": "assets/u.prefab.json", "resolved": true}))
    );
    // A reference is a path, "guid:<hex>" or an object.
    let r = call(
        &client,
        "prefab_read",
        json!({"prefab": {"guid": GUID, "path": "assets/old.prefab.json"}}),
    )
    .await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(
        engine.last_params("prefab.read"),
        Some(json!({"prefab": {"guid": GUID, "path": "assets/old.prefab.json"}}))
    );

    let overrides = json!({"overrides": {"": {"name": "Veteran", "set": {"transform": {"position": [0, 1, 0]}}}}});
    let r = call(
        &client,
        "prefab_create_variant",
        json!({"base": format!("guid:{GUID}"), "path": "assets/vet.prefab.json", "overrides": overrides}),
    )
    .await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(
        engine.last_params("prefab.create_variant"),
        Some(
            json!({"base": format!("guid:{GUID}"), "path": "assets/vet.prefab.json", "overrides": overrides})
        )
    );
    client.cancel().await.unwrap();
}

#[tokio::test]
async fn prefab_tool_errors_reach_the_model() {
    let engine = MockEngine::start(None, handler).await;
    let client = connect(&engine.addr_string()).await;

    let r = call(
        &client,
        "prefab_read",
        json!({"prefab": "assets/none.prefab.json"}),
    )
    .await;
    assert_eq!(r.is_error, Some(true));
    assert!(text(&r).contains("not in the project"), "{}", text(&r));

    // Unknown fields and missing required ones are rejected before the engine.
    let before = engine.methods().len();
    for (tool, args) in [
        ("prefab_read", json!({})),
        ("prefab_read", json!({"prefab": "a", "colour": 1})),
        ("prefab_read", json!({"prefab": 3})),
        ("prefab_create_variant", json!({"base": "a"})),
        (
            "prefab_create_variant",
            json!({"path": "assets/x.prefab.json"}),
        ),
        (
            "prefab_create_variant",
            json!({"base": "a", "path": "b", "overrides": "no"}),
        ),
    ] {
        let mut req = CallToolRequestParams::new(tool);
        req = req.with_arguments(args.as_object().unwrap().clone());
        let rejected = client
            .call_tool(req)
            .await
            .map_or(true, |r| r.is_error == Some(true));
        assert!(rejected, "{tool} {args} should be rejected");
    }
    assert_eq!(engine.methods().len(), before);
    client.cancel().await.unwrap();
}
