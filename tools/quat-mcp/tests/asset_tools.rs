//! `asset_search` / `asset_fetch` through the MCP server against a local
//! stand-in for the Poly Haven API (plain HTTP on loopback): no internet.

mod common;

use std::collections::HashMap;
use std::path::Path;
use std::sync::Arc;
use std::time::Duration;

use futures::future::BoxFuture;
use quat_mcp::assets::fbx::{FbxConverter, FbxReport};
use quat_mcp::server::AssetConfig;
use quat_mcp::{EngineClient, EngineConfig, QuatServer};
use rmcp::model::{CallToolRequestParams, CallToolResult};
use rmcp::service::RunningService;
use rmcp::{RoleClient, ServiceExt};
use serde_json::{Value, json};
use tokio::io::{AsyncReadExt, AsyncWriteExt};
use tokio::net::TcpListener;

/// Serves the routes `make_routes(base_url)` returns (path + query → body)
/// over HTTP/1.1, 404 otherwise; returns the base URL.
async fn api_server(make_routes: impl FnOnce(&str) -> HashMap<String, Vec<u8>>) -> String {
    let listener = TcpListener::bind("127.0.0.1:0").await.unwrap();
    let base = format!("http://{}", listener.local_addr().unwrap());
    let routes = Arc::new(make_routes(&base));
    tokio::spawn(async move {
        loop {
            let Ok((mut sock, _)) = listener.accept().await else {
                return;
            };
            let routes = Arc::clone(&routes);
            tokio::spawn(async move {
                let mut buf = vec![0u8; 8192];
                let mut len = 0;
                while !buf[..len].windows(4).any(|w| w == b"\r\n\r\n") && len < buf.len() {
                    match sock.read(&mut buf[len..]).await {
                        Ok(0) | Err(_) => return,
                        Ok(n) => len += n,
                    }
                }
                let request = String::from_utf8_lossy(&buf[..len]);
                let target = request.split_whitespace().nth(1).unwrap_or("").to_owned();
                let (status, body) = routes
                    .get(&target)
                    .map_or(("404 Not Found", b"{}".to_vec()), |b| ("200 OK", b.clone()));
                let head = format!(
                    "HTTP/1.1 {status}\r\nContent-Length: {}\r\nConnection: close\r\n\r\n",
                    body.len()
                );
                let _ = sock.write_all(head.as_bytes()).await;
                let _ = sock.write_all(&body).await;
            });
        }
    });
    base
}

async fn connect(assets: AssetConfig) -> RunningService<RoleClient, ()> {
    let mut cfg = EngineConfig::new("127.0.0.1:9");
    cfg.timeout = Duration::from_secs(2);
    let server = QuatServer::new(Arc::new(EngineClient::new(cfg)), Duration::from_secs(5))
        .with_assets(assets);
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

fn config(root: &std::path::Path, api: String) -> AssetConfig {
    AssetConfig {
        project_root: root.to_path_buf(),
        api,
        max_bytes: 1 << 20,
        timeout: Duration::from_secs(5),
        import_roots: vec![root.to_path_buf()],
        ..AssetConfig::default()
    }
}

#[tokio::test]
async fn search_and_fetch_through_the_server() {
    let gltf = br#"{"asset":{"version":"2.0"},"materials":[{"alphaMode":"MASK"}]}"#.to_vec();
    let bin = b"0123456789".to_vec();
    let (g, b) = (gltf.clone(), bin.clone());
    let base = api_server(move |base| {
        let files = json!({"gltf": {"1k": {"gltf": {
            "url": format!("{base}/dl/rock_01_1k.gltf"), "size": g.len(),
            "include": {"rock_01.bin": {"url": format!("{base}/dl/rock_01.bin"), "size": b.len()}}
        }}}});
        HashMap::from([
            (
                "/assets?t=models".to_owned(),
                json!({"rock_01": {"name": "Rock 01", "type": 2, "tags": ["rock"],
                                   "download_count": 5, "polycount": 800}})
                .to_string()
                .into_bytes(),
            ),
            (
                "/info/rock_01".to_owned(),
                json!({"name": "Rock 01", "type": 2, "authors": {"A. Author": "All"}})
                    .to_string()
                    .into_bytes(),
            ),
            ("/files/rock_01".to_owned(), files.to_string().into_bytes()),
            ("/dl/rock_01_1k.gltf".to_owned(), g),
            ("/dl/rock_01.bin".to_owned(), b),
        ])
    })
    .await;

    let root = tempfile::tempdir().unwrap();
    std::fs::create_dir_all(root.path().join("assets")).unwrap();
    let client = connect(config(root.path(), base)).await;

    let r = call(&client, "asset_search", json!({"query": "rock"})).await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    let v: Value = serde_json::from_str(&text(&r)).unwrap();
    assert_eq!(v["hits"][0]["id"], "rock_01");
    assert_eq!(v["hits"][0]["download_bytes"]["1k"], gltf.len() + bin.len());

    let r = call(
        &client,
        "asset_fetch",
        json!({"id": "rock_01", "cook": false}),
    )
    .await;
    assert_eq!(r.is_error, Some(false), "{}", text(&r));
    let v: Value = serde_json::from_str(&text(&r)).unwrap();
    assert_eq!(v["path"], "assets/meshes/polyhaven/rock_01/rock_01_1k.gltf");
    assert_eq!(v["alpha_modes"]["MASK"], 1);
    let dir = root.path().join("assets/meshes/polyhaven/rock_01");
    assert_eq!(std::fs::read(dir.join("rock_01.bin")).unwrap(), bin);
    assert!(dir.join("LICENSE.md").is_file());

    let r = call(&client, "asset_fetch", json!({"id": "Rock 01"})).await;
    assert_eq!(r.is_error, Some(true));
    assert!(
        text(&r).contains("not a valid Poly Haven id"),
        "{}",
        text(&r)
    );
    let r = call(
        &client,
        "asset_fetch",
        json!({"id": "rock_01", "resolution": "16k"}),
    )
    .await;
    assert_eq!(
        r.is_error,
        Some(true),
        "unknown resolutions are refused locally"
    );
    client.cancel().await.unwrap();
}

#[tokio::test]
async fn unreachable_api_is_a_clear_error() {
    // Nothing listens on this port.
    let port = {
        let l = std::net::TcpListener::bind("127.0.0.1:0").unwrap();
        l.local_addr().unwrap().port()
    };
    let root = tempfile::tempdir().unwrap();
    std::fs::create_dir_all(root.path().join("assets")).unwrap();
    let client = connect(config(root.path(), format!("http://127.0.0.1:{port}"))).await;
    for (tool, args) in [
        ("asset_search", json!({"query": "tree"})),
        ("asset_fetch", json!({"id": "fir_sapling"})),
    ] {
        let r = call(&client, tool, args).await;
        assert_eq!(r.is_error, Some(true));
        let t = text(&r);
        assert!(t.contains("could not reach"), "{t}");
        assert!(t.contains("asset_list_models"), "{t}");
    }
    client.cancel().await.unwrap();
}

/// A zip holding one valid glTF triangle and its buffer.
fn pack_zip() -> Vec<u8> {
    use std::io::Write;
    let gltf = json!({
        "asset": {"version": "2.0"},
        "buffers": [{"uri": "tree.bin", "byteLength": 36}],
        "bufferViews": [{"buffer": 0, "byteLength": 36}],
        "accessors": [{"bufferView": 0, "componentType": 5126, "count": 3, "type": "VEC3"}],
        "meshes": [{"primitives": [{"attributes": {"POSITION": 0}}]}],
        "nodes": [{"mesh": 0}],
        "scenes": [{"nodes": [0]}]
    })
    .to_string();
    let mut w = zip::ZipWriter::new(std::io::Cursor::new(Vec::new()));
    let opts =
        zip::write::SimpleFileOptions::default().compression_method(zip::CompressionMethod::Stored);
    w.start_file("Forest/Models/glTF/tree.gltf", opts).unwrap();
    w.write_all(gltf.as_bytes()).unwrap();
    w.start_file("Forest/Models/glTF/tree.bin", opts).unwrap();
    w.write_all(&[0u8; 36]).unwrap();
    w.finish().unwrap().into_inner()
}

#[tokio::test]
async fn asset_import_previews_then_imports_after_confirmation() {
    let root = tempfile::tempdir().unwrap();
    std::fs::create_dir_all(root.path().join("assets")).unwrap();
    std::fs::write(root.path().join("KayKit_Forest.zip"), pack_zip()).unwrap();
    let client = connect(config(root.path(), "http://127.0.0.1:9".to_owned())).await;

    // Two steps are required.
    let r = call(
        &client,
        "asset_import",
        json!({"path": "KayKit_Forest.zip", "source": "kaykit"}),
    )
    .await;
    assert_eq!(r.is_error, Some(true));
    assert!(text(&r).contains("preview: true"), "{}", text(&r));

    // The preview is not confirmed and writes nothing.
    let r = call(
        &client,
        "asset_import",
        json!({"path": "KayKit_Forest.zip", "source": "kaykit", "preview": true}),
    )
    .await;
    assert_ne!(r.is_error, Some(true), "{}", text(&r));
    let preview: Value = serde_json::from_str(&text(&r)).unwrap();
    assert_eq!(preview["license"], "CC0-1.0");
    assert_eq!(preview["source"], "KayKit");
    assert_eq!(preview["dest"], "assets/imported/kaykit/kaykit_forest");
    assert!(!root.path().join("assets/imported").exists());
    let plan = preview["plan"].as_str().unwrap().to_owned();

    // `plan` with an asset is refused before any question is asked.
    let r = call(
        &client,
        "asset_import",
        json!({"plan": plan, "url": "https://example.com/a.glb"}),
    )
    .await;
    assert_eq!(r.is_error, Some(true));
    assert!(text(&r).contains("not both"), "{}", text(&r));

    // This client cannot elicit: the refusal carries the question, which
    // names the plan's licence and destination.
    let r = call(&client, "asset_import", json!({"plan": plan})).await;
    let question = text(&r);
    assert!(question.contains("CC0-1.0"), "{question}");
    assert!(
        question.contains("as declared; not read from the file"),
        "{question}"
    );
    assert!(
        question.contains("assets/imported/kaykit/kaykit_forest"),
        "{question}"
    );
    assert!(question.contains("from KayKit"), "{question}");
    assert!(question.contains("Kay Lousberg"), "{question}");
    assert!(question.contains("unpacked at most 2048 MiB"), "{question}");
    assert!(!root.path().join("assets/imported").exists());

    let r = call(
        &client,
        "asset_import",
        json!({"plan": plan, "confirm": true}),
    )
    .await;
    assert_ne!(r.is_error, Some(true), "{}", text(&r));
    let report: Value = serde_json::from_str(&text(&r)).unwrap();
    assert_eq!(
        report["models"][0],
        "assets/imported/kaykit/kaykit_forest/Forest/Models/glTF/tree.gltf"
    );
    let dest = root.path().join("assets/imported/kaykit/kaykit_forest");
    assert!(dest.join("provenance.json").is_file());
    assert!(dest.join("LICENSE.md").is_file());

    // A local file outside the import roots is refused at preview.
    let outside = tempfile::tempdir().unwrap();
    std::fs::write(outside.path().join("x.zip"), pack_zip()).unwrap();
    let r = call(
        &client,
        "asset_import",
        json!({"path": outside.path().join("x.zip"), "source": "kaykit", "preview": true}),
    )
    .await;
    // Refused before any question is asked.
    assert_eq!(r.is_error, Some(true));
    assert!(text(&r).contains("not inside a directory"), "{}", text(&r));
}

/// Stands in for the engine's `quat-cook --fbx` (#338): writes a
/// one-triangle GLB and reports a skinned mesh with two clips.
#[derive(Debug)]
struct FakeCook;

fn glb_triangle() -> Vec<u8> {
    let mut json = json!({
        "asset": {"version": "2.0"},
        "buffers": [{"byteLength": 36}],
        "bufferViews": [{"buffer": 0, "byteLength": 36}],
        "accessors": [{"bufferView": 0, "componentType": 5126, "count": 3, "type": "VEC3",
                       "min": [0, 0, 0], "max": [1, 1, 0]}],
        "meshes": [{"primitives": [{"attributes": {"POSITION": 0}}]}],
        "nodes": [{"mesh": 0}],
        "scenes": [{"nodes": [0]}]
    })
    .to_string()
    .into_bytes();
    while !json.len().is_multiple_of(4) {
        json.push(b' ');
    }
    let bin: Vec<u8> = [0f32, 0., 0., 1., 0., 0., 0., 1., 0.]
        .iter()
        .flat_map(|v| v.to_le_bytes())
        .collect();
    let len = |n: usize| u32::try_from(n).unwrap().to_le_bytes();
    let mut out = b"glTF".to_vec();
    out.extend_from_slice(&2u32.to_le_bytes());
    out.extend_from_slice(&len(12 + 8 + json.len() + 8 + bin.len()));
    out.extend_from_slice(&len(json.len()));
    out.extend_from_slice(b"JSON");
    out.extend_from_slice(&json);
    out.extend_from_slice(&len(bin.len()));
    out.extend_from_slice(b"BIN\0");
    out.extend_from_slice(&bin);
    out
}

fn fake_report() -> FbxReport {
    serde_json::from_value(json!({
        "meshes": [{"name": "Soldier", "vertices": 3, "triangles": 1, "skinned": true}],
        "skins": [{"mesh": "Soldier", "joints": 42}],
        "clips": [{"name": "Walk", "seconds": 1.0}, {"name": "Reload", "seconds": 2.5}],
        "materials": [{"name": "Uniform", "model": "Stingray PBS"}],
        "notes": ["units: centimetres converted to metres (scale 0.01)"]
    }))
    .unwrap()
}

impl FbxConverter for FakeCook {
    fn convert<'a>(
        &'a self,
        _fbx: &'a Path,
        glb: &'a Path,
        _texture_root: &'a Path,
    ) -> BoxFuture<'a, Result<FbxReport, String>> {
        Box::pin(async move {
            std::fs::write(glb, glb_triangle()).map_err(|e| e.to_string())?;
            Ok(fake_report())
        })
    }

    fn inspect<'a>(&'a self, _fbx: &'a Path) -> BoxFuture<'a, Result<FbxReport, String>> {
        Box::pin(async move { Ok(fake_report()) })
    }
}

#[tokio::test]
async fn a_bought_fbx_pack_previews_asks_and_imports() {
    let root = tempfile::tempdir().unwrap();
    std::fs::create_dir_all(root.path().join("assets")).unwrap();
    let fbx = {
        let mut b = b"Kaydara FBX Binary  \0\x1a\0".to_vec();
        b.extend_from_slice(&[0u8; 36]);
        b
    };
    let pack = {
        let mut w = zip::ZipWriter::new(std::io::Cursor::new(Vec::new()));
        let opts = zip::write::SimpleFileOptions::default()
            .compression_method(zip::CompressionMethod::Stored);
        w.start_file("ModernArmy/FBX/Soldier.fbx", opts).unwrap();
        std::io::Write::write_all(&mut w, &fbx).unwrap();
        w.finish().unwrap().into_inner()
    };
    std::fs::write(root.path().join("ModernArmy.zip"), pack).unwrap();
    let mut cfg = config(root.path(), "http://127.0.0.1:9".to_owned());
    cfg.fbx = Some(Arc::new(FakeCook));
    let client = connect(cfg).await;
    let license = json!({"kind": "commercial", "name": "Fab Standard License", "proof": "FAB-42"});

    // A commercial licence only applies to a local file.
    let r = call(
        &client,
        "asset_import",
        json!({"url": "https://example.com/a.zip", "license": license, "preview": true}),
    )
    .await;
    assert_eq!(r.is_error, Some(true));
    assert!(text(&r).contains("local file"), "{}", text(&r));

    // Preview: the licence, not redistributable, and the FBX contents.
    let r = call(
        &client,
        "asset_import",
        json!({"path": "ModernArmy.zip", "license": license, "preview": true}),
    )
    .await;
    assert_ne!(r.is_error, Some(true), "{}", text(&r));
    let preview: Value = serde_json::from_str(&text(&r)).unwrap();
    assert_eq!(preview["license"], "LicenseRef-Commercial");
    assert_eq!(preview["license_name"], "Fab Standard License");
    assert_eq!(preview["redistributable"], false);
    assert_eq!(preview["attribution"], false);
    assert_eq!(preview["fbx"]["files"], 1);
    assert_eq!(preview["fbx"]["listed"][0], "ModernArmy/FBX/Soldier.fbx");
    let inspected = &preview["fbx"]["inspected"][0];
    assert_eq!(inspected["clips"][1], "Reload (2.50 s)");
    assert_eq!(inspected["skins"][0], "Soldier: 42 joints");
    assert!(
        inspected["notes"][0]
            .as_str()
            .unwrap()
            .contains("centimetres")
    );
    let plan = preview["plan"].as_str().unwrap().to_owned();

    // The question names the licence and says it is not redistributable.
    let r = call(&client, "asset_import", json!({"plan": plan})).await;
    let question = text(&r);
    assert!(question.contains("Fab Standard License"), "{question}");
    assert!(question.contains("FAB-42"), "{question}");
    assert!(question.contains("Not redistributable"), "{question}");
    assert!(
        question.contains("1 FBX file(s) are converted to GLB"),
        "{question}"
    );
    assert!(!root.path().join("assets/imported").exists());

    let r = call(
        &client,
        "asset_import",
        json!({"plan": plan, "confirm": true}),
    )
    .await;
    assert_ne!(r.is_error, Some(true), "{}", text(&r));
    let report: Value = serde_json::from_str(&text(&r)).unwrap();
    assert_eq!(
        report["models"][0],
        "assets/imported/local/modernarmy/ModernArmy/FBX/Soldier.glb"
    );
    assert_eq!(report["fbx_converted"], 1);
    assert_eq!(report["redistributable"], false);
    assert!(report.get("credits").is_none());
    let dest = root.path().join("assets/imported/local/modernarmy");
    assert!(dest.join(".gitignore").is_file());
    assert!(!root.path().join("assets/CREDITS.md").exists());
    // The committed registry lists the converted GLB by hash, so the guard
    // catches it in a fresh clone too.
    let registry = std::fs::read_to_string(root.path().join("assets/.restricted-hashes")).unwrap();
    assert!(
        registry.lines().any(|l| !l.starts_with('#')
            && l.ends_with(" assets/imported/local/modernarmy/ModernArmy/FBX/Soldier.glb")),
        "{registry}"
    );
}
