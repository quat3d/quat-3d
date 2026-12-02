//! Input of `scene_query` (docs/remote-control.md, "scene.query"): the
//! entity query language. Predicates are a typed JSON tree; the engine
//! validates them and names the exact parameter when one is wrong, so they
//! pass through as JSON and the typed forms below describe the schema.

use schemars::JsonSchema;
use serde::{Deserialize, Serialize};
use serde_json::Value;

/// Comparison of a component field with `value`.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, JsonSchema)]
#[serde(rename_all = "lowercase")]
pub enum QueryOp {
    /// Equal (numbers with float precision; arrays and objects deeply).
    Eq,
    /// Not equal (the field must exist).
    Ne,
    /// Less than (numbers or strings).
    Lt,
    /// Less than or equal.
    Le,
    /// Greater than.
    Gt,
    /// Greater than or equal.
    Ge,
    /// Equal to one of `value` (an array).
    In,
    /// String field contains `value`; array field has an element equal to
    /// `value`; object field has the key `value`.
    Contains,
    /// The field exists and is not null (takes no `value`).
    Exists,
}

/// A leaf predicate: one field of one component.
#[derive(Debug, Clone, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct FieldPredicate {
    /// Component name, as in `scene_components` (e.g. "`point_light`").
    pub component: String,
    /// Dotted path inside the component's JSON as `scene_get` shows it:
    /// keys, array indices, or x/y/z/w (e.g. "position.y"). Omit for the
    /// whole component.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub field: Option<String>,
    /// The comparison.
    pub op: QueryOp,
    /// The operand (absent for `exists`; an array for `in`).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub value: Option<Value>,
}

/// Every operand must hold.
#[derive(Debug, Clone, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct AndPredicate {
    /// The operands.
    pub and: Vec<Predicate>,
}

/// At least one operand must hold.
#[derive(Debug, Clone, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct OrPredicate {
    /// The operands.
    pub or: Vec<Predicate>,
}

/// The operand must not hold.
#[derive(Debug, Clone, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct NotPredicate {
    /// The operand.
    pub not: Box<Predicate>,
}

/// A `where` node (at most 64 nodes, nested at most 8 deep).
#[derive(Debug, Clone, Serialize, Deserialize, JsonSchema)]
#[serde(untagged)]
pub enum Predicate {
    /// `{and: [..]}`.
    And(AndPredicate),
    /// `{or: [..]}`.
    Or(OrPredicate),
    /// `{not: {..}}`.
    Not(NotPredicate),
    /// `{component, field?, op, value?}`.
    Field(FieldPredicate),
}

/// A sphere around a world point.
#[derive(Debug, Clone, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct QueryNear {
    /// Centre, world-space [x, y, z] in metres.
    pub point: [f64; 3],
    /// Radius in metres (>= 0).
    pub radius: f64,
}

/// A world-space axis-aligned box.
#[derive(Debug, Clone, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct QueryBox {
    /// Minimum corner [x, y, z] in metres.
    pub min: [f64; 3],
    /// Maximum corner [x, y, z] in metres.
    pub max: [f64; 3],
}

/// Result order. Ties fall back to the entity id, so pages are stable.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, JsonSchema)]
#[serde(rename_all = "lowercase")]
pub enum QuerySort {
    /// Entity id (default).
    Id,
    /// Entity name.
    Name,
    /// Distance from `near.point` (needs `near`).
    Distance,
}

#[derive(Debug, Clone, Default, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct SceneQueryParams {
    /// Components every match carries.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub all: Option<Vec<String>>,
    /// Components of which a match carries at least one.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub any: Option<Vec<String>>,
    /// Components no match carries.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub none: Option<Vec<String>>,
    /// Exact entity name.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub name: Option<String>,
    /// Name substring (case-sensitive).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub name_contains: Option<String>,
    /// Field predicates; every one must hold.
    #[serde(default, rename = "where", skip_serializing_if = "Option::is_none")]
    #[schemars(with = "Option<Vec<Predicate>>")]
    pub where_: Option<Vec<Value>>,
    /// Only entities whose world position lies in this sphere.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub near: Option<QueryNear>,
    /// Only entities whose world position lies in this box.
    #[serde(default, rename = "box", skip_serializing_if = "Option::is_none")]
    pub box_: Option<QueryBox>,
    /// Result order (default "id").
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub sort: Option<QuerySort>,
    /// Where the page starts: the previous reply's `next_cursor`, unchanged
    /// (with the same sort). Pages never skip or repeat an entity, even when
    /// the scene changes between them. Not together with `offset`.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    #[schemars(length(max = 400))]
    pub cursor: Option<String>,
    /// Matches to skip (positional paging: an entity added or removed between
    /// pages shifts the rest). Prefer `cursor`.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub offset: Option<u32>,
    /// Page size, 1..1000 (default 100).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub limit: Option<u32>,
    /// Values to return per match: a component ("health") or a path in one
    /// ("transform.position.y"); at most 32.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub fields: Option<Vec<String>>,
    /// Also list each match's component names.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub components: Option<bool>,
}

#[cfg(test)]
mod tests {
    use serde_json::json;

    use super::*;

    #[test]
    fn serializes_reserved_words_and_passes_predicates_through() {
        let p: SceneQueryParams = serde_json::from_value(json!({
            "all": ["unit"],
            "where": [{"or": [{"component": "health", "field": "hp", "op": "lt", "value": 10}]}],
            "box": {"min": [0, 0, 0], "max": [1, 1, 1]},
            "sort": "name"
        }))
        .unwrap();
        let v = serde_json::to_value(&p).unwrap();
        assert_eq!(v["where"][0]["or"][0]["op"], "lt");
        assert_eq!(v["box"]["max"], json!([1.0, 1.0, 1.0]));
        assert_eq!(v["sort"], "name");
        assert!(v.get("near").is_none());
    }

    #[test]
    fn schema_describes_the_predicate_tree() {
        let schema = serde_json::to_string(&schemars::schema_for!(SceneQueryParams)).unwrap();
        for word in ["\"and\"", "\"or\"", "\"not\"", "\"contains\"", "\"exists\""] {
            assert!(schema.contains(word), "{word} missing from {schema}");
        }
    }

    #[test]
    fn predicates_parse_as_a_typed_tree() {
        let p: Predicate = serde_json::from_value(json!({"not": {"and": [
            {"component": "a", "op": "exists"},
            {"component": "b", "field": "x", "op": "in", "value": [1, 2]}
        ]}}))
        .unwrap();
        let Predicate::Not(n) = p else {
            panic!("not expected")
        };
        assert!(matches!(*n.not, Predicate::And(ref a) if a.and.len() == 2));
        assert!(
            serde_json::from_value::<Predicate>(json!({"component": "a", "op": "between"}))
                .is_err()
        );
    }
}
