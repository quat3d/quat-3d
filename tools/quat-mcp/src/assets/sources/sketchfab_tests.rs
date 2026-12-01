//! Sketchfab adapter tests (fixtures built from the Data API v3 docs):
//! licence refusals, the token, and the signed URL renewed at import.

use serde_json::json;

use super::tests::{ctx, resolve_url, url_req, urls};
use super::*;
use crate::assets::fake::FakeHttp;
use crate::assets::import::Refresh;
use crate::assets::license::License;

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

    // The import asks for a fresh signed URL (the preview's expires).
    let mut renewed = r.clone();
    let fresh = json!({
        "glb": {"url": "https://media.sketchfab.com/archives/signed/old_oak.glb?sig=2", "size": 1240},
        "gltf": {"url": "https://media.sketchfab.com/archives/signed/old_oak.zip?sig=2", "size": 2345}
    });
    let later = FakeHttp::default()
        .json(&dl, &fresh)
        .requires(&dl, "Authorization", "Token t0k");
    refresh(&ctx(&later, &keys), &mut renewed).await.unwrap();
    assert_eq!(
        urls(&renewed),
        vec!["https://media.sketchfab.com/archives/signed/old_oak.glb?sig=2"]
    );
    assert_eq!(renewed.items[0].size, Some(1240));
    // A model that stopped offering the previewed format is refused.
    let mut gone = r.clone();
    let later = FakeHttp::default().json(&dl, &json!({"gltf": fresh["gltf"]}));
    let err = refresh(&ctx(&later, &keys), &mut gone).await.unwrap_err();
    assert!(err.to_string().contains("preview it again"), "{err}");

    let mut req = url_req(&page);
    req.variant = Some("gltf".to_owned());
    let r = resolve(&ctx(&http, &keys), &req).await.unwrap();
    assert!(r.items[0].archive);
    assert!(matches!(
        &r.items[0].refresh,
        Some(Refresh::Sketchfab { gltf: true, .. })
    ));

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
