//! Input of the snapshot tools (docs/remote-control.md, "Snapshots and diffs").

use schemars::JsonSchema;
use serde::{Deserialize, Serialize};

use super::EntityRef;

#[derive(Debug, Clone, Default, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct SceneSnapshotParams {
    /// A name to refer to the snapshot by in `scene_diff` (the newest
    /// snapshot with a label wins). Not "now".
    #[serde(default, skip_serializing_if = "Option::is_none")]
    #[schemars(length(max = 64))]
    pub label: Option<String>,
}

/// A snapshot to delete: its id, or "all".
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize, JsonSchema)]
#[serde(untagged)]
pub enum SnapshotDelete {
    /// A snapshot id.
    Id(u32),
    /// "all".
    All(String),
}

#[derive(Debug, Clone, Default, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct SceneSnapshotsParams {
    /// Delete this snapshot (an id) or every snapshot ("all") before listing.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub delete: Option<SnapshotDelete>,
}

/// One side of a diff: a snapshot id, a snapshot label, or "now" (the live
/// scene).
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize, JsonSchema)]
#[serde(untagged)]
pub enum SnapshotRef {
    /// A snapshot id from `scene_snapshot`.
    Id(u32),
    /// A snapshot label, or "now".
    Label(String),
}

#[derive(Debug, Clone, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct SceneDiffParams {
    /// The earlier side: a snapshot id, label, or "now".
    pub a: SnapshotRef,
    /// The later side (default "now", the live scene).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub b: Option<SnapshotRef>,
    /// Only these entities: ids (also of entities that no longer exist) or
    /// exact names of live entities.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    #[schemars(length(min = 1, max = 256))]
    pub entities: Option<Vec<EntityRef>>,
    /// Only these components (names as in `scene_components`). Name and
    /// parent changes are reported only without this filter.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    #[schemars(length(min = 1, max = 64))]
    pub components: Option<Vec<String>>,
    /// Numbers that differ by at most this much count as equal (default 0).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    #[schemars(range(min = 0.0, max = 1_000_000.0))]
    pub epsilon: Option<f64>,
    /// Detail entries reported before the reply is cut (1..5000, default
    /// 500). The counts always cover every change.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    #[schemars(range(min = 1, max = 5000))]
    pub max_changes: Option<u32>,
}

#[cfg(test)]
mod tests {
    use serde_json::json;

    use super::*;

    #[test]
    fn diff_params_round_trip() {
        let v = json!({"a": 1, "b": "after", "entities": [3, "crate"], "components": ["transform"],
                       "epsilon": 0.01, "max_changes": 50});
        let p: SceneDiffParams = serde_json::from_value(v.clone()).unwrap();
        assert_eq!(p.a, SnapshotRef::Id(1));
        assert_eq!(serde_json::to_value(&p).unwrap(), v);
        let p: SceneDiffParams = serde_json::from_value(json!({"a": "before"})).unwrap();
        assert_eq!(serde_json::to_value(&p).unwrap(), json!({"a": "before"}));
        assert!(serde_json::from_value::<SceneDiffParams>(json!({"b": 1})).is_err());
        assert!(serde_json::from_value::<SceneDiffParams>(json!({"a": 1, "since": 2})).is_err());
    }

    #[test]
    fn delete_takes_an_id_or_all() {
        let p: SceneSnapshotsParams = serde_json::from_value(json!({"delete": 4})).unwrap();
        assert_eq!(p.delete, Some(SnapshotDelete::Id(4)));
        let p: SceneSnapshotsParams = serde_json::from_value(json!({"delete": "all"})).unwrap();
        assert_eq!(p.delete, Some(SnapshotDelete::All("all".into())));
    }
}
