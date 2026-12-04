//! The deterministic-simulation tools (`sim_status` .. `sim_replay`,
//! `units_spawn`, `units_query`; ROADMAP G21.0) end to end against the mock
//! engine.

mod common;

use std::sync::Arc;
use std::time::Duration;

use common::{Action, MockEngine};
use quat_mcp::{EngineClient, EngineConfig, QuatServer};
use rmcp::model::{CallToolRequestParams, CallToolResult};
use rmcp::service::RunningService;
use rmcp::{RoleClient, ServiceExt};
use serde_json::{Value, json};

const TOOLS: [&str; 13] = [
    "rts_map_bake",
    "rts_map_job",
    "rts_map_cancel",
    "rts_map_status",
    "sim_status",
    "sim_step",
    "sim_speed",
    "sim_pause",
    "sim_hash",
    "sim_record",
    "sim_replay",
    "units_spawn",
    "units_query",
];

/// A mock engine implementing the simulation methods.
fn sim_handler(method: &str, params: &Value) -> Action {
    match method {
        "sim.status" => Action::Reply(json!({"running": true, "tick": 12, "tick_hz": 20,
                                             "hash": "0x00000000deadbeef"})),
        "sim.step" => Action::Reply(json!({"tick": 13, "hash": "0x0000000000000001"})),
        "sim.speed" => Action::Reply(json!({"speed": params["factor"]})),
        "sim.pause" => Action::Reply(json!({"paused": params["paused"], "tick": 12})),
        "sim.hash" => Action::Reply(
            json!({"hashes": [{"tick": 12, "hash": "0x00000000deadbeef"}],
                                           "oldest_tick": 0, "tick": 12}),
        ),
        "sim.record" => Action::Reply(json!({"path": params["path"], "ticks": 40, "commands": 3,
                                             "bytes": 900, "start_tick": 0, "end_tick": 40})),
        "sim.replay" => Action::Reply(json!({"ok": false, "tick": 25, "first_mismatch_tick": 25,
                                             "expected": "0x01", "actual": "0x02"})),
        "rts.map.bake" => {
            Action::Reply(json!({"job": 3, "state": "running", "path": params["path"],
                                               "revision": "0x0000000000000009"}))
        }
        "rts.map.job" | "rts.map.cancel" if params["job"] == 999 => Action::Error(
            -32004,
            "rts.map.job.job: no job 999 (unknown, or dropped: the last 16 finished jobs are kept)"
                .into(),
        ),
        "rts.map.job" | "rts.map.cancel" => {
            Action::Reply(json!({"job": params["job"], "state": "done",
                                               "phase": "bake", "rows_done": 2, "rows_total": 2,
                                               "cancel_requested": false,
                                               "result": {"path": "maps/skirmish.rtsmap", "width": 64,
                                                          "height": 64, "source_hash": "0x0000000000000002"}}))
        }
        "rts.map.status" if params["path"] == "missing.rtsmap" => Action::Error(
            -32004,
            "rts.map.status.path: cannot read missing.rtsmap (bake it first with rts.map.bake)"
                .into(),
        ),
        "rts.map.status" => {
            Action::Reply(json!({"path": params["path"], "width": 64, "height": 64,
                                                 "hash": "0x0000000000000001", "stale": false}))
        }
        "units.spawn" if params["def"] == "bad" => Action::Error(
            -32602,
            "units.spawn: give exactly one of positions ([[x, z], ...]) or grid".into(),
        ),
        "units.spawn" => Action::Reply(json!({"tick": 13, "sequence": 0, "count": 4})),
        "units.query" => Action::Reply(json!({"tick": 13, "total": 1, "next_after": null,
            "units": [{"sim_id": 1, "id": 42, "def": "tank", "team": 1, "player": 1,
                       "pos": [1.0, 2.0], "vel": [0.0, 0.0], "facing_deg": 90.0, "radius": 0.5}]})),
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
async fn rts_tools_are_listed_with_descriptions_and_schemas() {
    let engine = MockEngine::start(None, sim_handler).await;
    let client = connect(&engine.addr_string()).await;
    let tools = client.list_all_tools().await.unwrap();
    for name in TOOLS {
        let tool = tools
            .iter()
            .find(|t| t.name == name)
            .unwrap_or_else(|| panic!("missing tool {name}"));
        assert!(
            tool.description.as_deref().is_some_and(|d| d.len() > 120),
            "{name} needs an LLM-oriented description"
        );
    }
    let spawn = tools.iter().find(|t| t.name == "units_spawn").unwrap();
    let schema = serde_json::to_string(&spawn.input_schema).unwrap();
    for field in [
        "def",
        "team",
        "player",
        "positions",
        "grid",
        "facing_deg",
        "radius",
    ] {
        assert!(schema.contains(field), "units_spawn schema lacks {field}");
    }
    let query = tools.iter().find(|t| t.name == "units_query").unwrap();
    let schema = serde_json::to_string(&query.input_schema).unwrap();
    for field in ["region", "rect", "circle", "after", "limit", "ids"] {
        assert!(schema.contains(field), "units_query schema lacks {field}");
    }
    client.cancel().await.unwrap();
}

#[tokio::test]
async fn rts_tools_forward_typed_params() {
    let engine = MockEngine::start(None, sim_handler).await;
    let client = connect(&engine.addr_string()).await;

    let r = call(&client, "sim_status", json!({})).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert!(text(&r).contains("deadbeef"), "{}", text(&r));

    let spawn = json!({"def": "tank", "team": 1, "player": 1,
                       "grid": {"origin": [0.0, 0.0], "cols": 2, "rows": 2, "spacing": 3.0},
                       "facing_deg": 90.0});
    let r = call(&client, "units_spawn", spawn.clone()).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(engine.last_params("units.spawn"), Some(spawn));

    let query = json!({"team": 1, "region": {"circle": {"center": [0.0, 0.0], "radius": 5.0}},
                       "limit": 10});
    let r = call(&client, "units_query", query.clone()).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(engine.last_params("units.query"), Some(query));

    let r = call(&client, "sim_step", json!({"ticks": 5})).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(engine.last_params("sim.step"), Some(json!({"ticks": 5})));

    let r = call(&client, "sim_pause", json!({"paused": true})).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    let r = call(&client, "sim_speed", json!({"factor": 2.0})).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    let r = call(&client, "sim_hash", json!({"range": [3, 9]})).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(
        engine.last_params("sim.hash"),
        Some(json!({"range": [3, 9]}))
    );

    let bake = json!({"path": "maps/skirmish.rtsmap", "origin": [0.0, 0.0], "size": [64, 64],
                      "navmesh": false, "radii_cm": [50, 150, 300, 600], "max_slope_cm_per_m": 119});
    let r = call(&client, "rts_map_bake", bake.clone()).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert!(text(&r).contains("\"job\""), "{}", text(&r));
    assert_eq!(engine.last_params("rts.map.bake"), Some(bake));
    let r = call(&client, "rts_map_job", json!({"job": 3})).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert!(text(&r).contains("source_hash"), "{}", text(&r));
    assert_eq!(engine.last_params("rts.map.job"), Some(json!({"job": 3})));
    let r = call(&client, "rts_map_cancel", json!({"job": 3})).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(
        engine.last_params("rts.map.cancel"),
        Some(json!({"job": 3}))
    );
    let status = json!({"path": "maps/skirmish.rtsmap"});
    let r = call(&client, "rts_map_status", status.clone()).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert!(text(&r).contains("stale"), "{}", text(&r));
    assert_eq!(engine.last_params("rts.map.status"), Some(status));

    let record = json!({"op": "stop", "path": "replays/a.qreplay"});
    let r = call(&client, "sim_record", record.clone()).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert_eq!(engine.last_params("sim.record"), Some(record));

    let replay = json!({"path": "replays/a.qreplay", "verify": false, "mode": "run"});
    let r = call(&client, "sim_replay", replay.clone()).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    assert!(text(&r).contains("first_mismatch_tick"), "{}", text(&r));
    assert_eq!(engine.last_params("sim.replay"), Some(replay));
    client.cancel().await.unwrap();
}

#[tokio::test]
async fn rts_tool_errors_reach_the_model() {
    let engine = MockEngine::start(None, sim_handler).await;
    let client = connect(&engine.addr_string()).await;

    // Engine-side validation: the precise message comes back as an error result.
    let r = call(&client, "units_spawn", json!({"def": "bad"})).await;
    assert_eq!(r.is_error, Some(true));
    assert!(
        text(&r).contains("exactly one of positions"),
        "{}",
        text(&r)
    );

    let r = call(&client, "rts_map_status", json!({"path": "missing.rtsmap"})).await;
    assert_eq!(r.is_error, Some(true));
    assert!(text(&r).contains("bake it first"), "{}", text(&r));
    let r = call(&client, "rts_map_job", json!({"job": 999})).await;
    assert_eq!(r.is_error, Some(true));
    assert!(text(&r).contains("no job 999"), "{}", text(&r));

    // Unknown fields, a missing `def` and a bad `op` are rejected before the engine.
    let before = engine.methods().len();
    for (tool, args) in [
        ("units_spawn", json!({"positions": [[0.0, 0.0]]})),
        ("units_query", json!({"colour": "red"})),
        ("sim_record", json!({"op": "rewind"})),
        ("sim_pause", json!({})),
        (
            "rts_map_bake",
            json!({"path": "a.rtsmap", "size": [1, 2, 3]}),
        ),
        ("rts_map_bake", json!({"size": [8, 8]})),
        ("rts_map_status", json!({"path": "a.rtsmap", "extra": 1})),
        ("rts_map_job", json!({})),
        ("rts_map_cancel", json!({"job": 1, "extra": 1})),
    ] {
        let mut req = CallToolRequestParams::new(tool);
        req = req.with_arguments(args.as_object().unwrap().clone());
        let rejected = client
            .call_tool(req)
            .await
            .map_or(true, |r| r.is_error == Some(true));
        assert!(rejected, "{tool} {args}");
    }
    assert_eq!(engine.methods().len(), before);
    client.cancel().await.unwrap();
}
