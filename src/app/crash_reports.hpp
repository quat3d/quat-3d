#pragma once

// Crash reports for the editor and the player (ROADMAP A14.2, issue #329):
// installs engine::core's crash handler with reports under the project's
// logs/crashes/ (QUAT_CRASH_DIR overrides it; QUAT_NO_CRASH_HANDLER=1 leaves
// the default handling to a debugger). quat-mcp's debug_last_crash reads
// them. Call on the main thread before anything can crash.

namespace quat::app {

void install_crash_reports();

} // namespace quat::app
