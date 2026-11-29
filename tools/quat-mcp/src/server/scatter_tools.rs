//! Scatter tools (ROADMAP R9.5). Descriptions live in `content/tools/<tool>.md`.

use rmcp::handler::server::wrapper::Parameters;
use rmcp::model::CallToolResult;
use rmcp::{tool, tool_router};

use super::QuatServer;
use super::results::to_params;
use crate::params::{ScatterInfoParams, ScatterStrokeParams, ScatterUndoParams};

#[tool_router(router = scatter_tools, vis = "pub(super)")]
impl QuatServer {
    #[doc = include_str!("../../content/tools/scatter_stroke.md")]
    #[tool]
    async fn scatter_stroke(&self, params: Parameters<ScatterStrokeParams>) -> CallToolResult {
        self.run("scatter.stroke", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/scatter_undo.md")]
    #[tool]
    async fn scatter_undo(&self, params: Parameters<ScatterUndoParams>) -> CallToolResult {
        self.run("scatter.undo", Some(to_params(&params.0))).await
    }

    #[doc = include_str!("../../content/tools/scatter_info.md")]
    #[tool]
    async fn scatter_info(&self, params: Parameters<ScatterInfoParams>) -> CallToolResult {
        self.run("scatter.info", Some(to_params(&params.0))).await
    }
}

// ---- policy (annotations, icons, outputs, confirmation: super::policy) ----

use super::icons::Group::World;
use super::policy::{Policy, destroy, read, write};

/// The policy row of every tool in this group.
pub(super) const POLICIES: &[Policy] = &[
    write("scatter_stroke", "Paint scatter stroke", World, false),
    destroy("scatter_undo", "Undo scatter strokes", World, false),
    read("scatter_info", "Scatter result", World),
];

#[cfg(test)]
mod tests {
    use std::collections::BTreeSet;

    use super::QuatServer;
    use crate::params::{ScatterStrokeParams, ScatterUndoParams, StrokeOp};
    use serde_json::json;

    #[test]
    fn the_group_offers_every_scatter_method() {
        let names: BTreeSet<String> = QuatServer::scatter_tools()
            .list_all()
            .into_iter()
            .map(|t| t.name.to_string())
            .collect();
        let expected: BTreeSet<String> = ["scatter_stroke", "scatter_undo", "scatter_info"]
            .into_iter()
            .map(String::from)
            .collect();
        assert_eq!(names, expected);
    }

    #[test]
    fn strokes_serialize_as_the_engine_reads_them() {
        let p: ScatterStrokeParams = serde_json::from_value(json!({
            "entity": "hedge", "centre": [3.5, -2], "op": "erase", "strength": 0.5
        }))
        .unwrap();
        assert_eq!(p.op, Some(StrokeOp::Erase));
        let v = serde_json::to_value(&p).unwrap();
        assert_eq!(v["op"], "erase");
        assert_eq!(v["centre"], json!([3.5, -2.0]));
        assert!(v.get("seed").is_none());
        assert!(v.get("radius").is_none());
        assert!(
            serde_json::from_value::<ScatterStrokeParams>(json!({"entity": 1, "centre": [0, 0], "op": "paint"}))
                .is_err()
        );
        assert!(serde_json::from_value::<ScatterStrokeParams>(json!({"entity": 1})).is_err());
        assert!(
            serde_json::from_value::<ScatterUndoParams>(json!({"entity": 1, "steps": 2})).is_err()
        );
    }
}
