//! Input-action tools (ROADMAP G5) and camera rig tools (ROADMAP G15.1).
//! Descriptions live in `content/tools/<tool>.md`.

use rmcp::handler::server::wrapper::Parameters;
use rmcp::model::CallToolResult;
use rmcp::{tool, tool_router};
use serde_json::Value;

use super::QuatServer;
use super::results::{invalid_input, to_params};
use crate::params::{
    CameraRigFrameParams, CameraRigGetParams, CameraRigSetParams, InputActionsParams,
    InputBindParams, InputContextParams, InputInjectDeviceParams, InputInjectParams,
    InputMouseParams,
};

/// `camera.rig.set` takes the `camera_rig` fields at the top level: the
/// typed ones plus `more`, flattened. A field given both ways is a mistake.
fn rig_set_params(p: &CameraRigSetParams) -> Result<Value, String> {
    let mut out = to_params(p);
    let Some(obj) = out.as_object_mut() else {
        return Ok(out);
    };
    let more = obj.remove("more");
    if let Some(Value::Object(extra)) = more {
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

#[tool_router(router = input_tools, vis = "pub(super)")]
impl QuatServer {
    #[doc = include_str!("../../content/tools/input_mouse.md")]
    #[tool]
    async fn input_mouse(&self, params: Parameters<InputMouseParams>) -> CallToolResult {
        self.run("input.mouse", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/input_actions.md")]
    #[tool]
    async fn input_actions(&self, params: Parameters<InputActionsParams>) -> CallToolResult {
        self.run("input.actions", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/input_inject.md")]
    #[tool]
    async fn input_inject(&self, params: Parameters<InputInjectParams>) -> CallToolResult {
        self.run("input.inject", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/input_inject_device.md")]
    #[tool]
    async fn input_inject_device(
        &self,
        params: Parameters<InputInjectDeviceParams>,
    ) -> CallToolResult {
        let p = &params.0;
        if p.device.is_none() && p.clear != Some(true) {
            return invalid_input(
                "input_inject_device: give `device` (keyboard, mouse or gamepad), or `clear: true`.",
            );
        }
        self.run("input.inject_device", Some(to_params(p))).await
    }

    #[doc = include_str!("../../content/tools/input_bind.md")]
    #[tool]
    async fn input_bind(&self, params: Parameters<InputBindParams>) -> CallToolResult {
        self.run("input.bind", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/input_context.md")]
    #[tool]
    async fn input_context(&self, params: Parameters<InputContextParams>) -> CallToolResult {
        self.run("input.context", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/camera_rig_get.md")]
    #[tool]
    async fn camera_rig_get(&self, params: Parameters<CameraRigGetParams>) -> CallToolResult {
        self.run("camera.rig.get", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/camera_rig_set.md")]
    #[tool]
    async fn camera_rig_set(&self, params: Parameters<CameraRigSetParams>) -> CallToolResult {
        match rig_set_params(&params.0) {
            Ok(p) => self.run("camera.rig.set", Some(p)).await,
            Err(e) => invalid_input(&e),
        }
    }

    #[doc = include_str!("../../content/tools/camera_rig_frame.md")]
    #[tool]
    async fn camera_rig_frame(&self, params: Parameters<CameraRigFrameParams>) -> CallToolResult {
        self.run("camera.rig.frame", Some(to_params(&params.0)))
            .await
    }
}

// ---- policy (annotations, icons, outputs, confirmation: super::policy) ----

use super::icons::Group::{Camera, Sim};
use super::policy::{Policy, destroy, read, write};

/// The policy row of every tool in this group.
pub(super) const POLICIES: &[Policy] = &[
    read("camera_rig_get", "Read camera rig", Camera),
    write("camera_rig_set", "Drive camera rig", Camera, true),
    write("camera_rig_frame", "Frame with camera rig", Camera, true),
    read("input_actions", "Input actions", Sim),
    write("input_mouse", "Window mouse capture", Sim, true),
    write("input_inject", "Inject input", Sim, false),
    write("input_inject_device", "Inject device input", Sim, false),
    // Persists the player's rebinding file, replacing the action's bindings.
    destroy("input_bind", "Bind input", Sim, true),
    write("input_context", "Push/pop input context", Sim, false),
];

#[cfg(test)]
mod tests {
    use super::*;
    use serde_json::json;

    #[test]
    fn rig_set_flattens_more_and_rejects_duplicates() {
        let p: CameraRigSetParams = serde_json::from_value(json!({
            "yaw_deg": 45, "immediate": true, "more": {"yaw_step_deg": 90, "bounds": {"shape": "rect"}}
        }))
        .unwrap();
        let v = rig_set_params(&p).unwrap();
        assert_eq!(v["yaw_deg"], 45.0);
        assert_eq!(v["yaw_step_deg"], 90);
        assert_eq!(v["bounds"]["shape"], "rect");
        assert!(v.get("more").is_none());

        let dup: CameraRigSetParams =
            serde_json::from_value(json!({"yaw_deg": 45, "more": {"yaw_deg": 10}})).unwrap();
        assert!(rig_set_params(&dup).unwrap_err().contains("yaw_deg"));
    }
}
