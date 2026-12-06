//! Biome tools (ROADMAP R14.4). Descriptions live in `content/tools/<tool>.md`.

use rmcp::handler::server::wrapper::Parameters;
use rmcp::model::CallToolResult;
use rmcp::{tool, tool_router};

use super::QuatServer;
use super::results::to_params;
use crate::params::BiomePreviewParams;

#[tool_router(router = biome_tools, vis = "pub(super)")]
impl QuatServer {
    #[doc = include_str!("../../content/tools/biome_preview.md")]
    #[tool]
    async fn biome_preview(&self, params: Parameters<BiomePreviewParams>) -> CallToolResult {
        self.run("biome.preview", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/biome_status.md")]
    #[tool]
    async fn biome_status(&self) -> CallToolResult {
        self.run("biome.status", None).await
    }
}

// ---- policy (annotations, icons, outputs, confirmation: super::policy) ----

use super::icons::Group::World;
use super::outputs;
use super::policy::{Policy, read};

/// The policy row of every tool in this group.
pub(super) const POLICIES: &[Policy] = &[
    read("biome_preview", "Preview biome placement", World).output(outputs::contract::<outputs::BiomePreview>()),
    read("biome_status", "Biome placement status", World).output(outputs::contract::<outputs::BiomeStatus>()),
];

#[cfg(test)]
mod tests {
    use super::QuatServer;
    use crate::params::{BiomePreviewParams, RecipeRef};
    use serde_json::json;

    #[test]
    fn the_group_offers_biome_preview() {
        let names: Vec<String> =
            QuatServer::biome_tools().list_all().into_iter().map(|t| t.name.to_string()).collect();
        assert_eq!(names, ["biome_preview", "biome_status"]);
    }

    #[test]
    fn replies_match_the_output_contract() {
        use crate::server::outputs;
        let preview = outputs::contract::<outputs::BiomePreview>();
        let reply = json!({"entity": 4, "seed": 1, "tiles": 9, "area_m2": 9.0e6, "kept": 120,
            "recipes": [{"index": 0, "name": "pines", "enabled": true, "candidates": 400,
                         "kept": 120, "suppressed": 30, "pending": 4, "per_hectare": 0.13}],
            "samples": [{"recipe": 0, "position": [1.0, 2.0, 3.0], "rotation": [0.0, 0.0, 0.0, 1.0],
                         "scale": 1.1}]});
        assert!(preview.check(&reply).is_ok());
        assert!(preview.check(&json!({"entity": 4, "seed": 1, "tiles": 0, "area_m2": 0.0, "kept": 0,
            "recipes": [], "samples": [], "warning": "no terrain tiles are resident"})).is_ok());
        assert!(preview.check(&json!({"entity": 4})).is_err());
        let status = outputs::contract::<outputs::BiomeStatus>();
        assert!(status.check(&json!({"active": true, "jobs": 12, "placed": 10, "dropped": 0,
            "instances": 4321, "chunks": 7, "budget_chunks": 2048, "chunk_instances": 1024,
            "counting": 1, "writing": 0, "arena_capacity": 524_288, "arena_limit": 1_198_080, "arena_used": 9000,
            "arena_waiting": 0, "unresolved": 1, "wind_records": 70_000, "wind_dropped": 1})).is_ok());
        assert!(status.check(&json!({"active": true})).is_err());
    }

    #[test]
    fn params_serialize_as_the_engine_reads_them() {
        let p: BiomePreviewParams = serde_json::from_value(json!({
            "recipe": "pines", "region": {"min": [0, 0], "max": [100, 50]}
        }))
        .unwrap();
        assert_eq!(p.recipe, Some(RecipeRef::Name("pines".into())));
        let v = serde_json::to_value(&p).unwrap();
        assert_eq!(v["region"]["max"], json!([100.0, 50.0]));
        assert!(v.get("entity").is_none());
        assert!(v.get("samples").is_none());
        let by_index: BiomePreviewParams = serde_json::from_value(json!({"recipe": 2})).unwrap();
        assert_eq!(serde_json::to_value(&by_index).unwrap()["recipe"], 2);
        assert!(serde_json::from_value::<BiomePreviewParams>(json!({"area": 1})).is_err());
        assert!(
            serde_json::from_value::<BiomePreviewParams>(json!({"region": {"min": [0, 0]}})).is_err()
        );
    }
}
