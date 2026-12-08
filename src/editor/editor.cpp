#include "engine/editor/editor.hpp"

#include <cstddef>
#include <filesystem>
#include <span>
#include <string>
#include <utility>

#include <SDL3/SDL.h>
#include <imgui.h>

#include <ImGuizmo.h> // must follow imgui.h

#include "behavior_panel.hpp"
#include "mouse_look.hpp"
#include "engine/core/utf8_path.hpp"
#include "shell/capture_hooks.hpp"
#include "shell/editor_shell.hpp"
#include "vendor/imgui_impl_sdl3.h"

namespace engine::editor {

namespace {

[[nodiscard]] std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{std::move(what)});
}

} // namespace

std::expected<EditorLayer, core::Error> EditorLayer::create(SDL_Window* window,
                                                            const std::string& project_root,
                                                            const std::string& data_root) {
    if (window == nullptr) {
        return fail("editor: null window");
    }
    if (ImGui::GetCurrentContext() != nullptr) {
        return fail("editor: an ImGui context already exists");
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr; // the shell points it at the project's layout file
    io.BackendRendererName = "quat3d (descriptor buffer)";

    if (!ImGui_ImplSDL3_InitForOther(window)) {
        ImGui::DestroyContext();
        return fail("editor: ImGui_ImplSDL3_Init failed");
    }

    EditorLayer out;
    out.initialized_ = true;
    out.look_filter_ = std::make_unique<LookInputFilter>();
    // Fonts, theme, commands, layout persistence (ROADMAP E8).
    out.shell_ = std::make_unique<shell::EditorShell>(window, core::path_from_utf8(project_root),
                                                      core::path_from_utf8(data_root));
    return out;
}

EditorLayer::EditorLayer() = default;

EditorLayer::~EditorLayer() {
    destroy();
}

EditorLayer::EditorLayer(EditorLayer&& other) noexcept {
    *this = std::move(other);
}

EditorLayer& EditorLayer::operator=(EditorLayer&& other) noexcept {
    if (this != &other) {
        destroy();
        initialized_ = std::exchange(other.initialized_, false);
        mouse_look_saved_flags_ = other.mouse_look_saved_flags_;
        look_filter_ = std::move(other.look_filter_);
        frame_open_ = std::exchange(other.frame_open_, false);
        shell_ = std::move(other.shell_);
    }
    return *this;
}

void EditorLayer::destroy() noexcept {
    if (initialized_) {
        // Save the layout + editor preferences while the shell (which the
        // ini handler writes from) is alive; DestroyContext must not save
        // again. The shell's node-editor context needs ImGui alive.
        ImGuiIO& io = ImGui::GetIO();
        if (io.IniFilename != nullptr) ImGui::SaveIniSettingsToDisk(io.IniFilename);
        io.IniFilename = nullptr;
        shell_.reset();
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext();
        initialized_ = false;
    }
}

void EditorLayer::process_event(const SDL_Event& event) {
    if (initialized_ && look_filter_->reaches_ui(event)) ImGui_ImplSDL3_ProcessEvent(&event);
}

bool EditorLayer::mouse_look() const {
    return look_filter_ != nullptr && look_filter_->active();
}

void EditorLayer::set_mouse_look(bool active, float x, float y) {
    if (!initialized_ || active == look_filter_->active()) return;
    ImGuiIO& io = ImGui::GetIO();
    if (active) {
        look_filter_->begin();
        mouse_look_saved_flags_ = begin_mouse_look(io);
    } else {
        // Keys still held (flying with W / E) must not reach the UI as fresh
        // presses through their autorepeat.
        int count = 0;
        const bool* keys = SDL_GetKeyboardState(&count);
        look_filter_->end(keys == nullptr ? std::span<const bool>{}
                                          : std::span<const bool>(keys, static_cast<std::size_t>(count)));
        end_mouse_look(io, mouse_look_saved_flags_, x, y);
    }
}

void EditorLayer::set_theme(std::string_view name) {
    if (shell_ == nullptr) return;
    shell_->force_theme(name == "light" ? ui::ThemeId::light : ui::ThemeId::dark);
}

bool EditorLayer::wants_mouse() const {
    return initialized_ && ImGui::GetIO().WantCaptureMouse;
}

bool EditorLayer::wants_keyboard() const {
    return initialized_ && ImGui::GetIO().WantCaptureKeyboard;
}

bool EditorLayer::wants_text_input() const {
    return initialized_ && ImGui::GetIO().WantTextInput;
}

std::uint32_t EditorLayer::viewport_width() const {
    return shell_ != nullptr ? shell_->viewport_width : 0;
}
std::uint32_t EditorLayer::viewport_height() const {
    return shell_ != nullptr ? shell_->viewport_height : 0;
}
bool EditorLayer::viewport_hovered() const {
    return shell_ != nullptr && shell_->viewport_hovered;
}
std::array<float, 4> EditorLayer::viewport_rect() const {
    if (shell_ == nullptr) return {};
    return {shell_->viewport_rect[0], shell_->viewport_rect[1], shell_->viewport_rect[2],
            shell_->viewport_rect[3]};
}
entt::entity EditorLayer::selected() const {
    return shell_ != nullptr ? shell_->selected : entt::null;
}
void EditorLayer::set_selected(entt::entity entity) {
    if (shell_ != nullptr) shell_->selected = entity;
}
void EditorLayer::focus_panel(std::string title) {
    if (shell_ != nullptr) shell_->focus_panel(std::move(title));
}
void EditorLayer::select_asset(std::string path, bool show_references) {
    if (shell_ != nullptr) shell_->select_asset(std::move(path), show_references);
}
void EditorLayer::notify(NoticeKind kind, std::string text) {
    if (shell_ != nullptr) shell_->notify(kind, std::move(text));
}
void EditorLayer::use_saved_layout(bool use) {
    if (shell_ != nullptr) shell_->set_use_saved_layout(use);
}

void EditorLayer::set_capture_state(std::string_view spec) {
    if (shell_ == nullptr) return;
    shell::apply_capture_hooks(*shell_, shell::parse_capture_state(spec));
}

void EditorLayer::set_capture_mode(const std::string& asset_root) {
    if (shell_ != nullptr) shell_->set_capture_mode({true, asset_root});
}

void EditorLayer::begin_frame() {
    if (!initialized_) return;
    // Theme and display-scale changes apply before the frame starts.
    // (a display-scale change rebuilds the fonts here; the renderer follows
    // ImGui's texture requests, so there is nothing to tell it)
    (void)shell_->before_new_frame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    ImGuizmo::BeginFrame();
    frame_open_ = true;
}

void EditorLayer::abandon_frame() {
    if (!initialized_ || !frame_open_) return;
    ImGui::EndFrame();
    frame_open_ = false;
}

void EditorLayer::build_ui(const EditorContext& ctx) {
    if (!initialized_) return;
    shell_->draw(ctx);
}

const ImDrawData* EditorLayer::end_frame() {
    if (!initialized_) return nullptr;
    frame_open_ = false;
    ImGui::Render();
    return ImGui::GetDrawData();
}

} // namespace engine::editor
