//! Game-camera and follow-rig tools (ROADMAP G15.2): choose the camera the
//! player sees through and look through it, and attach or drive a
//! third-person follow rig. Descriptions live in `content/tools/<tool>.md`.

use rmcp::handler::server::wrapper::Parameters;
use rmcp::model::CallToolResult;
use rmcp::{tool, tool_router};
use serde_json::Value;

use super::QuatServer;
use super::results::{invalid_input, to_params};
use crate::params::{
    CameraActiveGetParams, CameraActiveSetParams, CameraFollowGetParams, CameraFollowSetParams,
};

/// `camera.follow.set` takes the `follow_rig` fields at the top level: the
/// typed ones plus `more`, flattened. A field given both ways is a mistake.
fn follow_set_params(p: &CameraFollowSetParams) -> Result<Value, String> {
    let mut out = to_params(p);
    let Some(obj) = out.as_object_mut() else {
        return Ok(out);
    };
    if let Some(Value::Object(extra)) = obj.remove("more") {
        for (k, v) in extra {
            if obj.contains_key(&k) {
                return Err(format!(
                    "`{k}` is given twice (as a parameter and in `more`)"
                ));
            }
            obj.insert(k, v);
        }
    }
    Ok(out)
}

#[tool_router(router = camera_tools, vis = "pub(super)")]
impl QuatServer {
    #[doc = include_str!("../../content/tools/camera_active_get.md")]
    #[tool]
    async fn camera_active_get(&self, params: Parameters<CameraActiveGetParams>) -> CallToolResult {
        self.run("camera.active.get", Some(to_params(&params.0)))
            .await
    }

    #[doc = include_str!("../../content/tools/camera_active_set.md")]
    #[tool]
    async fn camera_active_set(&self, params: Parameters<CameraActiveSetParams>) -> CallToolResult {
        if params.0.entity.is_none() && params.0.view.is_none() {
            return invalid_input("pass `entity` (the camera to make active) and/or `view`");
        }
        self.run("camera.active.set", Some(to_params(&params.0)))
            .await
    }

    #[doc = include_str!("../../content/tools/camera_follow_get.md")]
    #[tool]
    async fn camera_follow_get(&self, params: Parameters<CameraFollowGetParams>) -> CallToolResult {
        self.run("camera.follow.get", Some(to_params(&params.0)))
            .await
    }

    #[doc = include_str!("../../content/tools/camera_follow_set.md")]
    #[tool]
    async fn camera_follow_set(&self, params: Parameters<CameraFollowSetParams>) -> CallToolResult {
        match follow_set_params(&params.0) {
            Ok(p) => self.run("camera.follow.set", Some(p)).await,
            Err(e) => invalid_input(&e),
        }
    }
}

// ---- policy (annotations, icons, outputs, confirmation: super::policy) ----

use super::icons::Group::Camera;
use super::policy::{Policy, read, write};

/// The policy row of every tool in this group.
pub(super) const POLICIES: &[Policy] = &[
    read("camera_active_get", "Read game camera", Camera),
    write("camera_active_set", "Set game camera", Camera, true),
    read("camera_follow_get", "Read follow rig", Camera),
    write("camera_follow_set", "Drive follow rig", Camera, true),
];

#[cfg(test)]
mod tests {
    use super::*;
    use serde_json::json;

    #[test]
    fn follow_set_flattens_more_and_rejects_duplicates() {
        let p: CameraFollowSetParams = serde_json::from_value(json!({
            "target": "Player", "distance": 4, "immediate": true,
            "input": {"orbit": "look_x"}, "more": {"look_ahead_s": 0.3}
        }))
        .unwrap();
        let v = follow_set_params(&p).unwrap();
        assert_eq!(v["target"], "Player");
        assert_eq!(v["distance"], 4.0);
        assert_eq!(v["look_ahead_s"], 0.3);
        assert_eq!(v["input"]["orbit"], "look_x");
        assert!(v.get("more").is_none());

        let dup: CameraFollowSetParams =
            serde_json::from_value(json!({"distance": 4, "more": {"distance": 2}})).unwrap();
        assert!(follow_set_params(&dup).unwrap_err().contains("distance"));
    }
}
