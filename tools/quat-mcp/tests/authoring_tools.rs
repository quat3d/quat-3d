//! The project-authoring tools (issue #335) end to end against the mock
//! engine: listed with descriptions, parameters forwarded as the engine
//! methods take them, engine errors relayed.

mod common;

use std::sync::Arc;
use std::time::Duration;

use common::{Action, MockEngine};
use quat_mcp::{EngineClient, EngineConfig, QuatServer};
use rmcp::model::{CallToolRequestParams, CallToolResult};
use rmcp::service::RunningService;
use rmcp::{RoleClient, ServiceExt};
use serde_json::{Value, json};

const TOOLS: [(&str, &str); 5] = [
    ("input_define", "input.define"),
    ("input_remove", "input.remove"),
    ("project_set", "project.set"),
    ("asset_read_text", "asset.read_text"),
    ("asset_write_text", "asset.write_text"),
];

fn handler(method: &str, params: &Value) -> Action {
    match method {
        "asset.write_text" if params["path"] == "assets/scripts/x.json" => Action::Error(
            -32602,
            "path: 'assets/scripts/x.json' is outside assets/data/".into(),
        ),
        "input.define" | "input.remove" | "project.set" | "asset.read_text"
        | "asset.write_text" | "project.build" => Action::Reply(json!({"ok": true})),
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
async fn authoring_tools_are_listed_and_forward_their_parameters() {
    let engine = MockEngine::start(None, handler).await;
    let client = connect(&engine.addr_string()).await;
    let tools = client.list_all_tools().await.unwrap();
    for (name, _) in TOOLS {
        let tool = tools
            .iter()
            .find(|t| t.name == name)
            .unwrap_or_else(|| panic!("missing tool {name}"));
        assert!(
            tool.description.as_deref().is_some_and(|d| d.len() > 200),
            "{name} needs its Markdown description"
        );
    }

    let cases = [
        json!({"action": {"name": "dash", "type": "button", "bindings": ["key:shift"]},
               "context": {"name": "build_mode", "exclusive": true}}),
        json!({"action": "dash"}),
        json!({"version": "1.1.0", "icon": null, "window": {"width": 1920}}),
        json!({"path": "assets/data/units.json"}),
        json!({"path": "assets/data/units.json", "text": "{\"hp\": 10}"}),
    ];
    for ((tool, method), args) in TOOLS.iter().zip(cases) {
        // project_set asks first; this client cannot be asked, so it confirms
        // up front, and `confirm` is not forwarded to the engine.
        let mut sent = args.clone();
        if *tool == "project_set" {
            sent["confirm"] = json!(true);
        }
        let r = call(&client, tool, sent).await;
        assert_eq!(r.is_error, Some(false), "{tool}: {}", text(&r));
        assert_eq!(engine.last_params(method), Some(args), "{tool}");
    }

    let r = call(
        &client,
        "project_build",
        json!({"project": "games/coin-collector"}),
    )
    .await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(
        engine.last_params("project.build"),
        Some(json!({"project": "games/coin-collector"}))
    );
    client.cancel().await.unwrap();
}

#[tokio::test]
async fn project_set_asks_before_rewriting_game_json() {
    let engine = MockEngine::start(None, handler).await;
    let client = connect(&engine.addr_string()).await;
    let before = engine.methods().len();
    let r = call(&client, "project_set", json!({"version": "2.0.0"})).await;
    assert_eq!(r.is_error, Some(true), "{}", text(&r));
    assert!(text(&r).contains("version: 2.0.0"), "{}", text(&r));
    assert_eq!(engine.methods().len(), before, "nothing reached the engine");
    client.cancel().await.unwrap();
}

#[tokio::test]
async fn authoring_errors_reach_the_model() {
    let engine = MockEngine::start(None, handler).await;
    let client = connect(&engine.addr_string()).await;
    let r = call(
        &client,
        "asset_write_text",
        json!({"path": "assets/scripts/x.json", "text": "{}"}),
    )
    .await;
    assert_eq!(r.is_error, Some(true));
    assert!(text(&r).contains("outside assets/data/"), "{}", text(&r));

    let before = engine.methods().len();
    let r = call(&client, "project_set", json!({"confirm": true})).await;
    assert_eq!(r.is_error, Some(true));
    assert!(text(&r).contains("give the game.json fields"));
    assert_eq!(engine.methods().len(), before);
    client.cancel().await.unwrap();
}
