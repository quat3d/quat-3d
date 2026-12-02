#pragma once

// The window icon from a game's PNG (ROADMAP P4: game.json "icon"). SDL
// shows it in the title bar / task bar / dock while the game runs; packaged
// macOS bundles also carry it as their .icns. Without one, the window shows
// the quat-3d icon.

#include <expected>
#include <filesystem>

#include "engine/core/error.hpp"

struct SDL_Window;

namespace quat::app {

// With a `project_root` (the game the icon belongs to), a `png` spelled inside
// it is read through core::read_confined (#385; a game.json is untrusted);
// otherwise by path.
[[nodiscard]] std::expected<void, engine::core::Error>
set_window_icon(SDL_Window* window, const std::filesystem::path& png,
                const std::filesystem::path& project_root = {});

// The quat-3d icon (#236) under a data root: the window icon when the game
// names none, the same image as the executables' and the app bundle's
// (assets/branding, generated from quat-3d.svg by scripts/gen-branding-icons.py).
[[nodiscard]] inline std::filesystem::path
default_window_icon(const std::filesystem::path& data_root) {
    return data_root / "assets" / "branding" / "png" / "quat-3d-256.png";
}

} // namespace quat::app
