//! Crash-report tool (ROADMAP A14.2, issue #329): reads the engine's crash
//! reports from disk, so it works while the engine is down. The description
//! lives in `content/tools/debug_last_crash.md`; the report format is in
//! docs/remote-control.md ("Crash reports").

use std::path::Path;
use std::time::{SystemTime, UNIX_EPOCH};

use rmcp::handler::server::wrapper::Parameters;
use rmcp::model::CallToolResult;
use rmcp::{tool, tool_router};
use serde_json::{Value, json};

use super::QuatServer;
use super::results::{invalid_input, json_result};
use crate::crash::{MAX_REPORT_BYTES, list_reports, parse_report, read_report, report_dir};
use crate::params::DebugLastCrashParams;

/// Reports listed at most.
const MAX_LISTED: usize = 20;
/// Bytes read of each listed report: its header (the list shows the time and
/// the signal, not the stack).
const LIST_READ_BYTES: u64 = 4096;

#[tool_router(router = crash_tools, vis = "pub(super)")]
impl QuatServer {
    #[doc = include_str!("../../content/tools/debug_last_crash.md")]
    #[tool]
    async fn debug_last_crash(&self, params: Parameters<DebugLastCrashParams>) -> CallToolResult {
        let p = params.0;
        let dir = report_dir(&self.assets.config.project_root);
        let reports = match list_reports(&dir).await {
            Ok(r) => r,
            Err(e) => {
                return invalid_input(format!("debug_last_crash: cannot read {}: {e}", dir.display()));
            }
        };
        if p.list == Some(true) {
            let mut rows = Vec::new();
            for path in reports.iter().take(MAX_LISTED) {
                match read_report(path, LIST_READ_BYTES).await {
                    Ok(text) => {
                        let r = parse_report(&text);
                        rows.push(json!({"file": file_name(path), "time": r.time,
                                         "signal": r.signal, "exception": r.exception}));
                    }
                    Err(e) => rows.push(json!({"file": file_name(path), "error": e.to_string()})),
                }
            }
            return json_result(&json!({"directory": dir.display().to_string(),
                                       "total": reports.len(), "reports": rows}));
        }
        let chosen = match &p.file {
            Some(name) => {
                if !valid_name(name) {
                    return invalid_input(
                        "debug_last_crash: `file` is a report name from the list, e.g. \
                         \"crash-1764640000-4242.txt\".",
                    );
                }
                match reports.iter().find(|r| file_name(r) == *name) {
                    Some(r) => r.clone(),
                    None => {
                        return invalid_input(format!(
                            "debug_last_crash: no report {name} in {}; call with list=true.",
                            dir.display()
                        ));
                    }
                }
            }
            None => match reports.first() {
                Some(r) => r.clone(),
                None => {
                    return json_result(&json!({"crashed": false,
                        "directory": dir.display().to_string(),
                        "note": "no crash reports: the engine has not crashed since reports were enabled"}));
                }
            },
        };
        let text = match read_report(&chosen, MAX_REPORT_BYTES).await {
            Ok(t) => t,
            Err(e) => return invalid_input(format!("debug_last_crash: cannot read {}: {e}", chosen.display())),
        };
        let report = parse_report(&text);
        let mut out = serde_json::to_value(&report).unwrap_or(Value::Null);
        if let Some(obj) = out.as_object_mut() {
            obj.insert("crashed".into(), Value::Bool(true));
            obj.insert("file".into(), Value::String(file_name(&chosen)));
            obj.insert("path".into(), Value::String(chosen.display().to_string()));
            obj.insert("reports".into(), json!(reports.len()));
            if let Some(age) = report.time.and_then(age_s) {
                obj.insert("age_s".into(), json!(age));
            }
        }
        json_result(&out)
    }
}

fn file_name(path: &Path) -> String {
    path.file_name()
        .map(|n| n.to_string_lossy().into_owned())
        .unwrap_or_default()
}

/// `crash-<digits>-<digits>.txt`, nothing else (no path separators).
fn valid_name(name: &str) -> bool {
    name.strip_prefix("crash-")
        .and_then(|rest| rest.strip_suffix(".txt"))
        .and_then(|mid| mid.split_once('-'))
        .is_some_and(|(a, b)| {
            !a.is_empty()
                && !b.is_empty()
                && a.bytes().all(|c| c.is_ascii_digit())
                && b.bytes().all(|c| c.is_ascii_digit())
        })
}

fn age_s(time: u64) -> Option<u64> {
    let now = SystemTime::now().duration_since(UNIX_EPOCH).ok()?.as_secs();
    now.checked_sub(time)
}

// ---- policy (annotations, icons, outputs, confirmation: super::policy) ----

use super::icons::Group::Debug;
use super::policy::{Policy, read};

/// The policy row of every tool in this group.
pub(super) const POLICIES: &[Policy] = &[read("debug_last_crash", "Last engine crash", Debug)];

#[cfg(test)]
mod tests {
    use super::valid_name;

    #[test]
    fn only_report_names_are_accepted() {
        assert!(valid_name("crash-1764640000-4242.txt"));
        for bad in ["../secret.txt", "crash-1-2.txt/..", "crash--2.txt", "crash-1-x.txt", "notes.txt"] {
            assert!(!valid_name(bad), "{bad}");
        }
    }
}
