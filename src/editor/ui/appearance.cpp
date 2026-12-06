#include "appearance.hpp"

#include <cstdio>

#include <SDL3/SDL_video.h>
#include <imgui.h>

#include "fonts.hpp"

namespace engine::editor::ui {

DpiScale window_dpi(SDL_Window* window) {
    if (window == nullptr) return {};
    return dpi_scale(SDL_GetWindowDisplayScale(window), SDL_GetWindowPixelDensity(window));
}

void Appearance::init(SDL_Window* window, const std::filesystem::path& project_root,
                      ThemeId theme) {
    window_ = window;
    init(window_dpi(window), project_root, theme);
}

void Appearance::init(DpiScale dpi, const std::filesystem::path& project_root, ThemeId theme) {
    font_dir_ = project_root / "assets" / "fonts";
    theme_ = theme;
    pending_theme_ = theme;
    dpi_ = dpi;
    rebuild_fonts();
    apply_theme(ui::theme(theme_), dpi_.ui);
}

bool Appearance::update() { return update(window_dpi(window_)); }

bool Appearance::update(DpiScale now) {
    if (pending_theme_ != theme_) {
        theme_ = pending_theme_;
        apply_theme(ui::theme(theme_), dpi_.ui);
    }
    if (!dpi_changed(dpi_, now)) return false;
    std::fprintf(stderr, "[editor] display scale %.2f -> %.2f (density %.2f): rebuilding fonts\n",
                 static_cast<double>(dpi_.ui), static_cast<double>(now.ui),
                 static_cast<double>(now.raster));
    dpi_ = now;
    rebuild_fonts();
    apply_theme(ui::theme(theme_), dpi_.ui);
    return true;
}

void Appearance::set_theme(ThemeId id) { pending_theme_ = id; }

void Appearance::rebuild_fonts() {
    ImGuiIO& io = ImGui::GetIO();
    (void)load_fonts(*io.Fonts, font_dir_, dpi_);
    if ((io.BackendFlags & ImGuiBackendFlags_RendererHasTextures) == 0) {
        // Without a renderer that follows ImGui 1.92's texture requests (the
        // headless editor tests) the atlas runs in legacy mode: NewFrame()
        // locks it and only finds glyphs baked before the frame. A freshly
        // cleared and re-filled atlas must then be built HERE, before
        // NewFrame(), or the first text measured — the implicit Debug window
        // in NewFrame — gets a null ImFontBaked and crashes (#320). With the
        // renderer's ImGuiTextures (E8.4c) ImGui builds the atlas lazily and
        // the renderer uploads it as requested.
        unsigned char* pixels = nullptr;
        int width = 0;
        int height = 0;
        io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    }
    // The base size every PushFont(nullptr, 0) falls back to is the body
    // font's baked size.
    ImGui::GetStyle().FontSizeBase = 0.0F;
}

} // namespace engine::editor::ui
