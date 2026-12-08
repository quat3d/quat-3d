#pragma once

// EditorShell — the editor's frame (ROADMAP E8.2): main menu, toolbar,
// status bar, dockspace + default layout, the panels, the command palette,
// dialogs and toasts. EditorLayer (the public facade in
// engine/editor/editor.hpp) owns one and forwards to it; everything the UI
// remembers between frames lives here (never in the ECS).
//
// Files: editor_shell.cpp (state, frame order, commands), menu.cpp,
// toolbar.cpp, status_bar.cpp, command_palette.cpp, dialogs.cpp, layout.cpp
// (dock layout + persisted preferences), viewport.cpp (scene image, overlay
// toolbar, gizmo, picking). Panels live in src/editor/panels/ and the
// existing panel sources.

#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include <entt/entity/entity.hpp>
#include <imgui.h>

#include "asset_banner.hpp"
#include "capture_mode.hpp"
#include "../asset_browser.hpp"
#include "../asset_import_panel.hpp"
#include "../panels/inspector_parts.hpp"
#include "../scene_hierarchy.hpp"
#include "../spline_gizmo.hpp"
#include "../ui/appearance.hpp"
#include "commands.hpp"
#include "engine/scene/edit_history.hpp"
#include "export_dialog.hpp"
#include "engine/editor/editor.hpp"
#include "panels.hpp"
#include "prefs.hpp"

struct SDL_Window;

namespace engine::editor {

class BehaviorPanel;

namespace panels {
struct ConsoleState;
struct ProfilerState;
} // namespace panels

namespace shell {

enum class GizmoOp : std::uint8_t { translate, rotate, scale };
enum class GizmoSpace : std::uint8_t { world, local };

struct SnapSettings {
    bool  enabled = false;
    float translate = 0.5F;   // metres
    float rotate_deg = 15.0F; // degrees
    float scale = 0.1F;       // scale units
};

// File > Open / Save As fields (reset when a dialog opens).
struct DialogState {
    std::string              path;   // Save As / Open path field
    std::string              filter; // Open: file filter
    std::vector<std::string> files;  // Open: scene files found under the project
};

// Command palette input (reset when it opens).
struct PaletteState {
    std::string query;
    int         cursor = 0;
    bool        focus_input = false;
};

// Simulation state shown in the toolbar / status bar.
enum class SimState : std::uint8_t { editing, playing, paused };

class EditorShell {
public:
    // `project_root`: the project being edited (scene files, assets,
    // .quat/editor.ini). `data_root`: the engine's data (editor fonts).
    EditorShell(SDL_Window* window, std::filesystem::path project_root,
                const std::filesystem::path& data_root);
    ~EditorShell();
    EditorShell(const EditorShell&) = delete;
    EditorShell& operator=(const EditorShell&) = delete;

    // Before ImGui::NewFrame: theme / DPI changes. True when the font atlas
    // was rebuilt.
    [[nodiscard]] bool before_new_frame();
    void draw(const EditorContext& ctx);

    // ---- State read by EditorLayer / the frame loop ------------------------
    entt::entity  selected = entt::null;
    std::uint32_t viewport_width = 0;
    std::uint32_t viewport_height = 0;
    bool          viewport_hovered = false;
    float         viewport_rect[4]{0.0F, 0.0F, 0.0F, 0.0F}; // screen min x/y, max x/y

    ui::Appearance& appearance() { return appearance_; }
    // A theme chosen at startup (QUAT_EDITOR_THEME): wins over the saved one
    // and is not written back to the ini.
    void force_theme(ui::ThemeId theme);
    // A theme the user picks in the editor (menu, palette, Preferences):
    // shown and saved.
    void choose_theme(ui::ThemeId theme);
    // One title, or several separated by commas (one per dock group).
    void focus_panel(const std::string& titles);
    void select_asset(std::string path, bool show_references) {
        assets.ops.selected = std::move(path);
        assets.ops.show_references = show_references;
        assets.dir = std::filesystem::path(assets.ops.selected).parent_path(); // show its folder
    }
    void notify(NoticeKind kind, std::string text);
    // Loads the saved layout (QUAT_EDITOR_LAYOUT=default ignores and does not
    // write it).
    void set_use_saved_layout(bool use) { use_saved_layout_ = use; }
    // Deterministic captures (capture_mode.hpp).
    void set_capture_mode(CaptureMode mode) { capture = std::move(mode); }

    // ---- State shared with the shell's own files ----------------------------
    // (public so menu.cpp / toolbar.cpp / ... stay free functions over it)
    CommandRegistry          commands;
    AssetBanner              asset_banner; // #667: missing manifest assets
    const EditorContext*     ctx = nullptr; // valid during draw()
    std::filesystem::path    project_root;
    CaptureMode              capture;       // pinned timing text and Assets listing
    std::array<bool, k_panel_count> panel_open{};
    GizmoOp                  gizmo_op = GizmoOp::translate;
    GizmoSpace               gizmo_space = GizmoSpace::world;
    SnapSettings             snap;
    bool                     show_viewport_stats = true;
    bool                     palette_open = false;
    std::string              palette_seed_query; // typed in when the palette next opens (captures)
    bool                     shortcuts_open = false;
    bool                     about_open = false;
    bool                     preferences_open = false;
    bool                     open_dialog = false;    // File > Open (modal)
    bool                     save_as_dialog = false; // File > Save As (modal)
    bool                     reset_layout = false;   // rebuild the default layout next frame
    std::string              scene_path = "scenes/editor.json"; // project-relative
    std::vector<std::string> recent_scenes;          // newest first
    bool                     rename_pending = false; // F2: the hierarchy starts renaming
    AnimationPreviewState    anim_state;
    SplineGizmoState         spline_gizmo;  // G18.3 spline handles + draw mode
    // E1: the history behind Edit > Undo / Redo. The application's, shared with
    // the remote endpoint, when the context has one (bound in draw()); else the
    // shell's own.
    scene::EditHistory*                   history = &own_history_;
    HierarchyState                        hierarchy;
    AssetBrowserState                     assets;
    AssetImportState                      asset_import; // the Inspector's Import section (E2.5)
    AssetBrowserOps                       asset_ops_now; // this frame's asset operations
    std::unique_ptr<BehaviorPanel>        behavior_panel;
    std::unique_ptr<panels::ConsoleState> console;
    std::unique_ptr<panels::ProfilerState> profiler; // R4: freeze, filters, snapshot
    panels::InspectorState                inspector; // Add Component search, copied values
    DialogState                           dialog;
    ExportDialogState                     export_dialog; // File > Build & Export (P4/E7)
    PaletteState                          palette;
    std::string ini_path; // <project>/.quat/editor.ini; ImGui keeps a pointer to it

    // The persisted preferences (layout.cpp reads / writes them through
    // parse_pref_line / write_prefs).
    [[nodiscard]] EditorPrefs prefs() const;
    void apply_prefs(const EditorPrefs& p);

    [[nodiscard]] SimState sim_state() const;
    [[nodiscard]] bool     has_scene() const { return ctx != nullptr && ctx->scene != nullptr; }
    [[nodiscard]] bool     has_selection() const;
    [[nodiscard]] std::string resolve_scene_path(const std::string& relative) const;
    // By value: callers pass elements of recent_scenes, which these reorder.
    void open_scene(std::string relative);
    void save_scene_as(std::string relative);
    void show_panel(Panel p); // opens (if closable) and focuses
    // The command's shortcut as shown in hints ("Ctrl+S"; "" when it has none).
    [[nodiscard]] std::string shortcut_text(std::string_view command_id) const;

private:
    void register_commands();
    void register_create_commands();
    void dispatch_shortcuts();
    void draw_dockspace();
    void draw_panels();
    void report_selection();
    void refresh_edit_commands();
    void run_undo(bool redo);

    ui::Appearance appearance_;
    std::vector<std::string> pending_focus_; // panel titles to bring forward
    int            focus_frames_ = 0;
    bool           layout_checked_ = false;
    bool           settings_installed_ = false;
    int            layout_focus_frames_ = 0;
    bool           use_saved_layout_ = true;
    ThemePreference theme_pref_;
    float          last_dt_ = 0.0F;
    SimState       last_sim_state_ = SimState::editing; // to tell Play / Stop swaps from loads
    scene::EditHistory own_history_; // used when the context brings none
    // Selection last reported to the scene change log (A11.2).
    entt::entity   reported_selected_ = entt::null;
};

// ---- Shell parts (one file each) -------------------------------------------
void draw_main_menu(EditorShell& shell);
void draw_main_toolbar(EditorShell& shell);
void draw_status_bar(EditorShell& shell);
void draw_command_palette(EditorShell& shell);
// open / save as / shortcuts / about / preferences / build & export
void draw_dialogs(EditorShell& shell);
void draw_viewport(EditorShell& shell);
// The viewport's bottom-centre note while the window holds the mouse (inside
// the viewport window; `min`/`max` are the image's screen corners).
void draw_mouse_capture_hint(const ImVec2& min, const ImVec2& max);
void draw_stats_panel(EditorShell& shell);
// Docks every panel into the default arrangement under `dockspace_id`.
void build_default_layout(unsigned int dockspace_id);
// Registers the "QuatEditor" ini section (theme, panels, snapping, recent
// scenes) and points ImGui's ini file at <project>/.quat/editor.ini.
void install_settings(EditorShell& shell, bool use_saved_layout);

} // namespace shell
} // namespace engine::editor
