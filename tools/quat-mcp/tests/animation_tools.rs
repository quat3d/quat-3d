//! `animation_pose` (issue #333), the state machine and audio mix tools
//! (#336) end to end against the mock engine: listed with their
//! descriptions, forward their parameters, relay engine errors.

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
        "animation.pose" if params["entity"] == "rock" => Action::Error(
            -32602,
            "entity: 'rock' has no skinned mesh in its subtree".into(),
        ),
        "animation.pose" => Action::Reply(json!({
            "entity": 3, "space": params.get("space").cloned().unwrap_or(json!("world")),
            "skins": [{"entity": 4, "name": "hero_mesh", "joint_count": 1, "posed": true,
                       "joints": [{"index": 0, "name": "Hips", "parent": -1,
                                   "position": [0, 1, 0], "rotation": [0, 0, 0],
                                   "quaternion": [0, 0, 0, 1], "scale": [1, 1, 1]}]}]})),
        "animation.params" | "animation.set_params" => Action::Reply(json!({
            "entity": 3, "current": "idle", "state_time": 0.5,
            "parameters": {"speed": 0}, "states": ["idle", "run"]})),
        "audio.mix" | "audio.set_mix" => Action::Reply(json!({"buses": {
            "master": {"volume": 1, "muted": false}, "music": {"volume": 0.5, "muted": false}}})),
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
async fn animation_pose_is_listed_and_forwards_its_parameters() {
    let engine = MockEngine::start(None, handler).await;
    let client = connect(&engine.addr_string()).await;
    let tools = client.list_all_tools().await.unwrap();
    let tool = tools
        .iter()
        .find(|t| t.name == "animation_pose")
        .expect("animation_pose is listed");
    assert!(
        tool.description
            .as_deref()
            .is_some_and(|d| d.contains("posed: false") && d.contains("quaternion")),
        "animation_pose needs its Markdown description"
    );
    assert_eq!(
        tool.annotations.as_ref().and_then(|a| a.read_only_hint),
        Some(true)
    );

    let args = json!({"entity": "hero", "joints": ["Hips"], "space": "local"});
    let r = call(&client, "animation_pose", args.clone()).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert!(text(&r).contains("\"Hips\""));
    assert_eq!(engine.last_params("animation.pose"), Some(args));

    let r = call(&client, "animation_pose", json!({"entity": "rock"})).await;
    assert_eq!(r.is_error, Some(true));
    assert!(text(&r).contains("no skinned mesh"), "{}", text(&r));
    client.cancel().await.unwrap();
}

#[tokio::test]
async fn state_machine_and_mix_tools_forward_their_parameters() {
    let engine = MockEngine::start(None, handler).await;
    let client = connect(&engine.addr_string()).await;
    let tools = client.list_all_tools().await.unwrap();
    for name in [
        "animation_params",
        "animation_set_params",
        "audio_mix",
        "audio_set_mix",
    ] {
        let tool = tools.iter().find(|t| t.name == name).expect(name);
        assert!(
            tool.description.as_deref().is_some_and(|d| d.len() > 200),
            "{name} needs its Markdown description"
        );
    }

    let r = call(&client, "animation_params", json!({"entity": "hero"})).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(
        engine.last_params("animation.params"),
        Some(json!({"entity": "hero"}))
    );

    let r = call(
        &client,
        "animation_set_params",
        json!({"entity": 3, "parameters": {"speed": 2.5, "armed": true}, "state": "run"}),
    )
    .await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(
        engine.last_params("animation.set_params"),
        Some(json!({"entity": 3, "parameters": {"armed": true, "speed": 2.5}, "state": "run"}))
    );

    let r = call(&client, "audio_mix", json!({})).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    let r = call(
        &client,
        "audio_set_mix",
        json!({"buses": {"music": {"volume": 0.5}}}),
    )
    .await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(
        engine.last_params("audio.set_mix"),
        Some(json!({"buses": {"music": {"volume": 0.5}}}))
    );
    client.cancel().await.unwrap();
}
