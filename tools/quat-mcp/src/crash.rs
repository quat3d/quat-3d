//! Engine crash reports (ROADMAP A14.2, issue #329): the plain-text files the
//! engine's crash handler writes under `<project>/logs/crashes/`
//! (docs/remote-control.md, "Crash reports"), found and parsed without a
//! running engine.

use std::path::{Path, PathBuf};

use serde::Serialize;

/// The report directory of a project: `$QUAT_CRASH_DIR` when set (the
/// engine's own override), else `<project_root>/logs/crashes`.
#[must_use]
pub fn report_dir(project_root: &Path) -> PathBuf {
    match std::env::var_os("QUAT_CRASH_DIR") {
        Some(dir) if !dir.is_empty() => PathBuf::from(dir),
        _ => project_root.join("logs").join("crashes"),
    }
}

/// The report files in `dir`, newest first (`crash-<seconds>-<pid>.txt`).
///
/// # Errors
/// When the directory exists but cannot be read.
pub async fn list_reports(dir: &Path) -> std::io::Result<Vec<PathBuf>> {
    let mut out = Vec::new();
    let mut entries = match tokio::fs::read_dir(dir).await {
        Ok(entries) => entries,
        Err(e) if e.kind() == std::io::ErrorKind::NotFound => return Ok(out),
        Err(e) => return Err(e),
    };
    while let Some(entry) = entries.next_entry().await? {
        let name = entry.file_name();
        let name = name.to_string_lossy();
        if name.starts_with("crash-") && name.ends_with(".txt") {
            out.push(entry.path());
        }
    }
    // Seconds have ten digits until 2286, so name order is time order.
    out.sort();
    out.reverse();
    Ok(out)
}

/// A parsed report.
#[derive(Debug, Default, Serialize, PartialEq, Eq)]
pub struct CrashReport {
    /// Unix seconds when the engine crashed.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub time: Option<u64>,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub pid: Option<u64>,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub build: Option<String>,
    /// The POSIX signal, e.g. "SIGSEGV (11)".
    #[serde(skip_serializing_if = "Option::is_none")]
    pub signal: Option<String>,
    /// The Windows exception, e.g. "`EXCEPTION_ACCESS_VIOLATION` (0xc0000005)".
    #[serde(skip_serializing_if = "Option::is_none")]
    pub exception: Option<String>,
    /// The faulting address (hex).
    #[serde(skip_serializing_if = "Option::is_none")]
    pub address: Option<String>,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub thread: Option<u64>,
    /// Stack frames, innermost first (the handler's own frames included).
    pub stack: Vec<String>,
    /// The engine's last log lines, oldest first.
    pub log: Vec<String>,
    /// False when the report ends early (the handler itself failed).
    pub complete: bool,
}

#[derive(Clone, Copy, PartialEq, Eq)]
enum Section {
    Header,
    Stack,
    Log,
    End,
}

/// Parses a report's text. Unknown header lines are ignored, so newer
/// engines can add fields.
#[must_use]
pub fn parse_report(text: &str) -> CrashReport {
    let mut report = CrashReport::default();
    let mut section = Section::Header;
    for line in text.lines() {
        if line == "--- stack ---" {
            section = Section::Stack;
            continue;
        }
        if line.starts_with("--- log (") {
            section = Section::Log;
            continue;
        }
        if line == "--- end ---" {
            section = Section::End;
            report.complete = true;
            continue;
        }
        match section {
            Section::Header => header_line(&mut report, line),
            Section::Stack if !line.trim().is_empty() => report.stack.push(line.trim().to_owned()),
            Section::Log => report.log.push(line.to_owned()),
            Section::Stack | Section::End => {}
        }
    }
    report
}

fn header_line(report: &mut CrashReport, line: &str) {
    let Some((key, value)) = line.split_once(": ") else {
        return;
    };
    let value = value.trim();
    match key {
        "time" => report.time = value.parse().ok(),
        "pid" => report.pid = value.parse().ok(),
        "thread" => report.thread = value.parse().ok(),
        "build" => report.build = Some(value.to_owned()),
        "signal" => report.signal = Some(value.to_owned()),
        "exception" => report.exception = Some(value.to_owned()),
        "address" => report.address = Some(value.to_owned()),
        _ => {}
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    const POSIX: &str = "quat-3d crash report\ntime: 1764640000\npid: 4242\nbuild: quat3d 0.9.0 clang 19.1 release\n\
        signal: SIGSEGV (11)\naddress: 0x0\nthread: 4242\n--- stack ---\n\
        ./game(+0x1234) [0x5555]\n./game(_ZN6engine5sceneE+0x10) [0x5566]\n\
        --- log (last 2 lines) ---\n[scene] loaded level.json\n[script][error] boom\n--- end ---\n";

    #[test]
    fn parses_every_section() {
        let r = parse_report(POSIX);
        assert_eq!(r.time, Some(1_764_640_000));
        assert_eq!(r.pid, Some(4242));
        assert_eq!(r.build.as_deref(), Some("quat3d 0.9.0 clang 19.1 release"));
        assert_eq!(r.signal.as_deref(), Some("SIGSEGV (11)"));
        assert_eq!(r.exception, None);
        assert_eq!(r.address.as_deref(), Some("0x0"));
        assert_eq!(r.stack.len(), 2);
        assert_eq!(r.log, ["[scene] loaded level.json", "[script][error] boom"]);
        assert!(r.complete);
    }

    #[test]
    fn a_cut_report_is_incomplete() {
        let cut = &POSIX[..POSIX.find("--- log").unwrap()];
        let r = parse_report(cut);
        assert!(!r.complete);
        assert_eq!(r.stack.len(), 2);
        assert!(r.log.is_empty());
    }

    #[tokio::test]
    async fn lists_reports_newest_first() {
        let dir = std::env::temp_dir().join(format!("quat-mcp-crash-{}", std::process::id()));
        tokio::fs::create_dir_all(&dir).await.unwrap();
        for name in [
            "crash-1700000000-1.txt",
            "crash-1800000000-2.txt",
            "notes.txt",
        ] {
            tokio::fs::write(dir.join(name), "x").await.unwrap();
        }
        let found = list_reports(&dir).await.unwrap();
        let names: Vec<_> = found
            .iter()
            .map(|p| p.file_name().unwrap().to_string_lossy().into_owned())
            .collect();
        assert_eq!(names, ["crash-1800000000-2.txt", "crash-1700000000-1.txt"]);
        tokio::fs::remove_dir_all(&dir).await.unwrap();
        assert!(
            list_reports(&dir).await.unwrap().is_empty(),
            "a missing directory is no reports"
        );
    }
}
