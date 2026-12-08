#include "capture_hooks.hpp"

#include <cstdio>

#include "engine/core/log.hpp"
#include "../panels/console.hpp"

namespace engine::editor::shell {

namespace {

std::string_view trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.remove_suffix(1);
    return s;
}

} // namespace

std::vector<std::string> split_focus_list(std::string_view list) {
    std::vector<std::string> out;
    while (!list.empty()) {
        const std::size_t comma = list.find(',');
        const std::string_view item = trim(list.substr(0, comma));
        if (!item.empty()) out.emplace_back(item);
        if (comma == std::string_view::npos) break;
        list.remove_prefix(comma + 1);
    }
    return out;
}

CaptureHooks parse_capture_state(std::string_view spec) {
    CaptureHooks hooks;
    for (const std::string& token : split_focus_list(spec)) {
        const std::size_t eq = token.find('=');
        const std::string_view key = std::string_view(token).substr(0, eq);
        const std::string_view value =
            eq == std::string::npos ? std::string_view() : std::string_view(token).substr(eq + 1);
        if (key == "palette") {
            hooks.palette = true;
            hooks.palette_query = std::string(value);
        } else if (key == "build" && eq == std::string::npos) {
            hooks.build_dialog = true;
        } else if (key == "log" && eq == std::string::npos) {
            hooks.seed_log = true;
        } else if (key == "gizmo" && value == "rotate") {
            hooks.gizmo = GizmoOp::rotate;
        } else if (key == "gizmo" && value == "scale") {
            hooks.gizmo = GizmoOp::scale;
        } else if (key == "gizmo" && value == "translate") {
            hooks.gizmo = GizmoOp::translate;
        } else {
            hooks.problems.push_back(token);
        }
    }
    return hooks;
}

std::vector<SeedLine> seeded_log_lines() {
    using core::LogLevel;
    return {
        {LogLevel::info, "Scene loaded: 9 entities, 2 materials"},
        {LogLevel::info, "Shaders ready (31 pipelines)"},
        {LogLevel::warn, "Texture 'rock_albedo' has no mipmaps; sampling will alias"},
        {LogLevel::info, "Physics world created (120 Hz fixed step)"},
        {LogLevel::error, "Audio device unavailable: falling back to the null device"},
        {LogLevel::info, "Editor ready"},
    };
}

void apply_capture_hooks(EditorShell& shell, const CaptureHooks& hooks) {
    for (const std::string& problem : hooks.problems) {
        std::fprintf(stderr, "[warn] QUAT_EDITOR_STATE: unknown token '%s'\n", problem.c_str());
    }
    if (hooks.gizmo) shell.gizmo_op = *hooks.gizmo;
    if (hooks.palette) {
        shell.palette_open = true;
        shell.palette_seed_query = hooks.palette_query;
    }
    if (hooks.build_dialog) shell.export_dialog.open_request = true;
    if (hooks.seed_log) {
        for (const SeedLine& line : seeded_log_lines()) {
            (void)core::log_ring().push(line.level, k_capture_log_category, line.message);
        }
        shell.console->model.only_category = k_capture_log_category;
        shell.console->pinned_times = true;
    }
}

} // namespace engine::editor::shell
