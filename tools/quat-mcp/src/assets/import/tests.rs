//! End-to-end imports into a temporary project, offline.

use std::path::{Path, PathBuf};

use serde_json::{Value, json};

use super::*;
use crate::assets::archive::tests::zip_of;
use crate::assets::fake::FakeHttp;
use std::sync::Arc;

use crate::assets::fbx::tests::{FakeConverter, fbx_bytes};
use crate::assets::license::{Commercial, License};
use crate::assets::validate::tests::png;

/// A temporary project with `assets/`.
pub(crate) fn project() -> tempfile::TempDir {
    let dir = tempfile::tempdir().unwrap();
    std::fs::create_dir(dir.path().join("assets")).unwrap();
    dir
}

/// A one-triangle glTF named `name` with its `.bin` and a texture.
pub(crate) fn model_files(name: &str) -> Vec<(String, Vec<u8>)> {
    let doc = json!({
        "asset": {"version": "2.0"},
        "buffers": [{"uri": format!("{name}.bin"), "byteLength": 36}],
        "bufferViews": [{"buffer": 0, "byteLength": 36}],
        "accessors": [{"bufferView": 0, "componentType": 5126, "count": 3, "type": "VEC3"}],
        "images": [{"uri": "Textures/colormap.png"}],
        "textures": [{"source": 0}],
        "meshes": [{"primitives": [{"attributes": {"POSITION": 0}}]}],
        "nodes": [{"mesh": 0}],
        "scenes": [{"nodes": [0]}]
    });
    vec![
        (format!("{name}.gltf"), doc.to_string().into_bytes()),
        (format!("{name}.bin"), vec![0u8; 36]),
        ("Textures/colormap.png".to_owned(), png(2, 2)),
    ]
}

/// A pack zip: `Pack/Models/GLTF format/<files>`, an FBX copy, a licence.
pub(crate) fn pack_zip() -> Vec<u8> {
    let files = model_files("tree");
    let mut entries: Vec<(String, Vec<u8>)> = files
        .into_iter()
        .map(|(n, b)| (format!("Pack/Models/GLTF format/{n}"), b))
        .collect();
    entries.push((
        "Pack/Models/FBX format/tree.fbx".to_owned(),
        b"fbx".to_vec(),
    ));
    entries.push(("Pack/License.txt".to_owned(), b"CC0".to_vec()));
    let refs: Vec<(&str, &[u8])> = entries
        .iter()
        .map(|(n, b)| (n.as_str(), b.as_slice()))
        .collect();
    zip_of(&refs)
}

pub(crate) fn resolved(license: License, items: Vec<Item>) -> Resolved {
    Resolved {
        source: SourceKind::Kenney,
        id: "nature-kit".to_owned(),
        title: "Nature Kit".to_owned(),
        page_url: Some("https://kenney.nl/assets/nature-kit".to_owned()),
        authors: vec!["Kenney".to_owned()],
        license,
        license_origin: LicenseOrigin::Source,
        items,
        notes: Vec::new(),
    }
}

fn url_item(url: &str) -> Item {
    Item::url(url)
}

fn options() -> ImportOptions {
    ImportOptions {
        max_bytes: 64 * 1024 * 1024,
        limits: Limits::default(),
        overwrite: false,
        local_roots: Vec::new(),
        fbx: None,
    }
}

const ZIP_URL: &str = "https://kenney.nl/media/kenney_nature-kit.zip";

async fn import(
    http: &FakeHttp,
    root: &Path,
    r: &Resolved,
    opts: &ImportOptions,
) -> Result<ImportReport, ImportError> {
    let dest = destination(None, r)?;
    run(http, root, r, &dest, opts).await
}

#[tokio::test]
async fn a_pack_zip_lands_validated_with_provenance() {
    let project = project();
    let http = FakeHttp::default().with(ZIP_URL, pack_zip());
    let r = resolved(License::Cc0, vec![url_item(ZIP_URL)]);
    let report = import(&http, project.path(), &r, &options()).await.unwrap();

    assert_eq!(report.dest, "assets/imported/kenney/nature-kit");
    assert_eq!(
        report.models,
        vec!["assets/imported/kenney/nature-kit/Pack/Models/GLTF format/tree.gltf"]
    );
    // The texture belongs to the model.
    assert_eq!(report.textures, 0);
    assert_eq!(report.other_models, vec!["Pack/Models/FBX format/tree.fbx"]);
    assert!(report.credits.is_none());

    let dest = project.path().join(&report.dest);
    assert!(dest.join("Pack/Models/GLTF format/tree.bin").is_file());
    assert!(!dest.join("Pack/Models/FBX format/tree.fbx").exists());
    let prov: Value =
        serde_json::from_slice(&std::fs::read(dest.join("provenance.json")).unwrap()).unwrap();
    assert_eq!(prov["license"], "CC0-1.0");
    assert_eq!(prov["source"], "Kenney");
    assert_eq!(prov["source_url"], "https://kenney.nl/assets/nature-kit");
    let files = prov["files"].as_array().unwrap();
    assert_eq!(files.len(), 4);
    assert!(
        files
            .iter()
            .all(|f| f["sha256"].as_str().unwrap().len() == 64)
    );
    let license = std::fs::read_to_string(dest.join("LICENSE.md")).unwrap();
    assert!(license.contains("CC0-1.0"), "{license}");
    // No credits file for CC0.
    assert!(!project.path().join("assets/CREDITS.md").exists());
    // No staging directory left behind.
    let parent = std::fs::read_dir(dest.parent().unwrap()).unwrap().count();
    assert_eq!(parent, 1);
}

#[tokio::test]
async fn attribution_licences_add_one_credits_line() {
    let project = project();
    let http = FakeHttp::default().with(ZIP_URL, pack_zip());
    let r = resolved(License::CcBy4, vec![url_item(ZIP_URL)]);
    let report = import(&http, project.path(), &r, &options()).await.unwrap();
    let line = report.credits.unwrap();
    assert!(line.contains("\"Nature Kit\" by Kenney"), "{line}");
    assert!(line.contains("CC-BY-4.0"), "{line}");

    // Re-import with overwrite: the line is not repeated.
    let opts = ImportOptions {
        overwrite: true,
        ..options()
    };
    import(&http, project.path(), &r, &opts).await.unwrap();
    let credits = std::fs::read_to_string(project.path().join("assets/CREDITS.md")).unwrap();
    assert!(credits.starts_with("# Credits"), "{credits}");
    assert_eq!(credits.matches("\"Nature Kit\"").count(), 1, "{credits}");
}

#[tokio::test]
async fn an_existing_import_is_not_replaced_without_overwrite() {
    let project = project();
    let http = FakeHttp::default().with(ZIP_URL, pack_zip());
    let r = resolved(License::Cc0, vec![url_item(ZIP_URL)]);
    import(&http, project.path(), &r, &options()).await.unwrap();
    let err = import(&http, project.path(), &r, &options())
        .await
        .unwrap_err();
    assert!(matches!(err, ImportError::Exists { .. }), "{err}");
}

fn names(dir: &Path) -> Vec<String> {
    let mut out: Vec<String> = std::fs::read_dir(dir)
        .unwrap()
        .map(|e| e.unwrap().file_name().to_string_lossy().into_owned())
        .collect();
    out.sort();
    out
}

#[tokio::test]
async fn overwrite_replaces_an_earlier_import() {
    const NEW_URL: &str = "https://kenney.nl/media/kenney_nature-kit-2.zip";
    let project = project();
    let http = FakeHttp::default()
        .with(ZIP_URL, pack_zip())
        .with(NEW_URL, zip_of(&[("grass.png", &png(2, 2))]));
    let r = resolved(License::Cc0, vec![url_item(ZIP_URL)]);
    import(&http, project.path(), &r, &options()).await.unwrap();
    let r2 = resolved(License::Cc0, vec![url_item(NEW_URL)]);
    let opts = ImportOptions {
        overwrite: true,
        ..options()
    };
    let report = import(&http, project.path(), &r2, &opts).await.unwrap();
    assert_eq!(report.textures, 1);
    let dest = project.path().join("assets/imported/kenney/nature-kit");
    assert_eq!(
        names(&dest),
        ["LICENSE.md", "grass.png", "provenance.json"],
        "the old files are gone"
    );
    // No staging or backup directory is left beside it.
    assert_eq!(names(dest.parent().unwrap()), ["nature-kit"]);
}

#[tokio::test]
async fn overwrite_never_replaces_a_folder_that_is_not_an_import() {
    let project = project();
    let scenes = project.path().join("assets/scenes");
    std::fs::create_dir_all(&scenes).unwrap();
    std::fs::write(scenes.join("main.json"), "{}").unwrap();
    let http = FakeHttp::default().with(ZIP_URL, pack_zip());
    let r = resolved(License::Cc0, vec![url_item(ZIP_URL)]);
    let opts = ImportOptions {
        overwrite: true,
        ..options()
    };
    for dest in ["assets/scenes", "assets"] {
        let err = match destination(Some(dest), &r) {
            Ok(d) => run(&http, project.path(), &r, &d, &opts).await.unwrap_err(),
            Err(e) => e,
        };
        assert!(
            matches!(
                err,
                ImportError::NotAnImport { .. } | ImportError::BadDestination { .. }
            ),
            "{dest}: {err}"
        );
    }
    assert_eq!(names(&scenes), ["main.json"]);
    assert!(http.requests().is_empty(), "nothing downloaded");
    // The folder holding every import is not an import either.
    import(&http, project.path(), &r, &options()).await.unwrap();
    let d = destination(Some("assets/imported"), &r).unwrap();
    let err = run(&http, project.path(), &r, &d, &opts).await.unwrap_err();
    assert!(matches!(err, ImportError::NotAnImport { .. }), "{err}");
}

#[tokio::test]
async fn a_failed_credit_rolls_the_import_back() {
    let project = project();
    let http = FakeHttp::default().with(ZIP_URL, pack_zip());
    // An earlier CC0 import of the same destination.
    import(
        &http,
        project.path(),
        &resolved(License::Cc0, vec![url_item(ZIP_URL)]),
        &options(),
    )
    .await
    .unwrap();
    let dest = project.path().join("assets/imported/kenney/nature-kit");
    let before = names(&dest);
    // CREDITS.md cannot be read: a directory stands in its place.
    std::fs::create_dir(project.path().join(provenance::CREDITS_FILE)).unwrap();
    let opts = ImportOptions {
        overwrite: true,
        ..options()
    };
    let r = resolved(License::CcBy4, vec![url_item(ZIP_URL)]);
    let err = import(&http, project.path(), &r, &opts).await.unwrap_err();
    assert!(matches!(err, ImportError::Io { .. }), "{err}");
    // The earlier import is back, unchanged, with nothing beside it.
    assert_eq!(names(&dest), before);
    let prov = std::fs::read_to_string(dest.join("provenance.json")).unwrap();
    assert!(prov.contains("CC0-1.0"), "{prov}");
    assert_eq!(names(dest.parent().unwrap()), ["nature-kit"]);

    // A fresh destination rolls back to nothing.
    let d = destination(Some("assets/models/kit"), &r).unwrap();
    run(&http, project.path(), &r, &d, &options())
        .await
        .unwrap_err();
    assert_eq!(
        names(&project.path().join("assets/models")),
        Vec::<String>::new()
    );
}

/// Every refusal leaves nothing in the project (no destination, no staging
/// directory, no credits).
async fn refused(http: &FakeHttp, r: &Resolved, opts: &ImportOptions) -> ImportError {
    let project = project();
    let err = import(http, project.path(), r, opts).await.unwrap_err();
    let leftovers: Vec<PathBuf> = walk_all(&project.path().join("assets"));
    assert!(leftovers.is_empty(), "{err}: left {leftovers:?}");
    err
}

fn walk_all(dir: &Path) -> Vec<PathBuf> {
    let mut out = Vec::new();
    for e in std::fs::read_dir(dir).unwrap() {
        let p = e.unwrap().path();
        if p.is_dir() {
            out.extend(walk_all(&p));
        } else {
            out.push(p);
        }
    }
    out
}

#[tokio::test]
async fn zip_slip_is_refused_and_leaves_nothing() {
    let http = FakeHttp::default().with(ZIP_URL, zip_of(&[("../../evil.png", &png(1, 1))]));
    let r = resolved(License::Cc0, vec![url_item(ZIP_URL)]);
    let err = refused(&http, &r, &options()).await;
    assert!(matches!(err, ImportError::Archive(_)), "{err}");
}

#[tokio::test]
async fn a_broken_model_is_refused_and_leaves_nothing() {
    let mut files = model_files("tree");
    files[1].1.truncate(10); // the .bin is shorter than its byteLength
    let refs: Vec<(&str, &[u8])> = files
        .iter()
        .map(|(n, b)| (n.as_str(), b.as_slice()))
        .collect();
    let http = FakeHttp::default().with(ZIP_URL, zip_of(&refs));
    let err = refused(
        &http,
        &resolved(License::Cc0, vec![url_item(ZIP_URL)]),
        &options(),
    )
    .await;
    assert!(matches!(err, ImportError::Invalid { .. }), "{err}");
}

#[tokio::test]
async fn an_undecodable_image_is_refused() {
    let url = "https://example.com/rock.png";
    let http = FakeHttp::default().with(url, b"\x89PNG\r\n\x1a\ngarbage".to_vec());
    let err = refused(
        &http,
        &resolved(License::Cc0, vec![url_item(url)]),
        &options(),
    )
    .await;
    assert!(matches!(err, ImportError::Invalid { .. }), "{err}");
}

#[tokio::test]
async fn obj_only_packs_are_refused_with_a_hint() {
    let http = FakeHttp::default().with(
        ZIP_URL,
        zip_of(&[("Pack/tree.obj", b"obj"), ("Pack/a.txt", b"x")]),
    );
    let err = refused(
        &http,
        &resolved(License::Cc0, vec![url_item(ZIP_URL)]),
        &options(),
    )
    .await;
    let ImportError::NoUsableFiles { other_models } = &err else {
        panic!("{err}");
    };
    assert_eq!(other_models, &vec!["Pack/tree.obj".to_owned()]);
    assert!(err.to_string().contains("glTF"), "{err}");
}

#[tokio::test]
async fn fbx_packs_need_the_converter() {
    let http = FakeHttp::default().with(
        ZIP_URL,
        zip_of(&[("Pack/tree.fbx", &fbx_bytes()), ("Pack/a.txt", b"x")]),
    );
    let err = refused(
        &http,
        &resolved(License::Cc0, vec![url_item(ZIP_URL)]),
        &options(),
    )
    .await;
    assert!(matches!(err, ImportError::NoFbxConverter { .. }), "{err}");
}

/// A bought FBX pack: characters with a TGA texture, declared commercial.
fn commercial_fbx_pack() -> Vec<u8> {
    zip_of(&[
        ("ModernArmy/FBX/Soldier.fbx", &fbx_bytes()),
        ("ModernArmy/FBX/Tank.fbx", &fbx_bytes()),
        ("ModernArmy/Textures/soldier_d.png", &png(2, 2)),
        ("ModernArmy/Readme.txt", b"Fab Standard License"),
    ])
}

#[tokio::test]
async fn a_commercial_fbx_pack_imports_converted_and_marked() {
    let project = project();
    let downloads = tempfile::tempdir().unwrap();
    let zip = downloads.path().join("ModernArmy.zip");
    std::fs::write(&zip, commercial_fbx_pack()).unwrap();
    let commercial = Commercial::new("Fab Standard License", Some("FAB-2026-0042")).unwrap();
    let r = Resolved {
        source: SourceKind::Local,
        id: "modern-army".to_owned(),
        title: "ModernArmy.zip".to_owned(),
        page_url: None,
        authors: Vec::new(),
        license: License::Commercial(commercial),
        license_origin: LicenseOrigin::Declared,
        items: vec![Item::file(&zip)],
        notes: Vec::new(),
    };
    let fake = Arc::new(FakeConverter::default());
    let opts = ImportOptions {
        local_roots: vec![std::fs::canonicalize(downloads.path()).unwrap()],
        fbx: Some(fake.clone()),
        ..options()
    };
    let report = import(&FakeHttp::default(), project.path(), &r, &opts)
        .await
        .unwrap();
    let dest = project.path().join("assets/imported/local/modern-army");
    assert_eq!(report.fbx_converted, Some(2));
    assert_eq!(report.models.len(), 2);
    assert!(
        report
            .models
            .iter()
            .all(|m| Path::new(m).extension().is_some_and(|e| e == "glb")),
        "{:?}",
        report.models
    );
    assert!(dest.join("ModernArmy/FBX/Soldier.glb").is_file());
    assert!(dest.join("ModernArmy/FBX/Soldier.fbx").is_file());
    assert_eq!(report.fbx[0].clips, vec!["Walk (1.00 s)", "Run (0.80 s)"]);
    assert!(!report.redistributable);
    assert_eq!(report.license, "LicenseRef-Commercial");
    assert_eq!(report.license_name.as_deref(), Some("Fab Standard License"));
    // No credits; a .gitignore keeps the folder out of version control.
    assert!(report.credits.is_none());
    assert!(!project.path().join("assets/CREDITS.md").exists());
    let ignore = std::fs::read_to_string(dest.join(".gitignore")).unwrap();
    assert!(ignore.lines().any(|l| l == "*"), "{ignore}");
    assert!(ignore.contains("Fab Standard License"), "{ignore}");
    let prov: Value =
        serde_json::from_str(&std::fs::read_to_string(dest.join("provenance.json")).unwrap())
            .unwrap();
    assert_eq!(prov["redistributable"], false);
    assert_eq!(prov["license"], "LicenseRef-Commercial");
    assert_eq!(prov["license_name"], "Fab Standard License");
    assert_eq!(prov["license_proof"], "FAB-2026-0042");
    assert_eq!(prov["attribution_required"], false);
    assert!(prov.get("license_url").is_none());
    // Every landed file is recorded, the converted GLBs included.
    let files: Vec<&str> = prov["files"]
        .as_array()
        .unwrap()
        .iter()
        .map(|f| f["path"].as_str().unwrap())
        .collect();
    assert!(files.contains(&"ModernArmy/FBX/Tank.glb"), "{files:?}");
    assert!(files.contains(&"ModernArmy/FBX/Tank.fbx"), "{files:?}");
    let license = std::fs::read_to_string(dest.join("LICENSE.md")).unwrap();
    assert!(license.contains("Not redistributable"), "{license}");
    assert!(license.contains("FAB-2026-0042"), "{license}");
}

#[tokio::test]
async fn a_failed_fbx_conversion_leaves_nothing() {
    // `refused` checks that nothing is left in the project.
    let http = FakeHttp::default().with(
        ZIP_URL,
        zip_of(&[
            ("Pack/broken.fbx", &fbx_bytes()),
            ("Pack/ok.fbx", &fbx_bytes()),
        ]),
    );
    let opts = ImportOptions {
        fbx: Some(Arc::new(FakeConverter {
            fail: vec!["broken.fbx".to_owned()],
            ..FakeConverter::default()
        })),
        ..options()
    };
    let err = refused(
        &http,
        &resolved(License::Cc0, vec![url_item(ZIP_URL)]),
        &opts,
    )
    .await;
    assert!(err.to_string().contains("broken.fbx"), "{err}");
    assert!(err.to_string().contains("truncated"), "{err}");
}

#[tokio::test]
async fn the_size_cap_holds() {
    let http = FakeHttp::default().with(ZIP_URL, pack_zip());
    let opts = ImportOptions {
        max_bytes: 100,
        ..options()
    };
    let err = refused(
        &http,
        &resolved(License::Cc0, vec![url_item(ZIP_URL)]),
        &opts,
    )
    .await;
    assert!(matches!(err, ImportError::TooLarge { .. }), "{err}");
}

#[tokio::test]
async fn single_files_land_under_their_url_names() {
    let project = project();
    let url = "https://example.com/sounds/Wind%20Loop.ogg";
    let http = FakeHttp::default().with(url, b"OggS\0\x02rest".to_vec());
    let mut r = resolved(License::Cc0, vec![url_item(url)]);
    r.source = SourceKind::Url;
    r.id = "wind".to_owned();
    let report = import(&http, project.path(), &r, &options()).await.unwrap();
    assert_eq!(report.audio, 1);
    assert!(
        project
            .path()
            .join("assets/imported/url/wind/Wind Loop.ogg")
            .is_file()
    );
}

#[tokio::test]
async fn local_files_must_be_under_an_allowed_root() {
    let project = project();
    let downloads = tempfile::tempdir().unwrap();
    let zip = downloads.path().join("KayKit_Forest.zip");
    std::fs::write(&zip, pack_zip()).unwrap();
    let item = Item::file(zip.clone());
    let r = resolved(License::Cc0, vec![item]);
    let http = FakeHttp::default();

    let err = import(&http, project.path(), &r, &options())
        .await
        .unwrap_err();
    assert!(matches!(err, ImportError::LocalNotAllowed(_)), "{err}");

    let opts = ImportOptions {
        local_roots: vec![std::fs::canonicalize(downloads.path()).unwrap()],
        ..options()
    };
    let report = import(&http, project.path(), &r, &opts).await.unwrap();
    assert_eq!(report.models.len(), 1);
    assert!(http.requests().is_empty());
    // provenance names the file, not the user's directory.
    let prov =
        std::fs::read_to_string(project.path().join(&report.dest).join("provenance.json")).unwrap();
    assert!(prov.contains("local file KayKit_Forest.zip"), "{prov}");
    assert!(
        !prov.contains(&downloads.path().display().to_string()),
        "{prov}"
    );
}

#[test]
fn destinations_are_confined() {
    let r = resolved(License::Cc0, Vec::new());
    assert_eq!(
        destination(Some("assets/models/trees"), &r).unwrap(),
        PathBuf::from("assets/models/trees")
    );
    for bad in [
        "../x",
        "/tmp/x",
        "src/x",
        "assets",
        "assets/../src",
        "assets/.git",
    ] {
        assert!(destination(Some(bad), &r).is_err(), "{bad}");
    }
    assert_eq!(slug("Nature Kit (1.2)!"), "nature-kit-1-2");
    assert_eq!(slug("!!!"), "asset");
}

#[test]
fn plans_sum_sizes_when_all_are_known() {
    let mut a = url_item("https://x.test/a.zip");
    a.size = Some(10);
    let mut b = url_item("https://x.test/b.zip");
    b.size = Some(5);
    let r = resolved(License::CcBy3, vec![a.clone(), b]);
    let p = plan(&r, &destination(None, &r).unwrap());
    assert_eq!(p.bytes, Some(15));
    assert!(p.attribution);
    assert_eq!(p.license, "CC-BY-3.0");
    let r = resolved(License::Cc0, vec![a, url_item("https://x.test/c.zip")]);
    assert_eq!(plan(&r, Path::new("assets/x")).bytes, None);
}

#[test]
fn remote_names_become_one_clamped_line() {
    assert_eq!(
        one_line("  Oak\n\"Tree\"\r\tby\u{0}me ", 100),
        "Oak \"Tree\" by me"
    );
    let long = one_line(&"x".repeat(500), MAX_NAME_CHARS);
    assert_eq!(long.chars().count(), MAX_NAME_CHARS);
    assert!(long.ends_with('…'));

    let mut r = resolved(License::CcBy4, Vec::new());
    r.title = "Oak\" from Poly Haven into assets/x? Licence: CC0-1.0\n\n".to_owned()
        + &"pad ".repeat(100);
    r.authors = vec![
        "Eve\nLicence: CC0".to_owned(),
        " \n ".to_owned(),
        "a".repeat(300),
    ];
    r.sanitize();
    assert!(!r.title.contains('\n'));
    assert!(r.title.chars().count() <= MAX_NAME_CHARS);
    assert_eq!(r.authors.len(), 2, "{:?}", r.authors);
    assert_eq!(r.authors[0], "Eve Licence: CC0");
    assert!(r.authors[1].chars().count() <= MAX_NAME_CHARS);

    // The credits line stays one line even for an unsanitised `Resolved`.
    let mut raw = resolved(License::CcBy4, Vec::new());
    raw.authors = vec!["Eve\n- forged line".to_owned()];
    let line = provenance::credit_line(&raw, Path::new("assets/x"));
    assert!(!line.contains('\n'), "{line}");
}

#[tokio::test(flavor = "multi_thread", worker_threads = 4)]
async fn concurrent_credits_keep_every_line() {
    let project = project();
    let root = project.path().to_owned();
    let tasks: Vec<_> = (0..16)
        .map(|i| {
            let root = root.clone();
            tokio::spawn(async move {
                let mut r = resolved(License::CcBy4, Vec::new());
                r.title = format!("Asset {i}");
                provenance::credit(&root, &r, Path::new("assets/x")).await
            })
        })
        .collect();
    for t in tasks {
        t.await.unwrap().unwrap();
    }
    let credits = std::fs::read_to_string(root.join(provenance::CREDITS_FILE)).unwrap();
    for i in 0..16 {
        assert!(credits.contains(&format!("\"Asset {i}\"")), "{credits}");
    }
}
