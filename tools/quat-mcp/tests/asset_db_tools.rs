//! The asset identity tools (`asset_info`, `asset_mint`, `asset_resolve`)
//! end to end against the mock engine.

mod common;

use std::sync::Arc;
use std::time::Duration;

use common::{Action, MockEngine};
use quat_mcp::{EngineClient, EngineConfig, QuatServer};
use rmcp::model::{CallToolRequestParams, CallToolResult};
use rmcp::service::RunningService;
use rmcp::{RoleClient, ServiceExt};
use serde_json::{Value, json};

const GUID: &str = "5f0c3e9a4b7d4c2e8a1d6b93f27e40c1";

/// A mock engine implementing the asset database methods.
fn handler(method: &str, params: &Value) -> Action {
    match method {
        "asset.info" if params["path"] == "assets/nope.png" => Action::Error(
            -32003,
            "path: no asset 'assets/nope.png' under the asset roots".into(),
        ),
        "asset.info" => Action::Reply(json!({
            "guid": GUID, "path": "assets/a.png", "kind": "texture", "managed": true, "import": {}})),
        "asset.mint" => Action::Reply(json!({
            "guid": GUID, "path": params["path"], "kind": "texture", "created": true})),
        "asset.references" => Action::Reply(json!({
            "guid": GUID, "path": params["path"], "scenes": [{"scene": "assets/scenes/a.json",
            "sites": ["entities[0] 'Music' audio_source.clip"]}], "scripts": []})),
        "asset.migrate" => Action::Reply(json!({
            "dry_run": params["dry_run"].as_bool().unwrap_or(true), "changed": false, "minted": [],
            "minted_total": 0, "scenes": [], "scenes_total": 0, "warnings": []})),
        "asset.move" => Action::Reply(json!({
            "moved": [{"guid": GUID, "from": params["from"], "to": params["to"]}], "moved_total": 1})),
        "asset.duplicate" => Action::Reply(json!({
            "created": [{"guid": GUID, "from": params["from"], "to": params["to"]}], "created_total": 1})),
        "asset.delete" => Action::Reply(json!({
            "deleted": false, "path": "assets/a.png",
            "referenced_by": {"scenes": [{"scene": "assets/scenes/a.json", "sites": ["entities[0] audio_source.clip"]}], "scripts": []}})),
        "asset.set_import" => Action::Reply(json!({
            "guid": GUID, "path": params["path"], "kind": "texture", "import": params["import"],
            "changed": true, "stale": false})),
        "asset.cook_job" => Action::Reply(json!({
            "id": params["id"], "path": "assets/m.glb", "state": "running"})),
        "asset.resolve" => Action::Reply(json!({"resolved": [
            {"guid": GUID, "path": "assets/a.png", "state": "stale_hint", "managed": true, "kind": "texture"}]})),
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
async fn asset_identity_tools_are_listed_with_descriptions() {
    let engine = MockEngine::start(None, handler).await;
    let client = connect(&engine.addr_string()).await;
    let tools = client.list_all_tools().await.unwrap();
    for name in [
        "asset_info",
        "asset_mint",
        "asset_resolve",
        "asset_references",
        "asset_migrate",
        "asset_move",
        "asset_duplicate",
        "asset_delete",
        "asset_set_import",
        "asset_cook_job",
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
    let info = tools.iter().find(|t| t.name == "asset_info").unwrap();
    assert_eq!(
        info.annotations.as_ref().and_then(|a| a.read_only_hint),
        Some(true)
    );
    let mint = tools.iter().find(|t| t.name == "asset_mint").unwrap();
    assert_eq!(
        mint.annotations.as_ref().and_then(|a| a.read_only_hint),
        Some(false)
    );
    client.cancel().await.unwrap();
}

#[tokio::test]
async fn asset_tools_forward_typed_params() {
    let engine = MockEngine::start(None, handler).await;
    let client = connect(&engine.addr_string()).await;

    let r = call(&client, "asset_info", json!({"guid": GUID})).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert!(text(&r).contains("assets/a.png"), "{}", text(&r));
    assert_eq!(
        engine.last_params("asset.info"),
        Some(json!({"guid": GUID}))
    );

    let r = call(&client, "asset_mint", json!({"path": "assets/b.png"})).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(
        engine.last_params("asset.mint"),
        Some(json!({"path": "assets/b.png"}))
    );

    let r = call(
        &client,
        "asset_set_import",
        json!({"path": "assets/a.png", "import": {"max_size": 1024}}),
    )
    .await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(
        engine.last_params("asset.set_import"),
        Some(json!({"path": "assets/a.png", "import": {"max_size": 1024}}))
    );
    let r = call(
        &client,
        "asset_cook_job",
        json!({"id": "cook-1", "cancel": true}),
    )
    .await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(
        engine.last_params("asset.cook_job"),
        Some(json!({"id": "cook-1", "cancel": true}))
    );
    let r = call(
        &client,
        "asset_move",
        json!({"from": "assets/a.png", "to": "assets/b.png"}),
    )
    .await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(
        engine.last_params("asset.move"),
        Some(json!({"from": "assets/a.png", "to": "assets/b.png"}))
    );
    let r = call(
        &client,
        "asset_duplicate",
        json!({"from": "assets/a.png", "to": "assets/c.png"}),
    )
    .await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(
        engine.last_params("asset.duplicate"),
        Some(json!({"from": "assets/a.png", "to": "assets/c.png"}))
    );
    // A refused delete is an answer, not an error: the referrers come back for the model to act on.
    let r = call(&client, "asset_delete", json!({"path": "assets/a.png"})).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert!(text(&r).contains("referenced_by"), "{}", text(&r));
    assert_eq!(
        engine.last_params("asset.delete"),
        Some(json!({"path": "assets/a.png"}))
    );

    // A reference is a path, "guid:<hex>" or an object; all reach the engine as written.
    let refs = json!([
        "assets/a.png",
        format!("guid:{GUID}"),
        {"guid": GUID, "path": "assets/old/a.png"}
    ]);
    let r = call(&client, "asset_resolve", json!({"refs": refs})).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert!(text(&r).contains("stale_hint"), "{}", text(&r));
    assert_eq!(
        engine.last_params("asset.resolve"),
        Some(json!({"refs": refs}))
    );
    // The whole-project tools forward as given; migrate defaults to a dry run engine-side.
    let r = call(&client, "asset_references", json!({"path": "assets/a.png"})).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert!(text(&r).contains("audio_source.clip"), "{}", text(&r));
    assert_eq!(
        engine.last_params("asset.references"),
        Some(json!({"path": "assets/a.png"}))
    );
    let r = call(&client, "asset_migrate", json!({})).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(engine.last_params("asset.migrate"), Some(json!({})));
    let r = call(&client, "asset_migrate", json!({"dry_run": false})).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(
        engine.last_params("asset.migrate"),
        Some(json!({"dry_run": false}))
    );
    client.cancel().await.unwrap();
}

#[tokio::test]
async fn asset_tool_errors_reach_the_model() {
    let engine = MockEngine::start(None, handler).await;
    let client = connect(&engine.addr_string()).await;

    let r = call(&client, "asset_info", json!({"path": "assets/nope.png"})).await;
    assert_eq!(r.is_error, Some(true));
    assert!(text(&r).contains("no asset"), "{}", text(&r));

    // Unknown fields, a missing path and a malformed reference are rejected before the engine.
    let before = engine.methods().len();
    for (tool, args) in [
        ("asset_info", json!({"id": 3})),
        ("asset_mint", json!({})),
        ("asset_move", json!({"from": "assets/a.png"})),
        ("asset_delete", json!({"force": "yes"})),
        ("asset_set_import", json!({"path": "assets/a.png"})),
        ("asset_cook_job", json!({"cancel": "yes"})),
        ("asset_resolve", json!({"refs": [3]})),
        ("asset_resolve", json!({"refs": [{"uid": "x"}]})),
        ("asset_references", json!({"colour": 1})),
        ("asset_migrate", json!({"dry_run": "yes"})),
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
