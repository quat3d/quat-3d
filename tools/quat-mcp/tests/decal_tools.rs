//! The decal tools (`decal_place`, `decal_edit`, `decal_remove`,
//! `decal_query`), end to end against the mock engine.

mod common;

use std::sync::Arc;
use std::time::Duration;

use common::{Action, MockEngine};
use quat_mcp::{EngineClient, EngineConfig, QuatServer};
use rmcp::model::{CallToolRequestParams, CallToolResult};
use rmcp::service::RunningService;
use rmcp::{RoleClient, ServiceExt};
use serde_json::{Value, json};

fn report() -> Value {
    json!({"entity": 7, "name": "oil", "position": [1.0, 0.0, 2.0], "normal": [0.0, 1.0, 0.0],
           "size": [2.0, 2.0], "depth": 0.5, "rotation_deg": 0.0,
           "decal": {"opacity": 1.0, "channels": ["albedo", "normal", "roughness"]}})
}

/// A mock engine implementing decal.* (docs/remote-control.md, "Decals").
fn decal_handler(method: &str, params: &Value) -> Action {
    match method {
        "decal.place" | "decal.edit" => {
            if params.get("roughness").and_then(Value::as_f64) == Some(3.0) {
                return Action::Error(
                    -32602,
                    "decal.roughness: expected a number in [0, 1]".into(),
                );
            }
            Action::Reply(report())
        }
        "decal.remove" => Action::Reply(json!({"removed": true, "destroyed": true})),
        "decal.query" => Action::Reply(json!({"decals": [report()], "total": 1})),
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
    client
        .call_tool(req)
        .await
        .map_or(true, |r| r.is_error == Some(true))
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
async fn decal_tools_are_listed_with_their_fields() {
    let engine = MockEngine::start(None, decal_handler).await;
    let client = connect(&engine.addr_string()).await;
    let tools = client.list_all_tools().await.unwrap();
    for name in ["decal_place", "decal_edit", "decal_remove", "decal_query"] {
        let tool = tools
            .iter()
            .find(|t| t.name == name)
            .unwrap_or_else(|| panic!("missing tool {name}"));
        assert!(
            tool.description.as_deref().is_some_and(|d| d.len() > 80),
            "{name} needs an LLM-oriented description"
        );
    }
    let place = tools.iter().find(|t| t.name == "decal_place").unwrap();
    let schema = serde_json::to_string(&place.input_schema).unwrap();
    for field in [
        "position",
        "normal",
        "size",
        "depth",
        "rotation_deg",
        "albedo",
        "normal_map",
        "orm",
        "channels",
        "angle_fade",
        "sort_order",
        "fade_distance",
    ] {
        assert!(schema.contains(field), "decal_place lacks {field}");
    }
    client.cancel().await.unwrap();
}

#[tokio::test]
async fn decal_tools_forward_to_the_engine() {
    let engine = MockEngine::start(None, decal_handler).await;
    let client = connect(&engine.addr_string()).await;

    let r = call(
        &client,
        "decal_place",
        json!({"position": [1, 0, 2], "size": [2, 1], "albedo": "assets/decals/oil.png",
               "channels": ["albedo", "roughness"], "sort_order": 2}),
    )
    .await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(
        engine.last_params("decal.place"),
        Some(json!({"position": [1.0, 0.0, 2.0], "size": [2.0, 1.0],
                    "albedo": "assets/decals/oil.png", "channels": ["albedo", "roughness"],
                    "sort_order": 2}))
    );

    let r = call(&client, "decal_edit", json!({"entity": 7, "opacity": 0.5})).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(
        engine.last_params("decal.edit"),
        Some(json!({"entity": 7, "opacity": 0.5}))
    );

    let r = call(
        &client,
        "decal_edit",
        json!({"entity": "oil", "roughness": 3}),
    )
    .await;
    assert_eq!(r.is_error, Some(true));
    assert!(text(&r).contains("roughness"), "{}", text(&r));

    let r = call(&client, "decal_query", json!({"at": [1, 0, 2]})).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert!(text(&r).contains("\"total\""), "{}", text(&r));

    let r = call(&client, "decal_remove", json!({"entity": 7})).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(
        engine.last_params("decal.remove"),
        Some(json!({"entity": 7}))
    );

    // Refused before reaching the engine.
    assert!(rejected(&client, "decal_place", json!({"size": 1})).await);
    assert!(
        rejected(
            &client,
            "decal_place",
            json!({"position": [0, 0, 0], "glow": 1})
        )
        .await
    );
    assert!(
        rejected(
            &client,
            "decal_query",
            json!({"at": [0, 0, 0], "near": [0, 0, 0]})
        )
        .await
    );
    assert!(rejected(&client, "decal_edit", json!({"opacity": 0.5})).await);
    client.cancel().await.unwrap();
}
