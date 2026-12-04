//! The ocean tools (`ocean_get`, `ocean_set`, `ocean_height`,
//! `ocean_velocity`, `ocean_buoyancy`), end to end
//! against the mock engine.

mod common;

use std::sync::Arc;
use std::time::Duration;

use common::{Action, MockEngine};
use quat_mcp::{EngineClient, EngineConfig, QuatServer};
use rmcp::model::{CallToolRequestParams, CallToolResult};
use rmcp::service::RunningService;
use rmcp::{RoleClient, ServiceExt};
use serde_json::{Value, json};

fn ocean() -> Value {
    json!({"in_scene": true, "entity": 3, "enabled": true, "sea_level": 0.0,
           "wind_speed": 10.0, "significant_height_m": 2.1, "peak_period_s": 6.2})
}

/// A mock engine implementing ocean.get / ocean.set / ocean.height /
/// ocean.velocity / ocean.buoyancy (docs/remote-control.md).
fn ocean_handler(method: &str, params: &Value) -> Action {
    match method {
        "ocean.get" => Action::Reply(ocean()),
        "ocean.set" => {
            if params.get("resolution").and_then(Value::as_u64) == Some(100) {
                return Action::Error(-32602, "ocean.resolution: expected a power of two".into());
            }
            Action::Reply(ocean())
        }
        "ocean.height" => {
            if params.get("points").is_some() {
                Action::Reply(json!({"heights": [0.5, -0.25]}))
            } else {
                Action::Reply(json!({"height": 0.5}))
            }
        }
        "ocean.velocity" => {
            if params.get("points").is_some() {
                Action::Reply(json!({"velocities": [[0.5, 0.1, -0.2], [0.0, -0.3, 0.1]]}))
            } else {
                Action::Reply(json!({"velocity": [0.5, 0.1, -0.2]}))
            }
        }
        "ocean.buoyancy" => {
            if params.get("entity") == Some(&json!("Lamp")) {
                return Action::Error(
                    -32602,
                    "entity 4: the entity has no buoyancy component".into(),
                );
            }
            Action::Reply(
                json!({"entity": 7, "simulated": true, "submerged_fraction": 0.24,
                                  "force": [0.0, 7848.0, 0.0]}),
            )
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
async fn ocean_tools_are_listed_with_their_fields() {
    let engine = MockEngine::start(None, ocean_handler).await;
    let client = connect(&engine.addr_string()).await;
    let tools = client.list_all_tools().await.unwrap();
    for name in [
        "ocean_get",
        "ocean_set",
        "ocean_height",
        "ocean_velocity",
        "ocean_buoyancy",
    ] {
        let tool = tools
            .iter()
            .find(|t| t.name == name)
            .unwrap_or_else(|| panic!("missing tool {name}"));
        assert!(
            tool.description.as_deref().is_some_and(|d| d.len() > 80),
            "{name} needs an LLM-oriented description"
        );
    }
    let set = tools.iter().find(|t| t.name == "ocean_set").unwrap();
    let schema = serde_json::to_string(&set.input_schema).unwrap();
    for field in [
        "sea_level",
        "wind_from_weather",
        "fetch_km",
        "swell",
        "choppiness",
        "cascade_m",
        "absorption",
        "foam",
        "wake_foam",
        "density_kg_m3",
        "physics_cascades",
    ] {
        assert!(schema.contains(field), "ocean_set lacks {field}");
    }
    client.cancel().await.unwrap();
}

#[tokio::test]
async fn ocean_tools_forward_to_the_engine() {
    let engine = MockEngine::start(None, ocean_handler).await;
    let client = connect(&engine.addr_string()).await;

    let r = call(&client, "ocean_get", json!({})).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert!(text(&r).contains("significant_height_m"), "{}", text(&r));

    let r = call(
        &client,
        "ocean_set",
        json!({"wind_from_weather": false, "wind_speed": 14, "sea_level": -1.5,
               "cascade_m": [400, 70, 12]}),
    )
    .await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(
        engine.last_params("ocean.set"),
        Some(
            json!({"wind_from_weather": false, "wind_speed": 14.0, "sea_level": -1.5,
                    "cascade_m": [400.0, 70.0, 12.0]})
        )
    );

    let r = call(&client, "ocean_height", json!({"x": 3, "z": -4})).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(
        engine.last_params("ocean.height"),
        Some(json!({"x": 3.0, "z": -4.0}))
    );
    let r = call(&client, "ocean_height", json!({"points": [[0, 0], [5, 5]]})).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert!(text(&r).contains("heights"), "{}", text(&r));

    let r = call(&client, "ocean_velocity", json!({"x": 1, "z": 2})).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert!(text(&r).contains("velocity"), "{}", text(&r));
    assert_eq!(
        engine.last_params("ocean.velocity"),
        Some(json!({"x": 1.0, "z": 2.0}))
    );
    let r = call(
        &client,
        "ocean_velocity",
        json!({"points": [[0, 0], [5, 5]]}),
    )
    .await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert!(text(&r).contains("velocities"), "{}", text(&r));

    let r = call(&client, "ocean_buoyancy", json!({"entity": "Crate"})).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert!(text(&r).contains("submerged_fraction"), "{}", text(&r));
    assert_eq!(
        engine.last_params("ocean.buoyancy"),
        Some(json!({"entity": "Crate"}))
    );
    client.cancel().await.unwrap();
}

#[tokio::test]
async fn ocean_errors_reach_the_model() {
    let engine = MockEngine::start(None, ocean_handler).await;
    let client = connect(&engine.addr_string()).await;

    let r = call(&client, "ocean_set", json!({"resolution": 100})).await;
    assert_eq!(r.is_error, Some(true));
    assert!(text(&r).contains("power of two"), "{}", text(&r));

    // Contradictions and unknown fields never reach the engine.
    let before = engine.methods().len();
    let r = call(&client, "ocean_height", json!({"x": 1, "points": [[0, 0]]})).await;
    assert_eq!(r.is_error, Some(true));
    assert!(text(&r).contains("either"), "{}", text(&r));
    let r = call(&client, "ocean_height", json!({"x": 1})).await;
    assert_eq!(r.is_error, Some(true));
    assert!(text(&r).contains("both"), "{}", text(&r));
    assert!(rejected(&client, "ocean_set", json!({"tide": 1})).await);
    assert!(rejected(&client, "ocean_buoyancy", json!({})).await);
    let r = call(&client, "ocean_velocity", json!({"z": 1})).await;
    assert_eq!(r.is_error, Some(true));
    assert!(text(&r).contains("both"), "{}", text(&r));
    assert!(rejected(&client, "ocean_set", json!({"cascade_m": [1, 2]})).await);
    assert_eq!(engine.methods().len(), before);
    let r = call(&client, "ocean_buoyancy", json!({"entity": "Lamp"})).await;
    assert_eq!(r.is_error, Some(true));
    assert!(text(&r).contains("no buoyancy"), "{}", text(&r));
    client.cancel().await.unwrap();
}
