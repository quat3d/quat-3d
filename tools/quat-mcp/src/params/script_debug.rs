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
    #[schemars(range(min = 1, max = 8))]
    pub depth: Option<u32>,
    /// Values to return in all, 1..2000 (default 200).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    #[schemars(range(min = 1, max = 2000))]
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
    /// VM instruction budget (default 1000000; capped at the callback budget;
    /// counted in steps of 1000).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    #[schemars(range(min = 1, max = 100_000_000))]
    pub instructions: Option<u64>,
}

/// `"all"`: every breakpoint or watch.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, JsonSchema)]
pub enum All {
    #[serde(rename = "all")]
    All,
}

/// What to remove: an id from `script_debug`, or `"all"`.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, JsonSchema)]
#[serde(untagged)]
pub enum Removal {
    /// One breakpoint or watch.
    Id(u32),
    /// All of them.
    All(All),
}

#[derive(Debug, Clone, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct ScriptBreakParams {
    /// The script, as `script_list` shows it (relative to assets/scripts/,
    /// e.g. "enemies/guard.lua"). Required unless `remove` is given.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub file: Option<String>,
    /// 1-based line number in `file`.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    #[schemars(range(min = 1))]
    pub line: Option<u32>,
    /// Stop only when this Lua expression over the line's locals holds,
    /// e.g. "self.hp < 10" (at most 1024 characters).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub condition: Option<String>,
    /// Remove a breakpoint (its id) or all of them instead of setting one.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub remove: Option<Removal>,
}

/// When a watch stops the game.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, JsonSchema)]
pub enum WatchBreak {
    /// When its value differs from the previous frame's (the default).
    #[serde(rename = "change")]
    Change,
    /// While it is neither nil nor false.
    #[serde(rename = "true")]
    Truthy,
    /// Never: only report the value.
    #[serde(rename = "never")]
    Never,
}

#[derive(Debug, Clone, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct ScriptWatchParams {
    /// A Lua expression over the script's `self`, e.g. "self.hp" or
    /// "#self.path > 3" (at most 1024 characters). Required unless `remove`
    /// is given.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub expr: Option<String>,
    /// The scripted entity: integer id (preferred) or exact unique name.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub entity: Option<EntityRef>,
    /// When to stop the game (default "change").
    #[serde(default, rename = "break", skip_serializing_if = "Option::is_none")]
    pub when: Option<WatchBreak>,
    /// Remove a watch (its id) or all of them instead of adding one.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub remove: Option<Removal>,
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

    #[test]
    fn removal_and_break_modes_use_the_engine_spelling() {
        let b: ScriptBreakParams = serde_json::from_value(json!({"remove": "all"})).unwrap();
        assert_eq!(b.remove, Some(Removal::All(All::All)));
        let b: ScriptBreakParams = serde_json::from_value(json!({"remove": 4})).unwrap();
        assert_eq!(serde_json::to_value(&b).unwrap(), json!({"remove": 4}));
        assert!(serde_json::from_value::<ScriptBreakParams>(json!({"remove": "some"})).is_err());
        let w: ScriptWatchParams = serde_json::from_value(
            json!({"expr": "self.hp", "entity": 3, "break": "true"}),
        )
        .unwrap();
        assert_eq!(w.when, Some(WatchBreak::Truthy));
        assert_eq!(
            serde_json::to_value(&w).unwrap(),
            json!({"expr": "self.hp", "entity": 3, "break": "true"})
        );
    }
}
