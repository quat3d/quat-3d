#pragma once

// Startup hooks for headless editor captures (ROADMAP E8, #312): the CI
// screenshot rows put the editor into a named state without any input.
//
//   QUAT_EDITOR_FOCUS=<panel>[,<panel>...]   brings each docked panel to the
//                                            front of its tab group (several
//                                            groups at once: "Renderer,Console")
//   QUAT_EDITOR_STATE=<token>[,<token>...]   any of
//       palette            the command palette open (empty query: the commands)
//       palette=<query>    ... with <query> typed into its search box
//       build              the Build & Export dialog open
//       gizmo=rotate|scale|translate   the viewport gizmo mode
//       log                seeded Console lines (info, warning, error), and the
//                          Console lists only those, with pinned times, so the
//                          capture does not show the live engine log
//
// Parsing is pure (no ImGui) so a test can run it; apply_capture_hooks only
// sets EditorShell state the editor's own commands also set.

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "editor_shell.hpp"
#include "engine/core/log.hpp"

namespace engine::editor::shell {

struct CaptureHooks {
    std::optional<GizmoOp>   gizmo;
    bool                     palette = false;
    std::string              palette_query;
    bool                     build_dialog = false;
    bool                     seed_log = false;
    std::vector<std::string> problems;     // unknown tokens, for a warning
};

// Splits a comma-separated panel list (blank entries dropped, entries trimmed).
[[nodiscard]] std::vector<std::string> split_focus_list(std::string_view list);

// Parses QUAT_EDITOR_STATE. Unknown tokens are reported in `problems`, never
// fatal: a typo in a row must not turn a capture into a crash.
[[nodiscard]] CaptureHooks parse_capture_state(std::string_view spec);

// The lines `log` seeds: (level, message), fixed text.
struct SeedLine {
    core::LogLevel level;
    std::string_view message;
};
[[nodiscard]] std::vector<SeedLine> seeded_log_lines();
inline constexpr const char* k_capture_log_category = "capture";

// Titles in a QUAT_EDITOR_FOCUS list that name no panel (find_panel).
[[nodiscard]] std::vector<std::string> unknown_panel_titles(std::string_view list);
// "Hierarchy, Inspector, ..." and the state tokens: what a warning offers.
[[nodiscard]] std::string valid_panel_titles_text();
[[nodiscard]] std::string valid_state_tokens_text();

// The shell state the hooks set, as plain references (so a test needs no
// ImGui context). Seeding pushes into the process-wide log ring: the seeded
// error is visible to the ring's error counters and remote log queries for
// the run, which only a `log` capture (CI) ever does.
struct CaptureTargets {
    GizmoOp&              gizmo_op;
    bool&                 palette_open;
    std::string&          palette_seed_query;
    bool&                 build_open_request;
    panels::ConsoleState& console;
};
void apply_capture_hooks(const CaptureTargets& targets, const CaptureHooks& hooks);

// Applies the hooks to a shell (state only: the palette, dialog and Console
// draw on the next frames). Seeding pushes into the process-wide log ring.
void apply_capture_hooks(EditorShell& shell, const CaptureHooks& hooks);

} // namespace engine::editor::shell
