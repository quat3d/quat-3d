//! Inputs of the project-authoring tools (issue #335; docs/remote-control.md
//! "Project authoring"): the project's action map, game.json and data files.

use schemars::JsonSchema;
use serde::{Deserialize, Serialize};
use serde_json::{Map, Value};

#[derive(Debug, Clone, Default, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct InputDefineParams {
    /// An action in the actions.json format: `{name, type: "button" | "axis1d"
    /// | "axis2d", context?, bindings?: ["key:space", ...], trigger?,
    /// modifiers?, press_point?}`. Replaces the project's action of that name.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub action: Option<Map<String, Value>>,
    /// A context: `{name, active?, exclusive?, consume?}`. Replaces the
    /// project's context of that name.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub context: Option<Map<String, Value>>,
}

#[derive(Debug, Clone, Default, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct InputRemoveParams {
    /// Name of an action in the project's actions.json.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub action: Option<String>,
    /// Name of a context in the project's actions.json (no action may still use it).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub context: Option<String>,
}

/// game.json fields to change, as a JSON merge patch: `{"version": "1.1.0"}`,
/// `{"window": {"width": 1920}}`; `null` removes an optional field (`icon`,
/// `mcp`, `engine`).
#[derive(Debug, Clone, Default, Serialize, Deserialize, JsonSchema)]
#[serde(transparent)]
pub struct ProjectSetParams(pub Map<String, Value>);

#[derive(Debug, Clone, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct AssetReadTextParams {
    /// A data file under assets/data/ (.json, .txt, .csv, .md), project-relative.
    pub path: String,
}

#[derive(Debug, Clone, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct AssetWriteTextParams {
    /// A data file under assets/data/ (.json, .txt, .csv, .md), project-relative,
    /// e.g. "assets/data/units.json". Folders are created.
    pub path: String,
    /// The file's whole new content (at most 1 MiB; .json must parse).
    pub text: String,
}

#[cfg(test)]
mod tests {
    use serde_json::json;

    use super::*;

    #[test]
    fn project_set_is_the_patch_itself() {
        let p: ProjectSetParams =
            serde_json::from_value(json!({"version": "1.1.0", "icon": null})).unwrap();
        assert_eq!(
            serde_json::to_value(&p).unwrap(),
            json!({"version": "1.1.0", "icon": null})
        );
    }

    #[test]
    fn input_define_passes_entries_through() {
        let p: InputDefineParams = serde_json::from_value(json!({
            "action": {"name": "dash", "type": "button", "bindings": ["key:shift"]}
        }))
        .unwrap();
        let v = serde_json::to_value(&p).unwrap();
        assert_eq!(v["action"]["bindings"][0], "key:shift");
        assert!(v.get("context").is_none());
    }
}
