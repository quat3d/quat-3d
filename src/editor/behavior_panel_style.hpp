#pragma once

// Colours shared by the Behaviour panel's sources (behavior_panel.cpp,
// behavior_canvas.cpp). Private editor header. Status colours come from the
// active theme's tokens, so the panel follows the dark / light theme.

#include <imgui.h>

#include "ui/theme.hpp"

namespace engine::editor {

[[nodiscard]] inline ImVec4 running_color() { return ui::to_imvec4(ui::tokens().success); } // running nodes / links
[[nodiscard]] inline ImVec4 error_color() { return ui::to_imvec4(ui::tokens().error); }     // validation issues
[[nodiscard]] inline ImVec4 neutral_link_color() {                                          // idle links
    return ui::to_imvec4(ui::tokens().text_secondary);
}

} // namespace engine::editor
