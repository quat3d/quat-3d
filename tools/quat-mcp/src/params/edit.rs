//! Inputs of the undo-history tools (`edit_*`, ROADMAP E1.3);
//! docs/remote-control.md has the engine methods behind them.

use schemars::JsonSchema;
use serde::{Deserialize, Serialize};

/// How many steps `edit_undo` / `edit_redo` take.
#[derive(Debug, Clone, Default, PartialEq, Eq, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct EditStepsParams {
    /// Steps to undo or redo (1-100, default 1). Takes as many as exist.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub steps: Option<u32>,
}

/// How much of the history `edit_history` lists.
#[derive(Debug, Clone, Default, PartialEq, Eq, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct EditHistoryParams {
    /// Most labels to list per direction (1-1000, default 50).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub limit: Option<u32>,
}

#[cfg(test)]
mod tests {
    use super::*;
    use serde_json::json;

    #[test]
    fn fields_are_optional_and_unknown_ones_refused() {
        let p: EditStepsParams = serde_json::from_value(json!({})).unwrap();
        assert_eq!(p, EditStepsParams::default());
        assert_eq!(serde_json::to_value(&p).unwrap(), json!({}));
        let p: EditStepsParams = serde_json::from_value(json!({"steps": 3})).unwrap();
        assert_eq!(serde_json::to_value(&p).unwrap(), json!({"steps": 3}));
        assert!(serde_json::from_value::<EditStepsParams>(json!({"step": 3})).is_err());
        assert!(serde_json::from_value::<EditHistoryParams>(json!({"limit": -1})).is_err());
    }
}
