//! Inputs of the editor tools (`editor_*`, issue #279); docs/remote-control.md
//! has the engine methods behind them.

use schemars::JsonSchema;
use serde::{Deserialize, Serialize};

use super::EntityRef;

/// The entity to select, or `null` to clear the selection.
#[derive(Debug, Clone, PartialEq, Serialize, Deserialize, JsonSchema)]
#[serde(untagged)]
pub enum SelectTarget {
    /// Entity id or exact unique name.
    Entity(EntityRef),
    /// `null`: deselect.
    Nothing(()),
}

#[derive(Debug, Clone, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct EditorSelectParams {
    /// The entity to select (id or unique name), or null to deselect.
    /// Required: give null explicitly to clear the selection.
    pub entity: SelectTarget,
    /// Also move the editor's viewport camera to frame the entity (default
    /// false). Leave it off when the user is working in the viewport.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub frame: Option<bool>,
}

#[cfg(test)]
mod tests {
    use super::*;
    use serde_json::json;

    #[test]
    fn entity_is_required_and_may_be_null() {
        let p: EditorSelectParams = serde_json::from_value(json!({"entity": "crate"})).unwrap();
        assert_eq!(p.entity, SelectTarget::Entity(EntityRef::Name("crate".into())));
        assert_eq!(serde_json::to_value(&p).unwrap(), json!({"entity": "crate"}));
        let none: EditorSelectParams =
            serde_json::from_value(json!({"entity": null, "frame": false})).unwrap();
        assert_eq!(none.entity, SelectTarget::Nothing(()));
        assert_eq!(
            serde_json::to_value(&none).unwrap(),
            json!({"entity": null, "frame": false})
        );
        assert!(serde_json::from_value::<EditorSelectParams>(json!({})).is_err());
        assert!(serde_json::from_value::<EditorSelectParams>(json!({"entity": 3, "zoom": 1})).is_err());
    }
}
