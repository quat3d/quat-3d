//! Inputs of `view_record` (docs/remote-control.md "view.record").

use std::time::Duration;

use schemars::JsonSchema;
use serde::{Deserialize, Serialize};

/// The image format of the recorded frames.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, JsonSchema)]
#[serde(rename_all = "lowercase")]
pub enum RecordFormat {
    /// 8-bit RGB PNG (default).
    Png,
    /// Binary PPM: larger, written faster, what `QUAT_SCREENSHOT` writes.
    Ppm,
}

#[derive(Debug, Clone, PartialEq, Serialize, Deserialize, JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct ViewRecordParams {
    /// How many frames to write, 1..3600.
    #[schemars(range(min = 1, max = 3600))]
    pub count: u32,
    /// Capture every nth rendered frame (default 1: every frame), 1..600.
    /// `count` x `stride` may span at most 216000 rendered frames.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    #[schemars(range(min = 1, max = 600))]
    pub stride: Option<u32>,
    /// Folder the images go to, relative to the project root (created if
    /// missing; no absolute path, no `..`).
    pub directory: String,
    /// File-name start (default "frame_"): letters, digits, `_`, `-` and `.`,
    /// not starting with `.`. Files are `<prefix>00000.<format>`, numbered from 0.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub prefix: Option<String>,
    /// Image format (default "png").
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub format: Option<RecordFormat>,
}

/// The slowest frame rate the call's wait allows for before it gives up
/// waiting (the engine still finishes the recording).
const SLOWEST_FPS: u32 = 10;

impl ViewRecordParams {
    /// How long to wait for the engine's reply: it comes after the last frame
    /// is written, which is `count` x `stride` rendered frames away, so a
    /// fixed timeout would cut off a long recording. `base` is the configured
    /// long timeout, the least this returns.
    #[must_use]
    pub fn reply_timeout(&self, base: Duration) -> Duration {
        let frames = u64::from(self.count) * u64::from(self.stride.unwrap_or(1).max(1));
        base.max(Duration::from_millis(1000 * frames / u64::from(SLOWEST_FPS)))
    }
}

#[cfg(test)]
mod tests {
    use serde_json::json;

    use super::*;

    #[test]
    fn maps_to_the_engine_fields_and_omits_defaults() {
        let p: ViewRecordParams =
            serde_json::from_value(json!({"count": 30, "directory": "captures/run1"})).unwrap();
        assert_eq!(
            serde_json::to_value(&p).unwrap(),
            json!({"count": 30, "directory": "captures/run1"})
        );
        let p: ViewRecordParams = serde_json::from_value(json!({
            "count": 90, "stride": 2, "directory": "out", "prefix": "clip_", "format": "ppm"
        }))
        .unwrap();
        assert_eq!(p.format, Some(RecordFormat::Ppm));
        assert_eq!(
            serde_json::to_value(&p).unwrap(),
            json!({"count": 90, "stride": 2, "directory": "out", "prefix": "clip_", "format": "ppm"})
        );
    }

    #[test]
    fn refuses_what_the_engine_would_not_understand() {
        for bad in [
            json!({"directory": "out"}),
            json!({"count": 5}),
            json!({"count": -1, "directory": "out"}),
            json!({"count": 5, "directory": "out", "format": "gif"}),
            json!({"count": 5, "directory": "out", "fps": 30}),
        ] {
            assert!(serde_json::from_value::<ViewRecordParams>(bad.clone()).is_err(), "{bad}");
        }
    }

    #[test]
    fn the_wait_covers_the_frames_the_recording_spans() {
        let base = Duration::from_secs(60);
        let short = ViewRecordParams {
            count: 30,
            stride: None,
            directory: "out".into(),
            prefix: None,
            format: None,
        };
        assert_eq!(short.reply_timeout(base), base, "a short recording keeps the base timeout");
        let long = ViewRecordParams { count: 3600, stride: Some(2), ..short };
        // 7200 rendered frames at no less than 10 fps.
        assert_eq!(long.reply_timeout(base), Duration::from_secs(720));
    }
}
