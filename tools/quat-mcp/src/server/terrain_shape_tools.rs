//! Terrain shape tools (ROADMAP R27.1): read and edit the terrain's synthesis
//! parameters (classic or vista: relief, ridge sharpness, erosion, world
//! seed). Descriptions live in `content/tools/<tool>.md`; the engine methods
//! are documented in docs/remote-control.md ("Terrain shape").

use rmcp::handler::server::wrapper::Parameters;
use rmcp::model::CallToolResult;
use rmcp::{tool, tool_router};

use serde_json::Value;

use super::QuatServer;
use super::results::{error_result, invalid_input, json_result, to_params};
use crate::assets::terrain_set::{cook_if_needed, project_sets};
use crate::params::{TerrainGetParams, TerrainSetParams, TerrainTextureSetsParams};

#[tool_router(router = terrain_shape_tools, vis = "pub(super)")]
impl QuatServer {
    #[doc = include_str!("../../content/tools/terrain_get.md")]
    #[tool]
    async fn terrain_get(&self, params: Parameters<TerrainGetParams>) -> CallToolResult {
        self.run("terrain.get", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/terrain_set.md")]
    #[tool]
    async fn terrain_set(&self, params: Parameters<TerrainSetParams>) -> CallToolResult {
        if params.0.fields.is_empty() {
            return invalid_input(
                "terrain_set: nothing to change; give at least one field, e.g. \
                 {\"fields\": {\"synthesis\": \"vista\", \"relief\": 2500}}.",
            );
        }
        // Project texture sets are cooked before the engine sees them (#295).
        let mut cooked = Vec::new();
        if let Some(material) = &params.0.fields.material {
            let root = &self.assets.config.project_root;
            for name in project_sets(material) {
                match cook_if_needed(root, &name).await {
                    Ok(true) => cooked.push(Value::String(name)),
                    Ok(false) => {}
                    Err(e) => return invalid_input(format!("terrain_set: {e}")),
                }
            }
        }
        match self.engine.call("terrain.set", Some(to_params(&params.0))).await {
            Ok(mut v) => {
                if !cooked.is_empty()
                    && let Some(obj) = v.as_object_mut()
                {
                    obj.insert("cooked_texture_sets".to_owned(), Value::Array(cooked));
                }
                json_result(&v)
            }
            Err(e) => error_result(&e),
        }
    }

    #[doc = include_str!("../../content/tools/terrain_texture_sets.md")]
    #[tool]
    async fn terrain_texture_sets(
        &self,
        params: Parameters<TerrainTextureSetsParams>,
    ) -> CallToolResult {
        self.run("terrain.texture_sets", Some(to_params(&params.0))).await
    }
}

// ---- policy (annotations, icons, outputs, confirmation: super::policy) ----

use super::icons::Group::World;
use super::policy::{Policy, read, write};

/// The policy row of every tool in this group.
pub(super) const POLICIES: &[Policy] = &[
    read("terrain_get", "Read terrain shape", World),
    write("terrain_set", "Set terrain shape", World, true),
    read("terrain_texture_sets", "List terrain texture sets", World),
];
