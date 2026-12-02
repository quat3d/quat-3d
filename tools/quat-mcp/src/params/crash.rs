//! Input of the crash-report tool (docs/remote-control.md, "Crash reports").

use schemars::JsonSchema;
use serde::{Deserialize, Serialize};

#[derive(Debug, Clone, Default, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct DebugLastCrashParams {
    /// List every report (newest first, at most 20) instead of reading one.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub list: Option<bool>,
    /// Read this report (a `file` name from the list, e.g.
    /// "crash-1764640000-4242.txt") instead of the newest.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    #[schemars(length(max = 64))]
    pub file: Option<String>,
}
