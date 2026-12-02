//! The terrain shape tools (`terrain_get`, `terrain_set`) end to end against
//! the mock engine.

mod common;

use std::path::Path;
use std::sync::Arc;
use std::time::Duration;

use common::{Action, MockEngine};
use quat_mcp::server::AssetConfig;
use quat_mcp::{EngineClient, EngineConfig, QuatServer};
use rmcp::model::{CallToolRequestParams, CallToolResult};
use rmcp::service::RunningService;
use rmcp::{RoleClient, ServiceExt};
use serde_json::{Value, json};

fn terrain() -> Value {
    json!({"present": true, "entity": 3, "regenerating": false, "terrain": {
        "synthesis": "vista", "relief": 2600.0, "ridge_sharpness": 0.6, "world_seed": 42}})
}

/// A mock engine implementing terrain.get / terrain.set (docs/remote-control.md).
fn handler(method: &str, params: &Value) -> Action {
    match method {
        "terrain.get" => Action::Reply(terrain()),
        "terrain.texture_sets" => Action::Reply(json!({"builtin": ["grass"], "project": []})),
        "terrain.set" => {
            let fields = &params["fields"];
            if fields.get("relief").and_then(Value::as_f64) > Some(6000.0) {
                return Action::Error(
                    -32602,
                    "terrain.relief: expected a number in [1, 6000]".into(),
                );
            }
            Action::Reply(json!({"entity": 3, "regenerating": true, "terrain": fields}))
        }
        _ => Action::Error(-32601, format!("unknown method '{method}'")),
    }
}

async fn connect(engine_addr: &str) -> RunningService<RoleClient, ()> {
    connect_in(engine_addr, None).await
}

/// Connects with `root` as the project root (project texture sets).
async fn connect_in(engine_addr: &str, root: Option<&Path>) -> RunningService<RoleClient, ()> {
    let mut cfg = EngineConfig::new(engine_addr);
    cfg.timeout = Duration::from_secs(5);
    let mut server = QuatServer::new(Arc::new(EngineClient::new(cfg)), Duration::from_secs(10));
    if let Some(root) = root {
        server = server.with_assets(AssetConfig {
            project_root: root.to_path_buf(),
            ..AssetConfig::default()
        });
    }
    let (server_io, client_io) = tokio::io::duplex(1 << 20);
    tokio::spawn(async move {
        let running = server.serve(server_io).await.expect("server starts");
        let _ = running.waiting().await;
    });
    common::client(client_io).await
}

async fn call(
    client: &RunningService<RoleClient, ()>,
    tool: &str,
    args: Value,
) -> Option<CallToolResult> {
    let mut req = CallToolRequestParams::new(tool.to_owned());
    if let Value::Object(map) = args {
        req = req.with_arguments(map);
    }
    client.call_tool(req).await.ok()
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
async fn terrain_shape_tools_are_listed_with_their_fields() {
    let engine = MockEngine::start(None, handler).await;
    let client = connect(&engine.addr_string()).await;
    let tools = client.list_all_tools().await.unwrap();
    for name in ["terrain_get", "terrain_set"] {
        let tool = tools
            .iter()
            .find(|t| t.name == name)
            .unwrap_or_else(|| panic!("missing tool {name}"));
        assert!(
            tool.description.as_deref().is_some_and(|d| d.len() > 80),
            "{name} description"
        );
    }
    let set = tools.iter().find(|t| t.name == "terrain_set").unwrap();
    let schema = serde_json::to_string(&set.input_schema).unwrap();
    for field in [
        "synthesis",
        "relief",
        "ridge_sharpness",
        "world_seed",
        "erosion_steps",
        "erosion_rate",
    ] {
        assert!(schema.contains(field), "terrain_set lacks {field}");
    }
    client.cancel().await.unwrap();
}

#[tokio::test]
async fn terrain_shape_tools_forward_and_validate() {
    let engine = MockEngine::start(None, handler).await;
    let client = connect(&engine.addr_string()).await;

    let r = call(&client, "terrain_get", json!({})).await.unwrap();
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert!(text(&r).contains("vista"));

    let r = call(
        &client,
        "terrain_set",
        json!({"fields": {"synthesis": "vista", "relief": 2500, "world_seed": 7}}),
    )
    .await
    .unwrap();
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    let sent = engine.last_params("terrain.set").expect("forwarded");
    assert_eq!(sent["fields"]["relief"], json!(2500.0));
    assert_eq!(sent["fields"]["synthesis"], json!("vista"));

    // The engine's precise error comes back as a tool error.
    let r = call(&client, "terrain_set", json!({"fields": {"relief": 9000}}))
        .await
        .unwrap();
    assert_eq!(r.is_error, Some(true));
    assert!(text(&r).contains("relief"), "{}", text(&r));

    // Rejected before reaching the engine: nothing to change, unknown field, bad enum.
    let r = call(&client, "terrain_set", json!({"fields": {}})).await;
    assert!(r.is_none_or(|r| r.is_error == Some(true)));
    let r = call(&client, "terrain_set", json!({"fields": {"relief_m": 1}})).await;
    assert!(r.is_none_or(|r| r.is_error == Some(true)));
    let r = call(
        &client,
        "terrain_set",
        json!({"fields": {"synthesis": "fractal"}}),
    )
    .await;
    assert!(r.is_none_or(|r| r.is_error == Some(true)));
    client.cancel().await.unwrap();
}

#[tokio::test]
async fn terrain_set_checks_project_texture_sets_before_the_engine() {
    let engine = MockEngine::start(None, handler).await;
    let project = tempfile::tempdir().unwrap();
    let client = connect_in(&engine.addr_string(), Some(project.path())).await;

    // A folder that is not in the project: a precise error, nothing sent.
    let missing =
        json!({"fields": {"material": {"layers": [{"texture": "assets/imported/rock"}]}}});
    let r = call(&client, "terrain_set", missing).await.unwrap();
    assert_eq!(r.is_error, Some(true));
    assert!(
        text(&r).contains("no folder 'assets/imported/rock'"),
        "{}",
        text(&r)
    );
    assert!(engine.last_params("terrain.set").is_none());

    // Not a folder under assets/.
    let bad = json!({"fields": {"material": {"layers": [{"texture": "../rock/x"}]}}});
    let r = call(&client, "terrain_set", bad).await.unwrap();
    assert_eq!(r.is_error, Some(true));
    assert!(
        text(&r).contains("not a project texture-set folder"),
        "{}",
        text(&r)
    );

    // An already cooked set goes straight to the engine (no quat-cook needed).
    let dir = project.path().join("assets/imported/rock");
    std::fs::create_dir_all(&dir).unwrap();
    for f in ["albedo.ktx2", "normal.ktx2", "packed.ktx2"] {
        std::fs::write(dir.join(f), b"k").unwrap();
    }
    let ok = json!({"fields": {"material": {"preset": "alpine",
                                            "layers": [{"texture": "assets/imported/rock"}]}}});
    let r = call(&client, "terrain_set", ok).await.unwrap();
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert!(!text(&r).contains("cooked_texture_sets"));
    let sent = engine.last_params("terrain.set").expect("forwarded");
    assert_eq!(
        sent["fields"]["material"]["layers"][0]["texture"],
        json!("assets/imported/rock")
    );

    let r = call(&client, "terrain_texture_sets", json!({}))
        .await
        .unwrap();
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert!(text(&r).contains("grass"));
    client.cancel().await.unwrap();
}
