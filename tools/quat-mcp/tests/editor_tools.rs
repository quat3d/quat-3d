//! The editor tools (`editor_selection`, `editor_select`, issue #279) end to
//! end against the mock engine.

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
        "editor.selection.get" => Action::Reply(json!({"entity": 7, "name": "crate"})),
        "editor.select" if params["entity"] == "nobody" => {
            Action::Error(-32004, "entity: no entity named 'nobody'".into())
        }
        "editor.select" => Action::Reply(json!({"entity": params["entity"]})),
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
async fn editor_tools_forward_and_keep_null_apart_from_missing() {
    let engine = MockEngine::start(None, handler).await;
    let client = connect(&engine.addr_string()).await;

    let r = call(&client, "editor_selection", json!({})).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert!(text(&r).contains("\"crate\""), "{}", text(&r));

    let r = call(
        &client,
        "editor_select",
        json!({"entity": "crate", "frame": true}),
    )
    .await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(
        engine.last_params("editor.select"),
        Some(json!({"entity": "crate", "frame": true}))
    );

    let r = call(&client, "editor_select", json!({"entity": null})).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(
        engine.last_params("editor.select"),
        Some(json!({"entity": null}))
    );

    let r = call(&client, "editor_select", json!({"entity": "nobody"})).await;
    assert_eq!(r.is_error, Some(true));
    assert!(
        text(&r).contains("no entity named 'nobody'"),
        "{}",
        text(&r)
    );

    // A missing entity is refused before the engine (it is not a deselect).
    let before = engine.methods().len();
    let mut req = CallToolRequestParams::new("editor_select");
    req = req.with_arguments(serde_json::Map::new());
    let refused = client.call_tool(req).await;
    assert!(
        refused.is_err() || refused.as_ref().is_ok_and(|r| r.is_error == Some(true)),
        "{refused:?}"
    );
    assert_eq!(engine.methods().len(), before);
    client.cancel().await.unwrap();
}
