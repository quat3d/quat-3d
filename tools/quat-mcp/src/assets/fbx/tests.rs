//! FBX conversion in imports, against a stand-in converter (the engine's
//! real one is tested in C++: tests/cook/fbx_*_test.cpp).

use std::sync::Mutex;

use serde_json::json;

use super::*;
use crate::assets::archive::tests::zip_of;

/// A binary FBX header (enough for validation; the stand-in never parses).
pub(crate) fn fbx_bytes() -> Vec<u8> {
    let mut b = b"Kaydara FBX Binary  \0\x1a\0".to_vec();
    b.extend_from_slice(&7400u32.to_le_bytes());
    b.extend_from_slice(&[0u8; 32]);
    b
}

/// A one-triangle GLB (what a conversion writes).
pub(crate) fn glb_triangle() -> Vec<u8> {
    let json = json!({
        "asset": {"version": "2.0", "generator": "stand-in"},
        "buffers": [{"byteLength": 36}],
        "bufferViews": [{"buffer": 0, "byteLength": 36}],
        "accessors": [{"bufferView": 0, "componentType": 5126, "count": 3, "type": "VEC3",
                       "min": [0, 0, 0], "max": [1, 1, 0]}],
        "meshes": [{"primitives": [{"attributes": {"POSITION": 0}}]}],
        "nodes": [{"mesh": 0}],
        "scenes": [{"nodes": [0]}]
    })
    .to_string();
    let mut json = json.into_bytes();
    while !json.len().is_multiple_of(4) {
        json.push(b' ');
    }
    let mut bin = Vec::new();
    for v in [0f32, 0., 0., 1., 0., 0., 0., 1., 0.] {
        bin.extend_from_slice(&v.to_le_bytes());
    }
    let chunk_len = |n: usize| u32::try_from(n).unwrap().to_le_bytes();
    let total = 12 + 8 + json.len() + 8 + bin.len();
    let mut out = b"glTF".to_vec();
    out.extend_from_slice(&2u32.to_le_bytes());
    out.extend_from_slice(&chunk_len(total));
    out.extend_from_slice(&chunk_len(json.len()));
    out.extend_from_slice(b"JSON");
    out.extend_from_slice(&json);
    out.extend_from_slice(&chunk_len(bin.len()));
    out.extend_from_slice(b"BIN\0");
    out.extend_from_slice(&bin);
    out
}

/// What the stand-in reports for `fbx`: a skinned mesh named after the
/// file, two clips, a Stingray material, a Z-up centimetre source.
pub(crate) fn report_for(fbx: &Path) -> FbxReport {
    let name = fbx
        .file_stem()
        .map(|s| s.to_string_lossy().into_owned())
        .unwrap_or_default();
    FbxReport {
        fbx_version: 7400,
        source_up_axis: "+Z".to_owned(),
        source_front_axis: "-Y".to_owned(),
        source_unit_meters: 0.01,
        axes_converted: true,
        units_converted: true,
        meshes: vec![FbxMesh {
            name: name.clone(),
            vertices: 3,
            triangles: 1,
            uv_sets: 2,
            materials: 1,
            skinned: true,
            tangents: false,
        }],
        skins: vec![FbxSkin {
            mesh: name,
            joints: 3,
            max_influences: 6,
            reduced_vertices: 1,
        }],
        clips: vec![
            FbxClip {
                name: "Walk".to_owned(),
                seconds: 1.0,
                nodes: 3,
            },
            FbxClip {
                name: "Run".to_owned(),
                seconds: 0.8,
                nodes: 3,
            },
        ],
        materials: vec![FbxMaterial {
            name: "Body".to_owned(),
            model: "Stingray PBS".to_owned(),
            approximated: false,
        }],
        notes: vec![
            "axes: the file is +Z up, -Y front; converted to +Y up (glTF)".to_owned(),
            "units: centimetres converted to metres (scale 0.01)".to_owned(),
        ],
        ..FbxReport::default()
    }
}

/// Converts by writing [`glb_triangle`]; fails for files named in `fail`.
#[derive(Debug, Default)]
pub(crate) struct FakeConverter {
    pub fail: Vec<String>,
    pub converted: Mutex<Vec<PathBuf>>,
    pub roots: Mutex<Vec<PathBuf>>,
}

impl FbxConverter for FakeConverter {
    fn convert<'a>(
        &'a self,
        fbx: &'a Path,
        glb: &'a Path,
        texture_root: &'a Path,
    ) -> BoxFuture<'a, Result<FbxReport, String>> {
        Box::pin(async move {
            let name = fbx.file_name().unwrap().to_string_lossy().into_owned();
            if self.fail.contains(&name) {
                return Err(format!("'{name}': the file is truncated"));
            }
            std::fs::write(glb, glb_triangle()).map_err(|e| e.to_string())?;
            self.converted.lock().unwrap().push(fbx.to_owned());
            self.roots.lock().unwrap().push(texture_root.to_owned());
            Ok(report_for(fbx))
        })
    }

    fn inspect<'a>(&'a self, fbx: &'a Path) -> BoxFuture<'a, Result<FbxReport, String>> {
        Box::pin(async move { Ok(report_for(fbx)) })
    }
}

fn staged(files: &[(&str, &[u8])]) -> tempfile::TempDir {
    let dir = tempfile::tempdir().unwrap();
    for (name, body) in files {
        let p = dir.path().join(name);
        std::fs::create_dir_all(p.parent().unwrap()).unwrap();
        std::fs::write(p, body).unwrap();
    }
    dir
}

#[tokio::test]
async fn fbx_files_convert_beside_themselves() {
    let fbx = fbx_bytes();
    let dir = staged(&[
        ("Pack/Characters/Soldier.fbx", &fbx),
        ("Pack/Props/Crate.FBX", &fbx),
        ("Pack/Textures/soldier_d.tga", b"tga"),
    ]);
    let fake = Arc::new(FakeConverter::default());
    let conv: Arc<dyn FbxConverter> = fake.clone();
    let out = convert_all(dir.path(), Path::new("assets/army"), Some(&conv))
        .await
        .unwrap();
    assert_eq!(out.count, 2);
    assert!(dir.path().join("Pack/Characters/Soldier.glb").is_file());
    assert!(dir.path().join("Pack/Props/Crate.glb").is_file());
    // The sources stay; textures are read from the whole import.
    assert!(dir.path().join("Pack/Characters/Soldier.fbx").is_file());
    assert!(fake.roots.lock().unwrap().iter().all(|r| r == dir.path()));
    let soldier = out
        .files
        .iter()
        .find(|f| f.file == "Pack/Characters/Soldier.fbx")
        .unwrap();
    assert_eq!(
        soldier.glb.as_deref(),
        Some("assets/army/Pack/Characters/Soldier.glb")
    );
    assert_eq!(soldier.clips, vec!["Walk (1.00 s)", "Run (0.80 s)"]);
    assert_eq!(soldier.skins, vec!["Soldier: 3 joints"]);
    assert!(soldier.notes.iter().any(|n| n.contains("centimetres")));
}

#[tokio::test]
async fn fbx_copies_of_gltf_models_are_not_converted() {
    let fbx = fbx_bytes();
    let dir = staged(&[
        ("Pack/glTF/tree.gltf", b"{}"),
        ("Pack/FBX/tree.fbx", &fbx),
        ("Pack/FBX/rock.fbx", &fbx),
    ]);
    let conv: Arc<dyn FbxConverter> = Arc::new(FakeConverter::default());
    let out = convert_all(dir.path(), Path::new("assets/p"), Some(&conv))
        .await
        .unwrap();
    assert_eq!(out.duplicates, vec!["Pack/FBX/tree.fbx"]);
    assert!(!dir.path().join("Pack/FBX/tree.fbx").exists());
    assert_eq!(out.count, 1);
    assert!(dir.path().join("Pack/FBX/rock.glb").is_file());
}

#[tokio::test]
async fn unrelated_models_sharing_a_name_are_both_kept() {
    let fbx = fbx_bytes();
    let dir = staged(&[
        ("Characters/Knight.glb", &glb_triangle()),
        ("Props/Knight.fbx", &fbx),
        ("Idle.gltf", b"{}"),
        ("Animations/Idle.fbx", &fbx),
        // Kenney's layout: the same model in sibling format folders.
        ("Models/GLTF format/tree.glb", &glb_triangle()),
        ("Models/FBX format/tree.fbx", &fbx),
    ]);
    let conv: Arc<dyn FbxConverter> = Arc::new(FakeConverter::default());
    let out = convert_all(dir.path(), Path::new("assets/p"), Some(&conv))
        .await
        .unwrap();
    assert_eq!(out.duplicates, vec!["Models/FBX format/tree.fbx"]);
    assert_eq!(out.count, 2);
    assert!(dir.path().join("Props/Knight.glb").is_file());
    assert!(dir.path().join("Animations/Idle.glb").is_file());
}

#[test]
fn format_folders_are_recognised() {
    for name in [
        "FBX",
        "glTF",
        "GLB",
        "FBX format",
        "GLTF format",
        "fbx_files",
        "glTF-Binary",
    ] {
        let name = name.replace("-Binary", " binary");
        assert!(super::is_format_folder(&name), "{name}");
    }
    for name in ["Characters", "Props", "Format", "fbxs"] {
        assert!(!super::is_format_folder(name), "{name}");
    }
    assert_eq!(
        super::model_key(Path::new("Pack/FBX/Tree.fbx")),
        super::model_key(Path::new("Pack/glTF/tree.gltf"))
    );
    assert_ne!(
        super::model_key(Path::new("Props/Knight.fbx")),
        super::model_key(Path::new("Characters/Knight.glb"))
    );
}

#[tokio::test]
async fn fbx_without_a_converter_or_failing_is_refused() {
    let fbx = fbx_bytes();
    let dir = staged(&[("a.fbx", &fbx)]);
    let err = convert_all(dir.path(), Path::new("assets/p"), None)
        .await
        .unwrap_err();
    assert!(matches!(err, ImportError::NoFbxConverter { .. }), "{err}");
    assert!(err.to_string().contains("quat-cook"), "{err}");

    let conv: Arc<dyn FbxConverter> = Arc::new(FakeConverter {
        fail: vec!["a.fbx".to_owned()],
        ..FakeConverter::default()
    });
    let err = convert_all(dir.path(), Path::new("assets/p"), Some(&conv))
        .await
        .unwrap_err();
    let text = err.to_string();
    assert!(text.contains("`a.fbx` failed validation"), "{text}");
    assert!(text.contains("truncated"), "{text}");
}

#[tokio::test]
async fn preview_lists_and_inspects_a_zips_fbx_files() {
    let fbx = fbx_bytes();
    let dir = tempfile::tempdir().unwrap();
    let zip = dir.path().join("Army.zip");
    std::fs::write(
        &zip,
        zip_of(&[
            ("Army/FBX/Soldier.fbx", &fbx),
            ("Army/FBX/Tank.fbx", &fbx),
            ("Army/FBX/Truck.fbx", &fbx),
            ("Army/GLB/Truck.glb", &glb_triangle()),
            ("__MACOSX/Army/._Tank.fbx", b"junk"),
        ]),
    )
    .unwrap();
    let conv: Arc<dyn FbxConverter> = Arc::new(FakeConverter::default());
    let p = preview(&zip, Some(&conv)).await.unwrap().unwrap();
    assert_eq!(p.files, 2);
    assert_eq!(p.duplicates, 1);
    assert_eq!(p.listed, vec!["Army/FBX/Soldier.fbx", "Army/FBX/Tank.fbx"]);
    assert_eq!(p.inspected.len(), 2);
    assert_eq!(p.inspected[0].file, "Army/FBX/Soldier.fbx");
    assert_eq!(p.inspected[0].clips.len(), 2);
    assert!(p.converter);

    // Without a converter the files are listed and the preview says so.
    let p = preview(&zip, None).await.unwrap().unwrap();
    assert!(!p.converter);
    assert!(p.inspected.is_empty());
    assert!(p.notes.iter().any(|n| n.contains("quat-cook")));

    // No FBX: nothing to say.
    let plain = dir.path().join("plain.zip");
    std::fs::write(&plain, zip_of(&[("a.png", b"png")])).unwrap();
    assert!(preview(&plain, Some(&conv)).await.unwrap().is_none());
}

#[test]
fn quat_cook_reports_parse() {
    let r = parse_report(
        br#"{"fbx_version":7400,"meshes":[{"name":"M","vertices":3,"triangles":1}],
             "clips":[{"name":"Idle","seconds":2.5,"nodes":4}],"notes":["n"],"unknown":1}"#,
    )
    .unwrap();
    assert_eq!(r.meshes[0].triangles, 1);
    assert_eq!(r.clips[0].name, "Idle");
    assert!(parse_report(b"not json").is_err());
}
