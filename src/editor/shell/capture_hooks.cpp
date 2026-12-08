#include "capture_hooks.hpp"

#include <algorithm>

#include "engine/core/log.hpp"
#include "../panels/console.hpp"
#include "panels.hpp"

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
        {LogLevel::info, "Scene loaded"},
        {LogLevel::info, "Shaders ready (31 pipelines)"},
        {LogLevel::warn, "Texture 'rock_albedo' has no mipmaps; sampling will alias"},
        {LogLevel::info, "Physics world created (120 Hz fixed step)"},
        {LogLevel::error, "Audio device unavailable: falling back to the null device"},
        {LogLevel::info, "Editor ready"},
    };
}

std::vector<std::string> unknown_panel_titles(std::string_view list) {
    std::vector<std::string> out;
    for (std::string& title : split_focus_list(list)) {
        if (!find_panel(title)) out.push_back(std::move(title));
    }
    return out;
}

std::string valid_panel_titles_text() {
    std::string out;
    for (const PanelInfo& p : panel_infos()) {
        if (!out.empty()) out += ", ";
        out += p.title;
    }
    return out;
}

std::string valid_state_tokens_text() {
    return "palette, palette=<query>, build, log, gizmo=translate|rotate|scale";
}

void apply_capture_hooks(const CaptureTargets& t, const CaptureHooks& hooks) {
    for (const std::string& problem : hooks.problems) {
        core::log(core::LogLevel::warn, "editor",
                  "QUAT_EDITOR_STATE: unknown token '{}' (valid: {})", problem,
                  valid_state_tokens_text());
    }
    if (hooks.gizmo) t.gizmo_op = *hooks.gizmo;
    if (hooks.palette) {
        t.palette_open = true;
        t.palette_seed_query = hooks.palette_query;
    }
    if (hooks.build_dialog) t.build_open_request = true;
    if (hooks.seed_log) {
        for (const SeedLine& line : seeded_log_lines()) {
            (void)core::log_ring().push(line.level, k_capture_log_category, line.message);
        }
        t.console.model.only_category = k_capture_log_category;
        t.console.pinned_times = true;
    }
}

void apply_capture_hooks(EditorShell& shell, const CaptureHooks& hooks) {
    apply_capture_hooks({shell.gizmo_op, shell.palette_open, shell.palette_seed_query,
                         shell.export_dialog.open_request, *shell.console},
                        hooks);
}

} // namespace engine::editor::shell
