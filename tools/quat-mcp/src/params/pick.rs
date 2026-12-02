//! Input of `render_pick` (docs/remote-control.md, "Viewport picking").

use schemars::JsonSchema;
use serde::{Deserialize, Serialize};

#[derive(Debug, Clone, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct RenderPickParams {
    /// Horizontal viewport position, 0 = left edge, 1 = right edge.
    pub x: f64,
    /// Vertical viewport position, 0 = top edge, 1 = bottom edge.
    pub y: f64,
}

#[cfg(test)]
mod tests {
    use serde_json::json;

    use super::*;

    #[test]
    fn pick_params_round_trip_and_refuse_extras() {
        let p: RenderPickParams = serde_json::from_value(json!({"x": 0.5, "y": 0.25})).unwrap();
        assert_eq!(serde_json::to_value(&p).unwrap(), json!({"x": 0.5, "y": 0.25}));
        assert!(
            serde_json::from_value::<RenderPickParams>(json!({"x": 0.5, "y": 0.5, "z": 1}))
                .is_err()
        );
    }
}
