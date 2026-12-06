//! World tools: sky, terrain heights, camera, screenshots and assets.
//! Descriptions live in `content/tools/<tool>.md`.

use rmcp::handler::server::wrapper::Parameters;
use rmcp::model::{CallToolResult, ContentBlock};
use rmcp::{tool, tool_router};
use serde::Deserialize;

use super::QuatServer;
use super::results::{error_result, invalid_input, to_params};
use crate::params::{
    AssetListParams, CameraFrameParams, CameraSetParams, EnvironmentSetParams, GroundHeightParams,
    PlaceOnGroundParams, ReloadModelParams, ScreenshotParams, SpawnModelParams, ViewRecordParams,
};

/// Most `world_ground_height` points one call may carry (contract limit).
pub const MAX_GROUND_POINTS: usize = 1024;

/// The engine's `render.screenshot` reply.
#[derive(Deserialize)]
struct Screenshot {
    data: String,
    #[serde(default = "default_mime")]
    mime: String,
    #[serde(default)]
    width: u64,
    #[serde(default)]
    height: u64,
}

fn default_mime() -> String {
    "image/png".to_owned()
}

impl QuatServer {
    /// Capture the viewport and return it as MCP image content.
    pub(super) async fn capture_screenshot(&self, params: ScreenshotParams) -> CallToolResult {
        let reply = match self
            .engine
            .call_with_timeout(
                "render.screenshot",
                Some(to_params(&params)),
                self.long_timeout(),
            )
            .await
        {
            Ok(v) => v,
            Err(e) => return error_result(&e),
        };
        let Ok(shot) = serde_json::from_value::<Screenshot>(reply) else {
            return invalid_input(
                "render.screenshot: the engine reply has no `data` field with the image; this is \
                 an engine bug.",
            );
        };
        let source = if params.camera.is_some() {
            "Screenshot from the requested camera (the viewport camera was not moved)"
        } else {
            "Viewport screenshot"
        };
        let caption = format!(
            "{source}, {}x{} px ({}).",
            shot.width, shot.height, shot.mime
        );
        CallToolResult::success(vec![
            ContentBlock::image(shot.data, shot.mime),
            ContentBlock::text(caption),
        ])
    }
}

#[tool_router(router = world_tools, vis = "pub(super)")]
impl QuatServer {
    // ---- environment / world ----------------------------------------------

    #[doc = include_str!("../../content/tools/environment_get.md")]
    #[tool]
    async fn environment_get(&self) -> CallToolResult {
        self.run("environment.get", None).await
    }

    #[doc = include_str!("../../content/tools/environment_set.md")]
    #[tool]
    async fn environment_set(&self, params: Parameters<EnvironmentSetParams>) -> CallToolResult {
        self.run("environment.set", Some(to_params(&params.0)))
            .await
    }

    #[doc = include_str!("../../content/tools/world_ground_height.md")]
    #[tool]
    async fn world_ground_height(&self, params: Parameters<GroundHeightParams>) -> CallToolResult {
        let n = params.0.points.len();
        if n == 0 {
            return invalid_input("world_ground_height: `points` is empty; give [[x, z], ...].");
        }
        if n > MAX_GROUND_POINTS {
            return invalid_input(format!(
                "world_ground_height: {n} points given, at most {MAX_GROUND_POINTS} per call; \
                 split the query."
            ));
        }
        self.run("world.ground_height", Some(to_params(&params.0)))
            .await
    }

    #[doc = include_str!("../../content/tools/world_place_on_ground.md")]
    #[tool]
    async fn world_place_on_ground(
        &self,
        params: Parameters<PlaceOnGroundParams>,
    ) -> CallToolResult {
        self.run("world.place_on_ground", Some(to_params(&params.0)))
            .await
    }

    #[doc = include_str!("../../content/tools/terrain_status.md")]
    #[tool]
    async fn terrain_status(&self) -> CallToolResult {
        self.run("terrain.status", None).await
    }

    #[doc = include_str!("../../content/tools/net_status.md")]
    #[tool]
    async fn net_status(&self) -> CallToolResult {
        self.run("net.status", None).await
    }

    // ---- camera / screenshot ----------------------------------------------

    #[doc = include_str!("../../content/tools/camera_get.md")]
    #[tool]
    async fn camera_get(&self) -> CallToolResult {
        self.run("camera.get", None).await
    }

    #[doc = include_str!("../../content/tools/camera_set.md")]
    #[tool]
    async fn camera_set(&self, params: Parameters<CameraSetParams>) -> CallToolResult {
        self.run("camera.set", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/camera_frame.md")]
    #[tool]
    async fn camera_frame(&self, params: Parameters<CameraFrameParams>) -> CallToolResult {
        self.run("camera.frame", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/screenshot.md")]
    #[tool]
    async fn screenshot(&self, params: Parameters<ScreenshotParams>) -> CallToolResult {
        self.capture_screenshot(params.0).await
    }

    #[doc = include_str!("../../content/tools/view_record.md")]
    #[tool]
    async fn view_record(&self, params: Parameters<ViewRecordParams>) -> CallToolResult {
        // The engine replies after the last frame is written.
        let timeout = params.0.reply_timeout(self.long_timeout());
        match self
            .engine
            .call_with_timeout("view.record", Some(to_params(&params.0)), timeout)
            .await
        {
            Ok(v) => super::results::json_result(&v),
            Err(e) => error_result(&e),
        }
    }

    #[doc = include_str!("../../content/tools/view_record_cancel.md")]
    #[tool]
    async fn view_record_cancel(&self) -> CallToolResult {
        self.run("view.record_cancel", None).await
    }

    // ---- assets -----------------------------------------------------------

    #[doc = include_str!("../../content/tools/asset_list.md")]
    #[tool]
    async fn asset_list(&self, params: Parameters<AssetListParams>) -> CallToolResult {
        self.run("asset.list", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/asset_missing.md")]
    #[tool]
    async fn asset_missing(&self) -> CallToolResult {
        self.run("assets.missing", None).await
    }

    #[doc = include_str!("../../content/tools/asset_list_models.md")]
    #[tool]
    async fn asset_list_models(&self) -> CallToolResult {
        self.run("asset.list_models", None).await
    }

    #[doc = include_str!("../../content/tools/asset_spawn_model.md")]
    #[doc = include_str!("../../content/components.md")]
    #[tool]
    async fn asset_spawn_model(&self, params: Parameters<SpawnModelParams>) -> CallToolResult {
        self.run_long("asset.spawn_model", Some(to_params(&params.0)))
            .await
    }

    #[doc = include_str!("../../content/tools/asset_reload.md")]
    #[tool]
    async fn asset_reload(&self, params: Parameters<ReloadModelParams>) -> CallToolResult {
        self.run("asset.reload", Some(to_params(&params.0))).await
    }
}

// ---- policy (annotations, icons, outputs, confirmation: super::policy) ----

use super::icons::Group::{Asset, Camera, World};
use super::outputs;
use super::policy::{Link, Policy, read, write};

/// The policy row of every tool in this group.
pub(super) const POLICIES: &[Policy] = &[
    // world: sky, weather, clock, terrain
    read("environment_get", "Read sky", World),
    write("environment_set", "Set sky", World, true),
    read("world_ground_height", "Ground height", World)
        .output(outputs::contract::<outputs::GroundHeights>()),
    write("world_place_on_ground", "Place on ground", World, true),
    read("terrain_status", "Terrain status", World)
        .output(outputs::contract::<outputs::TerrainStatus>()),
    read("net_status", "Network status", World)
        .output(outputs::contract::<outputs::NetStatus>()),
    read("camera_get", "Read camera", Camera),
    write("camera_set", "Move camera", Camera, true),
    write("camera_frame", "Frame entities", Camera, true),
    read("screenshot", "Screenshot", Camera),
    write("view_record", "Record frames", Camera, false).large(),
    write("view_record_cancel", "Cancel recording", Camera, true),
    read("asset_list", "List assets", Asset).large(),
    read("asset_list_models", "List models", Asset),
    read("asset_missing", "Missing scene assets", Asset),
    write("asset_reload", "Reload model from disk", Asset, true),
    write("asset_spawn_model", "Spawn model", Asset, false)
        .link(Link::Entity),
];
