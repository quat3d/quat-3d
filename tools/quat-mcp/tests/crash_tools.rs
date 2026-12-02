//! `debug_last_crash` end to end: it reads the project's crash reports from
//! disk with no engine running.

mod common;

use std::path::Path;
use std::sync::Arc;
use std::time::Duration;

use quat_mcp::server::AssetConfig;
use quat_mcp::{EngineClient, EngineConfig, QuatServer};
use rmcp::RoleClient;
use rmcp::model::{CallToolRequestParams, CallToolResult};
use rmcp::service::RunningService;
use serde_json::{Value, json};

/// A server whose engine is not running (nothing listens on port 9).
async fn connect_in(root: &Path) -> RunningService<RoleClient, ()> {
    let mut cfg = EngineConfig::new("127.0.0.1:9");
    cfg.timeout = Duration::from_secs(2);
    let server = QuatServer::new(Arc::new(EngineClient::new(cfg)), Duration::from_secs(5))
        .with_assets(AssetConfig {
            project_root: root.to_path_buf(),
            ..AssetConfig::default()
        });
    let (server_io, client_io) = tokio::io::duplex(1 << 20);
    tokio::spawn(async move {
        use rmcp::ServiceExt;
        let running = server.serve(server_io).await.expect("server starts");
        let _ = running.waiting().await;
    });
    common::client(client_io).await
}

async fn call(client: &RunningService<RoleClient, ()>, args: Value) -> CallToolResult {
    let mut req = CallToolRequestParams::new("debug_last_crash".to_owned());
    if let Value::Object(map) = args {
        req = req.with_arguments(map);
    }
    client.call_tool(req).await.expect("tools/call succeeds")
}

fn body(r: &CallToolResult) -> Value {
    let text: String = r
        .content
        .iter()
        .filter_map(|c| c.as_text().map(|t| t.text.clone()))
        .collect();
    serde_json::from_str(&text).unwrap_or(Value::String(text))
}

const REPORT: &str = "quat-3d crash report\ntime: 1764640000\npid: 4242\nbuild: quat3d 0.9.0\n\
    signal: SIGSEGV (11)\naddress: 0x10\nthread: 4242\n--- stack ---\n./game(+0x1) [0x2]\n\
    --- log (last 1 lines) ---\n[script][error] boom\n--- end ---\n";

#[tokio::test]
async fn reads_the_newest_report_without_an_engine() {
    let root = std::env::temp_dir().join(format!("quat-mcp-crash-tools-{}", std::process::id()));
    let dir = root.join("logs").join("crashes");
    tokio::fs::create_dir_all(&dir).await.unwrap();
    let client = connect_in(&root).await;

    let none = body(&call(&client, json!({})).await);
    assert_eq!(none["crashed"], false, "{none}");

    tokio::fs::write(
        dir.join("crash-1700000000-1.txt"),
        "quat-3d crash report\ntime: 1700000000\n",
    )
    .await
    .unwrap();
    tokio::fs::write(dir.join("crash-1764640000-4242.txt"), REPORT)
        .await
        .unwrap();

    let r = call(&client, json!({})).await;
    assert_eq!(r.is_error, Some(false));
    let v = body(&r);
    assert_eq!(v["crashed"], true);
    assert_eq!(v["file"], "crash-1764640000-4242.txt");
    assert_eq!(v["signal"], "SIGSEGV (11)");
    assert_eq!(v["log"], json!(["[script][error] boom"]));
    assert_eq!(v["complete"], true);
    assert_eq!(v["reports"], 2);

    let list = body(&call(&client, json!({"list": true})).await);
    assert_eq!(list["total"], 2);
    assert_eq!(list["reports"][1]["file"], "crash-1700000000-1.txt");
    assert!(list["reports"][1].get("error").is_none(), "{list}");

    let old = body(&call(&client, json!({"file": "crash-1700000000-1.txt"})).await);
    assert_eq!(old["time"], 1_700_000_000);

    let bad = call(&client, json!({"file": "../../etc/passwd"})).await;
    assert_eq!(bad.is_error, Some(true));
    let missing = call(&client, json!({"file": "crash-1-1.txt"})).await;
    assert_eq!(missing.is_error, Some(true));

    client.cancel().await.unwrap();
    tokio::fs::remove_dir_all(&root).await.unwrap();
}
