//! Inputs of the script debugging tools (docs/remote-control.md "Script
//! debugging", docs/scripting.md "Debugging scripts").

use schemars::JsonSchema;
use serde::{Deserialize, Serialize};
use serde_json::Value;

use super::EntityRef;

/// A path inside `self`: a dotted string ("inventory.slots") or the keys.
#[derive(Debug, Clone, PartialEq, Serialize, Deserialize, JsonSchema)]
#[serde(untagged)]
pub enum InspectPath {
    /// Dotted keys, e.g. "target.position".
    Dotted(String),
    /// The keys, for names containing dots.
    Keys(Vec<String>),
}

#[derive(Debug, Clone, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct ScriptInspectParams {
    /// The scripted entity: integer id (preferred) or exact unique name.
    pub entity: EntityRef,
    /// Only this value inside `self`.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub path: Option<InspectPath>,
    /// Table nesting to expand, 1..8 (default 3).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub depth: Option<u32>,
    /// Values to return in all, 1..2000 (default 200).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub max_entries: Option<u32>,
}

#[derive(Debug, Clone, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct ScriptCallParams {
    /// The scripted entity: integer id (preferred) or exact unique name.
    pub entity: EntityRef,
    /// A function the script defines on `self` or its module (a plain name,
    /// e.g. "`take_damage`"); it is called as `fn(self, args...)`.
    #[serde(rename = "fn")]
    pub function: String,
    /// Arguments (JSON values; [x, y, z] arrays become vec3), at most 16.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub args: Option<Vec<Value>>,
}

#[derive(Debug, Clone, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct ScriptEvalParams {
    /// Lua source (at most 16 KiB); `return` values come back.
    pub code: String,
    /// Bind `self` to this entity's running script.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub entity: Option<EntityRef>,
    /// VM instruction budget (default 1000000; capped at the callback budget).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub instructions: Option<u64>,
}

#[cfg(test)]
mod tests {
    use serde_json::json;

    use super::*;

    #[test]
    fn call_renames_fn_and_paths_accept_both_forms() {
        let c: ScriptCallParams =
            serde_json::from_value(json!({"entity": 3, "fn": "hurt", "args": [2]})).unwrap();
        assert_eq!(
            serde_json::to_value(&c).unwrap(),
            json!({"entity": 3, "fn": "hurt", "args": [2]})
        );
        let i: ScriptInspectParams =
            serde_json::from_value(json!({"entity": "guard", "path": ["a.b", "c"]})).unwrap();
        assert_eq!(
            i.path,
            Some(InspectPath::Keys(vec!["a.b".into(), "c".into()]))
        );
    }
}
