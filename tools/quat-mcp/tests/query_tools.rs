//! `scene_query` (issue #326) end to end against the mock engine: the tool
//! is listed with its predicate schema, forwards the query unchanged
//! (reserved words `where` and `box` included) and relays engine errors.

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
        "scene.query" if params["all"] == json!(["lamp"]) => Action::Error(
            -32602,
            "all[0]: unknown component 'lamp' (known: transform, primitive)".into(),
        ),
        "scene.query" => Action::Reply(json!({
            "total": 1, "scanned": 4, "next_cursor": null, "next_offset": null,
            "entities": [{"id": 7, "name": "unit7", "world_position": [1, 0, 0],
                          "distance": 1.0, "values": {"health.hp": 4}}]})),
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
async fn scene_query_is_listed_with_its_predicate_schema() {
    let engine = MockEngine::start(None, handler).await;
    let client = connect(&engine.addr_string()).await;
    let tools = client.list_all_tools().await.unwrap();
    let tool = tools
        .iter()
        .find(|t| t.name == "scene_query")
        .expect("scene_query is listed");
    assert!(
        tool.description
            .as_deref()
            .is_some_and(|d| d.contains("next_offset") && d.contains("{not:")),
        "scene_query needs its Markdown description"
    );
    let schema = serde_json::to_string(&tool.input_schema).unwrap();
    for word in ["where", "near", "box", "fields", "exists"] {
        assert!(schema.contains(word), "{word} missing from the schema");
    }
    assert_eq!(
        tool.annotations.as_ref().and_then(|a| a.read_only_hint),
        Some(true)
    );
    client.cancel().await.unwrap();
}

#[tokio::test]
async fn scene_query_forwards_the_query() {
    let engine = MockEngine::start(None, handler).await;
    let client = connect(&engine.addr_string()).await;
    let query = json!({
        "all": ["unit"],
        "where": [{"or": [
            {"component": "health", "field": "hp", "op": "lt", "value": 10},
            {"not": {"component": "unit", "op": "exists"}}
        ]}],
        "near": {"point": [0.0, 0.0, 0.0], "radius": 50.0},
        "box": {"min": [-5.0, -5.0, -5.0], "max": [5.0, 5.0, 5.0]},
        "sort": "distance",
        "cursor": "d:7:3f800000",
        "limit": 10,
        "fields": ["health.hp"],
        "components": true
    });
    let r = call(&client, "scene_query", query.clone()).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert!(text(&r).contains("\"unit7\""));
    assert_eq!(engine.last_params("scene.query"), Some(query));
    client.cancel().await.unwrap();
}

#[tokio::test]
async fn scene_query_relays_engine_errors_and_rejects_bad_sorts() {
    let engine = MockEngine::start(None, handler).await;
    let client = connect(&engine.addr_string()).await;
    let r = call(&client, "scene_query", json!({"all": ["lamp"]})).await;
    assert_eq!(r.is_error, Some(true));
    assert!(
        text(&r).contains("all[0]: unknown component 'lamp'"),
        "{}",
        text(&r)
    );

    let before = engine.methods().len();
    let mut req = CallToolRequestParams::new("scene_query");
    req = req.with_arguments(json!({"sort": "random"}).as_object().unwrap().clone());
    let rejected = client
        .call_tool(req)
        .await
        .map_or(true, |r| r.is_error == Some(true));
    assert!(rejected);
    assert_eq!(engine.methods().len(), before);
    client.cancel().await.unwrap();
}
