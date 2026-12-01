//! Adapter tests on fixtures built from each site's documented API or page
//! structure (the development container cannot reach the sites; the PR
//! lists which sources still need a live smoke test).

use reqwest::Url;
use serde_json::json;

use super::*;
use crate::assets::fake::FakeHttp;
use crate::assets::import::{LicenseOrigin, Origin, SourceKind};
use crate::assets::license::License;

fn ctx<'a>(http: &'a FakeHttp, keys: &'a Keys) -> Ctx<'a, FakeHttp> {
    Ctx { http, keys }
}

fn url_req(url: &str) -> Request {
    Request {
        url: Some(url.to_owned()),
        ..Request::default()
    }
}

async fn resolve_url(http: &FakeHttp, keys: &Keys, url: &str) -> Result<Resolved, ImportError> {
    resolve(&ctx(http, keys), &url_req(url)).await
}

fn urls(r: &Resolved) -> Vec<String> {
    r.items
        .iter()
        .map(|i| match &i.origin {
            Origin::Url(u) => u.clone(),
            Origin::File(p) => p.display().to_string(),
        })
        .collect()
}

#[test]
fn urls_are_routed_to_their_sources() {
    for (url, kind, id) in [
        (
            "https://polyhaven.com/a/rock_moss_set_01",
            SourceKind::PolyHaven,
            "rock_moss_set_01",
        ),
        (
            "https://ambientcg.com/view?id=Rock023",
            SourceKind::AmbientCg,
            "Rock023",
        ),
        (
            "https://ambientcg.com/a/Ground054",
            SourceKind::AmbientCg,
            "Ground054",
        ),
        (
            "https://www.kenney.nl/assets/nature-kit",
            SourceKind::Kenney,
            "nature-kit",
        ),
        (
            "https://quaternius.com/packs/ultimatenature.html",
            SourceKind::Quaternius,
            "ultimatenature",
        ),
        (
            "https://poly.pizza/m/9oCa3WHaQH",
            SourceKind::PolyPizza,
            "9oCa3WHaQH",
        ),
        (
            "https://sketchfab.com/3d-models/old-oak-tree-0123456789abcdef0123456789abcdef",
            SourceKind::Sketchfab,
            "0123456789abcdef0123456789abcdef",
        ),
        (
            "https://sketchfab.com/models/0123456789abcdef0123456789abcdef/embed",
            SourceKind::Sketchfab,
            "0123456789abcdef0123456789abcdef",
        ),
        (
            "https://opengameart.org/content/fantasy-ui",
            SourceKind::OpenGameArt,
            "fantasy-ui",
        ),
    ] {
        let got = detect(&Url::parse(url).unwrap());
        assert_eq!(got, Some((kind, id.to_owned())), "{url}");
    }
    for other in [
        "https://polyhaven.com/models",
        "https://kenney.nl/assets",
        "https://example.com/tree.glb",
        "https://sketchfab.com/3d-models/no-uid-here",
    ] {
        assert_eq!(detect(&Url::parse(other).unwrap()), None, "{other}");
    }
}

#[tokio::test]
async fn itch_urls_point_to_the_local_route() {
    let err = resolve_url(
        &FakeHttp::default(),
        &Keys::default(),
        "https://kaylousberg.itch.io/kaykit-forest",
    )
    .await
    .unwrap_err();
    assert!(err.to_string().contains("source: \"kaykit\""), "{err}");
}

#[tokio::test]
async fn direct_urls_need_a_declared_licence() {
    let http = FakeHttp::default();
    let keys = Keys::default();
    let err = resolve_url(&http, &keys, "https://cdn.example.com/models/Tree%201.glb")
        .await
        .unwrap_err();
    assert!(matches!(err, ImportError::License(_)), "{err}");

    let mut req = url_req("https://cdn.example.com/models/Tree%201.glb");
    req.license = Some("CC-BY-NC 4.0".to_owned());
    let err = resolve(&ctx(&http, &keys), &req).await.unwrap_err();
    assert!(err.to_string().contains("does not allow shipping"), "{err}");

    req.license = Some("CC-BY 4.0".to_owned());
    let r = resolve(&ctx(&http, &keys), &req).await.unwrap();
    assert_eq!(r.source, SourceKind::Url);
    assert_eq!(r.license, License::CcBy4);
    assert_eq!(r.license_origin, LicenseOrigin::Declared);
    assert_eq!(r.id, "tree-1");
    assert_eq!(r.title, "Tree 1.glb");
    assert!(
        http.requests().is_empty(),
        "nothing fetched while resolving"
    );
}

#[test]
fn local_packs_of_cc0_creators_declare_their_usual_licence() {
    let req = Request {
        path: Some("/home/me/Downloads/KayKit_Forest_Nature_Pack_1.0_FREE.zip".into()),
        source: Some(SourceKind::KayKit),
        ..Request::default()
    };
    let r = direct::local(req.path.as_deref().unwrap(), &req).unwrap();
    assert_eq!(r.source, SourceKind::KayKit);
    assert_eq!(r.license, License::Cc0);
    // Nothing proves the file is a KayKit pack: the licence is declared.
    assert_eq!(r.license_origin, LicenseOrigin::Declared);
    assert!(
        r.notes[0].contains("not read from the file"),
        "{:?}",
        r.notes
    );
    assert_eq!(r.id, "kaykit_forest_nature_pack_1-0_free");

    // A licence the user declares replaces the default.
    let by = Request {
        license: Some("CC-BY-4.0".to_owned()),
        ..req.clone()
    };
    let r = direct::local(by.path.as_deref().unwrap(), &by).unwrap();
    assert_eq!(r.license, License::CcBy4);
    assert_eq!(r.license_origin, LicenseOrigin::Declared);
    assert!(r.notes.is_empty());

    let plain = Request {
        path: req.path.clone(),
        ..Request::default()
    };
    assert!(matches!(
        direct::local(plain.path.as_deref().unwrap(), &plain),
        Err(ImportError::License(_))
    ));
}

#[tokio::test]
async fn poly_haven_models_textures_and_hdris() {
    let file = |url: &str, size: u64| json!({"url": url, "size": size, "md5": "abc"});
    let http = FakeHttp::default()
        .json("https://api.polyhaven.com/info/fir_sapling", &json!({"name": "Fir Sapling", "type": 2, "authors": {"Rico Cilliers": "All"}}))
        .json("https://api.polyhaven.com/files/fir_sapling", &json!({"gltf": {"1k": {"gltf": {
            "url": "https://dl.polyhaven.org/file/ph-assets/Models/gltf/1k/fir_sapling/fir_sapling_1k.gltf",
            "size": 10, "md5": "m1",
            "include": {"textures/fir_bark_diff_1k.jpg": file("https://dl.polyhaven.org/file/ph-assets/x/fir_bark_diff_1k.jpg", 20)}
        }}}}))
        .json("https://api.polyhaven.com/info/rock_wall", &json!({"name": "Rock Wall", "type": 1, "authors": {"Dario Barresi": "All"}}))
        .json("https://api.polyhaven.com/files/rock_wall", &json!({
            "Diffuse": {"1k": {"jpg": file("https://dl.polyhaven.org/file/rock_wall_diff_1k.jpg", 5), "png": file("https://dl.polyhaven.org/file/rock_wall_diff_1k.png", 9)}},
            "nor_gl": {"1k": {"jpg": file("https://dl.polyhaven.org/file/rock_wall_nor_gl_1k.jpg", 5)}},
            "blend": {"1k": {"blend": file("https://dl.polyhaven.org/file/rock_wall_1k.blend", 50)}}
        }))
        .json("https://api.polyhaven.com/info/sky", &json!({"name": "Sky", "type": 0, "authors": {"Greg Zaal": "All"}}))
        .json("https://api.polyhaven.com/files/sky", &json!({"hdri": {"1k": {"hdr": file("https://dl.polyhaven.org/file/sky_1k.hdr", 7), "exr": file("https://dl.polyhaven.org/file/sky_1k.exr", 8)}}}));
    let keys = Keys::default();
    let r = resolve_url(&http, &keys, "https://polyhaven.com/a/fir_sapling")
        .await
        .unwrap();
    assert_eq!(r.license, License::Cc0);
    assert_eq!(r.authors, vec!["Rico Cilliers"]);
    assert_eq!(r.items.len(), 2);
    assert_eq!(
        r.items[0].path.as_deref(),
        Some(std::path::Path::new("fir_sapling_1k.gltf"))
    );
    assert_eq!(r.items[0].md5.as_deref(), Some("m1"));
    assert_eq!(r.items[1].size, Some(20));

    let r = resolve_url(&http, &keys, "https://polyhaven.com/a/rock_wall")
        .await
        .unwrap();
    assert_eq!(
        urls(&r),
        vec![
            "https://dl.polyhaven.org/file/rock_wall_diff_1k.jpg",
            "https://dl.polyhaven.org/file/rock_wall_nor_gl_1k.jpg"
        ]
    );
    let r = resolve_url(&http, &keys, "https://polyhaven.com/a/sky")
        .await
        .unwrap();
    assert_eq!(urls(&r), vec!["https://dl.polyhaven.org/file/sky_1k.hdr"]);

    let mut req = url_req("https://polyhaven.com/a/sky");
    req.variant = Some("8k".to_owned());
    let err = resolve(&ctx(&http, &keys), &req).await.unwrap_err();
    assert!(err.to_string().contains("available: 1k"), "{err}");
}

#[tokio::test]
async fn poly_haven_refuses_downloads_from_other_hosts() {
    let http = FakeHttp::default()
        .json(
            "https://api.polyhaven.com/info/x",
            &json!({"name": "X", "type": 0}),
        )
        .json(
            "https://api.polyhaven.com/files/x",
            &json!({"hdri": {"1k": {"hdr": {"url": "https://evil.test/x.hdr", "size": 1}}}}),
        );
    let err = resolve_url(&http, &Keys::default(), "https://polyhaven.com/a/x")
        .await
        .unwrap_err();
    assert!(matches!(err, ImportError::Http(_)), "{err}");
}

#[tokio::test]
async fn ambientcg_picks_the_requested_resolution() {
    let api = "https://ambientcg.com/api/v2/full_json?id=Rock023&include=downloadData";
    let dl = |attr: &str, size: u64| json!({"attribute": attr, "fileName": format!("Rock023_{attr}.zip"), "fullDownloadPath": format!("https://ambientcg.com/get?file=Rock023_{attr}.zip"), "size": size});
    let http = FakeHttp::default().json(
        api,
        &json!({"foundAssets": [{
            "assetId": "Rock023", "displayName": "Rock 023", "dataType": "Material",
            "downloadFolders": {"default": {"downloadFiletypeCategories": {"zip": {"downloads": [
                dl("1K-JPG", 100), dl("1K-PNG", 200), dl("2K-JPG", 300)
            ]}}}}
        }]}),
    );
    let keys = Keys::default();
    let r = resolve_url(&http, &keys, "https://ambientcg.com/view?id=Rock023")
        .await
        .unwrap();
    assert_eq!(
        urls(&r),
        vec!["https://ambientcg.com/get?file=Rock023_1K-JPG.zip"]
    );
    assert!(r.items[0].archive);
    assert_eq!(r.items[0].size, Some(100));
    assert_eq!(r.title, "Rock 023");
    assert_eq!(r.license, License::Cc0);

    let mut req = url_req("https://ambientcg.com/view?id=Rock023");
    req.variant = Some("2k".to_owned());
    let r = resolve(&ctx(&http, &keys), &req).await.unwrap();
    assert_eq!(
        urls(&r),
        vec!["https://ambientcg.com/get?file=Rock023_2K-JPG.zip"]
    );
    req.variant = Some("1K-PNG".to_owned());
    let r = resolve(&ctx(&http, &keys), &req).await.unwrap();
    assert_eq!(r.items[0].size, Some(200));
    req.variant = Some("8k".to_owned());
    let err = resolve(&ctx(&http, &keys), &req).await.unwrap_err();
    assert!(err.to_string().contains("1K-JPG, 1K-PNG, 2K-JPG"), "{err}");
}

const KENNEY_PAGE: &str = r#"<!doctype html><html><head>
<meta property="og:title" content="Nature Kit · Kenney"><title>Nature Kit · Kenney</title></head>
<body><h1>Nature Kit</h1>
<a href="/assets/category:3D">3D</a>
<a class="button" href="/media/pages/assets/nature-kit/0a1b2c3d-1700000000/kenney_nature-kit.zip">Download</a>
<a href="https://evil.test/kenney_nature-kit.zip">mirror</a>
<p>License: Creative Commons CC0</p></body></html>"#;

#[tokio::test]
async fn kenney_page_to_pack_zip() {
    let http = FakeHttp::default().with("https://kenney.nl/assets/nature-kit", KENNEY_PAGE);
    let r = resolve_url(
        &http,
        &Keys::default(),
        "https://kenney.nl/assets/nature-kit",
    )
    .await
    .unwrap();
    assert_eq!(
        urls(&r),
        vec![
            "https://kenney.nl/media/pages/assets/nature-kit/0a1b2c3d-1700000000/kenney_nature-kit.zip"
        ]
    );
    assert!(r.items[0].archive);
    assert_eq!(r.title, "Nature Kit");
    assert_eq!(r.license, License::Cc0);
    assert_eq!(r.license_origin, LicenseOrigin::Source);

    // A page without the CC0 statement needs a declared licence.
    let http = FakeHttp::default().with(
        "https://kenney.nl/assets/nature-kit",
        KENNEY_PAGE.replace("Creative Commons CC0", "see page"),
    );
    let err = resolve_url(
        &http,
        &Keys::default(),
        "https://kenney.nl/assets/nature-kit",
    )
    .await
    .unwrap_err();
    assert!(matches!(err, ImportError::License(_)), "{err}");
}

#[tokio::test]
async fn quaternius_direct_zips_or_the_local_route() {
    let page = r#"<html><head><title>Ultimate Nature Pack</title></head><body>
        <a href="https://quaternius.com/downloads/UltimateNature.zip">Download</a>
        <p>CC0 License</p></body></html>"#;
    let http = FakeHttp::default().with("https://quaternius.com/packs/ultimatenature.html", page);
    let r = resolve_url(
        &http,
        &Keys::default(),
        "https://quaternius.com/packs/ultimatenature.html",
    )
    .await
    .unwrap();
    assert_eq!(
        urls(&r),
        vec!["https://quaternius.com/downloads/UltimateNature.zip"]
    );
    assert_eq!(r.title, "Ultimate Nature Pack");

    let drive = r#"<html><body><a href="https://drive.google.com/drive/folders/abc">Download</a> CC0</body></html>"#;
    let http = FakeHttp::default().with("https://quaternius.com/packs/ultimatenature.html", drive);
    let err = resolve_url(
        &http,
        &Keys::default(),
        "https://quaternius.com/packs/ultimatenature.html",
    )
    .await
    .unwrap_err();
    let text = err.to_string();
    assert!(
        text.contains("drive.google.com") && text.contains("source: \"quaternius\""),
        "{text}"
    );
}

fn pizza(licence: &str) -> serde_json::Value {
    json!({"ID": "9oCa3WHaQH", "Title": "Pine Tree", "Creator": {"Username": "Quaternius"},
           "Licence": licence, "Download": "https://static.poly.pizza/1b2c3d.glb", "Tri Count": 320})
}

#[tokio::test]
async fn poly_pizza_needs_its_key_and_reads_the_licence() {
    let api = "https://api.poly.pizza/v1.1/model/9oCa3WHaQH";
    let page = "https://poly.pizza/m/9oCa3WHaQH";
    let http = FakeHttp::default().json(api, &pizza("CC-BY 3.0")).requires(
        api,
        polypizza::KEY_HEADER,
        "k3y",
    );

    let err = resolve_url(&http, &Keys::default(), page)
        .await
        .unwrap_err();
    assert!(err.to_string().contains("QUAT_MCP_POLYPIZZA_KEY"), "{err}");

    let keys = Keys {
        poly_pizza: Some("k3y".to_owned()),
        ..Keys::default()
    };
    let r = resolve_url(&http, &keys, page).await.unwrap();
    assert_eq!(r.license, License::CcBy3);
    assert_eq!(r.authors, vec!["Quaternius"]);
    assert_eq!(urls(&r), vec!["https://static.poly.pizza/1b2c3d.glb"]);
    assert_eq!(
        r.items[0].path.as_deref(),
        Some(std::path::Path::new("pine-tree.glb"))
    );
    // The key went as a header, only to the API.
    let reqs = http.requests();
    assert_eq!(
        reqs.last().unwrap().header.as_deref(),
        Some(polypizza::KEY_HEADER)
    );

    let http = FakeHttp::default().json(api, &pizza("CC0 1.0"));
    assert_eq!(
        resolve_url(&http, &keys, page).await.unwrap().license,
        License::Cc0
    );
    let http = FakeHttp::default().json(api, &pizza("Personal Use"));
    assert!(matches!(
        resolve_url(&http, &keys, page).await,
        Err(ImportError::License(_))
    ));
}

const UID: &str = "0123456789abcdef0123456789abcdef";

fn sketchfab_model(slug: &str, downloadable: bool) -> serde_json::Value {
    json!({"uid": UID, "name": "Old Oak", "isDownloadable": downloadable,
           "license": {"slug": slug, "label": "x", "url": "https://creativecommons.org/"},
           "user": {"username": "oakmaker", "displayName": "Oak Maker"}, "faceCount": 12000})
}

#[tokio::test]
async fn sketchfab_downloads_only_redistributable_models_with_a_token() {
    let info = format!("https://api.sketchfab.com/v3/models/{UID}");
    let dl = format!("https://api.sketchfab.com/v3/models/{UID}/download");
    let page = format!("https://sketchfab.com/3d-models/old-oak-{UID}");
    let downloads = json!({
        "glb": {"url": "https://media.sketchfab.com/archives/signed/old_oak.glb?sig=1", "size": 1234, "expires": 300},
        "gltf": {"url": "https://media.sketchfab.com/archives/signed/old_oak.zip?sig=1", "size": 2345, "expires": 300}
    });
    let keys = Keys {
        sketchfab: Some("t0k".to_owned()),
        ..Keys::default()
    };
    let http = FakeHttp::default()
        .json(&info, &sketchfab_model("by", true))
        .json(&dl, &downloads)
        .requires(&dl, "Authorization", "Token t0k");

    let err = resolve_url(&http, &Keys::default(), &page)
        .await
        .unwrap_err();
    assert!(
        err.to_string().contains("QUAT_MCP_SKETCHFAB_TOKEN"),
        "{err}"
    );

    let r = resolve_url(&http, &keys, &page).await.unwrap();
    assert_eq!(r.license, License::CcBy4);
    assert_eq!(r.authors, vec!["Oak Maker"]);
    assert_eq!(
        urls(&r),
        vec!["https://media.sketchfab.com/archives/signed/old_oak.glb?sig=1"]
    );
    assert_eq!(
        r.items[0].path.as_deref(),
        Some(std::path::Path::new("old-oak.glb"))
    );
    // The signed download URL is fetched later, without the token.
    assert!(!http.requested("https://media.sketchfab.com/archives/signed/old_oak.glb?sig=1"));

    let mut req = url_req(&page);
    req.variant = Some("gltf".to_owned());
    let r = resolve(&ctx(&http, &keys), &req).await.unwrap();
    assert!(r.items[0].archive);

    for slug in ["by-nc", "by-nd", "st", "ed"] {
        let http = FakeHttp::default()
            .json(&info, &sketchfab_model(slug, true))
            .json(&dl, &downloads);
        let err = resolve_url(&http, &keys, &page).await.unwrap_err();
        assert!(matches!(err, ImportError::License(_)), "{slug}: {err}");
        assert!(!http.requested(&dl), "{slug}: asked for a download");
    }
    let http = FakeHttp::default().json(&info, &sketchfab_model("cc0", false));
    assert!(matches!(
        resolve_url(&http, &keys, &page).await,
        Err(ImportError::License(_))
    ));
}

const OGA_PAGE: &str = r#"<html><head><title>Fantasy Sounds | OpenGameArt.org</title></head><body>
<h2>Fantasy Sounds</h2>
<div class="field field-name-author-submitter"><a class="username" href="/users/composer">composer</a></div>
<div class="field field-name-field-art-licenses"><div class="field-items">
  <div class="field-item even"><a href="https://creativecommons.org/licenses/by/3.0/">CC-BY 3.0</a></div>
  <div class="field-item odd"><a href="http://www.gnu.org/licenses/gpl-3.0.html">GPL 3.0</a></div>
</div></div>
<div class="field field-name-field-art-files"><div class="field-items">
  <span class="file"><a href="https://opengameart.org/sites/default/files/wind%20loop.ogg">wind loop.ogg</a></span>
  <span class="file"><a href="https://opengameart.org/sites/default/files/sfx_pack.zip">sfx_pack.zip</a></span>
  <span class="file"><a href="https://opengameart.org/sites/default/files/project.blend">project.blend</a></span>
</div></div></body></html>"#;

#[tokio::test]
async fn opengameart_reads_licences_files_and_author() {
    let page = "https://opengameart.org/content/fantasy-sounds";
    let http = FakeHttp::default().with(page, OGA_PAGE);
    let r = resolve_url(&http, &Keys::default(), page).await.unwrap();
    assert_eq!(r.license, License::CcBy3);
    assert_eq!(r.authors, vec!["composer"]);
    assert_eq!(r.title, "Fantasy Sounds");
    assert_eq!(
        urls(&r),
        vec![
            "https://opengameart.org/sites/default/files/wind%20loop.ogg",
            "https://opengameart.org/sites/default/files/sfx_pack.zip"
        ]
    );
    assert!(r.items[1].archive);
    assert!(
        r.notes.iter().any(|n| n.contains("project.blend")),
        "{:?}",
        r.notes
    );

    let gpl_only = OGA_PAGE.replace(
        r#"<a href="https://creativecommons.org/licenses/by/3.0/">CC-BY 3.0</a>"#,
        "GPL 2.0",
    );
    let http = FakeHttp::default().with(page, gpl_only);
    let err = resolve_url(&http, &Keys::default(), page)
        .await
        .unwrap_err();
    assert!(matches!(err, ImportError::License(_)), "{err}");
    assert!(err.to_string().contains("GPL 3.0"), "{err}");

    let cc0_too = OGA_PAGE.replace("GPL 3.0", "CC0");
    let http = FakeHttp::default().with(page, cc0_too);
    assert_eq!(
        resolve_url(&http, &Keys::default(), page)
            .await
            .unwrap()
            .license,
        License::Cc0
    );
}

#[tokio::test]
async fn resolved_imports_run_end_to_end() {
    use crate::assets::archive::Limits;
    use crate::assets::import::tests::{pack_zip, project};
    use crate::assets::import::{ImportOptions, destination, run};

    let zip =
        "https://kenney.nl/media/pages/assets/nature-kit/0a1b2c3d-1700000000/kenney_nature-kit.zip";
    let http = FakeHttp::default()
        .with("https://kenney.nl/assets/nature-kit", KENNEY_PAGE)
        .with(zip, pack_zip());
    let r = resolve_url(
        &http,
        &Keys::default(),
        "https://kenney.nl/assets/nature-kit",
    )
    .await
    .unwrap();
    let project = project();
    let opts = ImportOptions {
        max_bytes: 1 << 26,
        limits: Limits::default(),
        overwrite: false,
        local_roots: Vec::new(),
    };
    let report = run(
        &http,
        project.path(),
        &r,
        &destination(None, &r).unwrap(),
        &opts,
    )
    .await
    .unwrap();
    assert_eq!(report.source, "Kenney");
    assert_eq!(report.models.len(), 1);
    assert!(report.models[0].starts_with("assets/imported/kenney/nature-kit/"));
}
