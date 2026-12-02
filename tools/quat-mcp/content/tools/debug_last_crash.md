Read the engine's most recent crash report. Use it when the engine stopped answering or the connection dropped. It reads the report from disk, so it works while the engine is down, and the report says where and why the engine died.

When the engine dies of a fatal signal or an unhandled exception (a segfault, an access violation, a failed assert, an abort), its crash handler writes a report under the project's `logs/crashes/` (`QUAT_CRASH_DIR` overrides it). The report holds the signal or exception, the faulting address, the faulting thread's stack, the build, and the last 48 log lines the engine wrote.

Returns `{crashed, file, path, time, age_s, pid, build, signal?, exception?, address, thread, stack: [frames], log: [lines], complete, reports}`.

- `stack` is innermost first and begins with the crash handler's own frames. Look for the first frame in engine or game code. Frames carry function names where the binary exports them, else `module+offset`.
- `log` often names what the engine was doing: the scene being loaded, the script that ran, the last error.
- `complete: false` means the report has no end marker. The handler writes each report aside and renames it into place, so this means a damaged file, or one over 1 MiB that was read only in part.
- Bytes that are not UTF-8, such as an ANSI module name in a Windows stack, read as U+FFFD, so any report can be read.
- `crashed: false` means there are no reports.

Pass `list: true` to see every report (newest first, at most 20) with its time and signal, read from its header; a report that cannot be read shows its `error`. Pass `file` to read an older one. Reports are kept per project (the newest 10).
