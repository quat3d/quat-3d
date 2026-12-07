// Duplicate-ID sweep over the real panels (ROADMAP E8.3): the Hierarchy (a
// small tree), the Inspector on an entity carrying many components, the
// Console, the Assets browser and the Physics panel draw side by side in a renderer-less ImGui
// context while the mouse visits every point of a grid. ImGui reports an ID
// submitted twice when it is hovered (ConfigDebugHighlightIdConflicts), and
// its recoverable errors (unbalanced Push/Pop, Begin/End) are counted.

#ifdef ENGINE_EDITOR

#include <filesystem>
#include <string>
#include <utility>
#include <vector>

#include <entt/entity/registry.hpp>
#include <gtest/gtest.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <nlohmann/json.hpp>

#include "editor/animation_preview.hpp"
#include "editor/asset_browser.hpp"
#include "editor/asset_import_panel.hpp"
#include "editor/behavior_panel.hpp"
#include "editor/inspector.hpp"
#include "editor/panels/console.hpp"
#include "editor/panels/inspector_parts.hpp"
#include "editor/physics_debug.hpp"
#include "editor/scene_hierarchy.hpp"
#include "editor/ui/fonts.hpp"
#include "editor/ui/theme.hpp"
#include "editor/ui/toasts.hpp"
#include "engine/core/log.hpp"
#include "engine/scene/component_json.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/debug_lines.hpp"
#include "engine/scene/scene.hpp"
#include "asset_db/asset_db_support.hpp"
#include "engine/asset_db/asset_database.hpp"
#include "engine/core/command_stack.hpp"
#include "engine/core/utf8_path.hpp"
#include "support/expect_ok.hpp"
#include "support/temp_project.hpp"

namespace {

namespace ed = engine::editor;
namespace ui = engine::editor::ui;
namespace s = engine::scene;
using nlohmann::json;

constexpr float k_panel_w = 400.0F;
constexpr float k_panel_h = 1100.0F;

int         g_errors = 0;
std::string g_last_error;

struct Panels {
    s::Scene                   scene;
    entt::entity               selected = entt::null;
    ed::HierarchyState         hierarchy;
    ed::panels::InspectorState inspector;
    ed::panels::ConsoleState   console;
    ed::AssetBrowserState      assets;
    ed::AssetBrowserOps        asset_ops; // the Assets panel's operations (disabled unless a test sets them)
    std::string                instantiate;
    std::string                root = QUAT_PROJECT_ROOT;
    ed::AnimationPreviewState  animation;
    // The Physics panel: overlay toggles, a baked navmesh and a failed bake.
    s::DebugOverlays           overlays;
    bool                       navmesh_request = false;
    std::vector<std::pair<glm::vec3, glm::vec3>> nav_edges{{glm::vec3(0.0F), glm::vec3(1.0F)}};
    std::string                nav_status = "bake failed: no geometry";
    ed::BehaviorPanel          behaviour; // creates the node-editor context: needs the ImGui context
};

constexpr int k_columns = 7;

void place(int column) {
    ImGui::SetNextWindowPos(ImVec2(k_panel_w * static_cast<float>(column), 0.0F));
    ImGui::SetNextWindowSize(ImVec2(k_panel_w, k_panel_h));
}

void draw(Panels& p) {
    place(0);
    ed::draw_scene_hierarchy(p.scene, p.selected, p.hierarchy, glm::vec3(0.0F), "Hierarchy",
                             nullptr);
    place(1);
    ed::draw_inspector(p.scene, p.selected, p.inspector);
    place(2);
    ed::panels::draw_console(p.console, "Console", nullptr);
    place(3);
    ed::draw_asset_browser(p.root, p.instantiate, p.assets, "Assets", nullptr, p.asset_ops);
    place(4);
    ed::draw_physics_debug(&p.overlays, &p.navmesh_request, &p.nav_edges, &p.nav_status);
    place(5);
    ed::draw_animation_preview(p.scene, p.selected, p.animation, &p.overlays);
    place(6);
    p.behaviour.draw(p.scene, p.selected);
}

class EditorPanelSweep : public ::testing::Test {
protected:
    void SetUp() override {
        ctx_ = ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.DisplaySize = ImVec2(k_panel_w * static_cast<float>(k_columns), k_panel_h);
        io.DeltaTime = 1.0F / 60.0F;
        io.ConfigDebugHighlightIdConflicts = true;
        io.ConfigErrorRecoveryEnableAssert = false;
        io.ConfigErrorRecoveryEnableDebugLog = false;
        io.ConfigErrorRecoveryEnableTooltip = false;
        ctx_->ErrorCallback = [](ImGuiContext*, void*, const char* msg) {
            ++g_errors;
            g_last_error = msg != nullptr ? msg : "";
        };
        g_errors = 0;
        g_last_error.clear();
        ui::toasts().clear();
        (void)ui::load_fonts(*io.Fonts, std::filesystem::path(QUAT_PROJECT_ROOT) / "assets/fonts",
                             ui::DpiScale{1.0F, 1.0F});
        unsigned char* pixels = nullptr;
        int w = 0;
        int h = 0;
        io.Fonts->GetTexDataAsRGBA32(&pixels, &w, &h);
    }
    void TearDown() override {
        ui::toasts().clear();
        ui::set_fonts({});
        ImGui::DestroyContext(ctx_);
    }

    ImGuiID frame(Panels& p, ImVec2 mouse) {
        ImGui::GetIO().AddMousePosEvent(mouse.x, mouse.y);
        ImGui::NewFrame();
        const ImGuiID conflict = ctx_->DebugDrawIdConflictsId;
        draw(p);
        ImGui::Render();
        return conflict;
    }

    ImGuiContext* ctx_ = nullptr;
};

TEST_F(EditorPanelSweep, RealPanelsHaveNoDuplicateIds) {
    engine::core::log_message(engine::core::LogLevel::info, "test", "panel sweep: a console line");
    engine::core::log_message(engine::core::LogLevel::warn, "test", "panel sweep: a warning");

    Panels p;
    entt::registry& r = p.scene.registry();
    const entt::entity group = p.scene.create_entity("Props");
    const entt::entity lamp = p.scene.create_entity("Lamp");
    ASSERT_TRUE(p.scene.set_parent(lamp, group));
    ASSERT_OK(s::apply_component(r, lamp, "point_light", json::object(), false));
    const entt::entity crate = p.scene.create_entity("Crate");
    // A hidden entity (always shows its eye) and a disabled child (dimmed row).
    r.emplace<s::Visibility>(crate, s::Visibility{.visible = false});
    const entt::entity off = p.scene.create_entity("Off");
    ASSERT_TRUE(p.scene.set_parent(off, group));
    r.emplace<s::Visibility>(off, s::Visibility{.enabled = false});
    s::visibility_system(r);
    // The inspected entity: one section per kind of editor.
    const entt::entity e = p.scene.create_entity("Everything");
    for (const char* c : {"primitive", "point_light", "camera", "collider", "rigidbody",
                          "audio_source", "audio_listener", "nav_agent", "patrol", "behavior",
                          "grass", "dir_light", "particle_emitter"}) {
        ASSERT_OK(s::apply_component(r, e, c, json::object(), false)) << c;
    }
    ASSERT_OK(s::apply_component(r, e, "material", json{{"roughness", 0.3}}, false));
    // An emitter with a collision block (drawn only while collide is on) and
    // every curve at its maximum length.
    {
        auto& emitter = r.get<s::ParticleEmitter>(e).settings;
        emitter.collide = true;
        emitter.shape = engine::renderer::ParticleShape::cone;
        emitter.size_keys = engine::renderer::particle_curve_keys;
    }
    const engine::renderer::ParticleEmitterSettings emitter_before = r.get<s::ParticleEmitter>(e).settings;
    // A script with one override of each type (no runtime: they stay editable).
    ASSERT_OK(s::apply_component(
        r, e, "script",
        json{{"path", "demo/player.lua"},
             {"properties", {{"speed", 2.5}, {"alive", true}, {"label", "hero"}, {"spawn", {1, 2, 3}}}}},
        false));
    const std::uint32_t script_revision = r.get<s::Script>(e).revision;
    // The Animation panel scrubs an Animator (no clip: length 0 s).
    r.emplace<s::Animator>(e);
    // The Behaviour panel draws this tree on its canvas (a selector over two leaves).
    r.get<s::BehaviorTree>(e).source = R"({"type": "selector", "children": [
        {"type": "leaf", "name": "near_camera"},
        {"type": "leaf", "name": "wait", "seconds": 5}]})";
    p.selected = e;
    // Open every folder level the browser shows first.
    p.assets.dir = "assets";

    for (const ui::Theme* theme : {&ui::dark_theme(), &ui::light_theme()}) {
        ui::apply_theme(*theme, 1.0F);
        for (int i = 0; i < 3; ++i) (void)frame(p, ImVec2(-1.0F, -1.0F));
        for (float y = 2.0F; y < k_panel_h; y += 9.0F) {
            for (float x = 6.0F; x < k_panel_w * static_cast<float>(k_columns); x += 46.0F) {
                for (int k = 0; k < 2; ++k) {
                    const ImGuiID conflict = frame(p, ImVec2(x, y));
                    ASSERT_EQ(conflict, 0U)
                        << theme->name << ": duplicate ImGui ID under (" << x << ", " << y << ")";
                }
            }
        }
        EXPECT_EQ(g_errors, 0) << theme->name << ": " << g_last_error;
    }
    EXPECT_EQ(p.selected, e) << "hovering never changes the selection";
    EXPECT_FALSE(r.get<s::Visibility>(crate).visible) << "hovering never toggles an eye";
    EXPECT_FALSE(r.get<s::Visibility>(off).enabled);
    EXPECT_FALSE(p.navmesh_request) << "hovering never presses Build navmesh";
    EXPECT_FALSE(p.overlays.colliders) << "hovering never toggles an overlay";
    EXPECT_FALSE(p.overlays.joints) << "hovering never flips the joints overlay";
    {
        const auto& after = r.get<s::ParticleEmitter>(e).settings;
        EXPECT_EQ(after.seed, emitter_before.seed) << "hovering never edits an emitter";
        EXPECT_EQ(after.size_keys, emitter_before.size_keys);
        EXPECT_EQ(after.collide, emitter_before.collide);
        EXPECT_EQ(after.rate, emitter_before.rate);
    }
    EXPECT_EQ(r.get<s::Script>(e).revision, script_revision) << "hovering never edits a script property";
    EXPECT_EQ(r.get<s::Script>(e).properties.size(), 4U);
}

// The Assets panel's rename popup, delete confirmation and References tab (ROADMAP E2.5):
// the mouse visits every point of the panel while each is showing.
TEST_F(EditorPanelSweep, AssetBrowserOperationsHaveNoDuplicateIds) {
    quat::test::TempProject proj("quat_sweep_assets");
    proj.write("assets/a.png", "png");
    proj.write("assets/a.png.meta", quat::test::meta_text(quat::test::guid_n(1), "texture"));
    proj.write("assets/audio/theme.ogg", "ogg");
    proj.write("assets/m.glb", "glb");
    proj.write("assets/m.glb.meta", quat::test::meta_text(quat::test::guid_n(3), "model"));
    proj.write("assets/sky.hdr", "hdr");
    proj.write("assets/sky.hdr.meta", quat::test::meta_text(quat::test::guid_n(4), "hdri"));
    proj.write("assets/audio/theme.ogg.meta", quat::test::meta_text(quat::test::guid_n(2), "audio"));
    proj.write("assets/scenes/level.json",
               R"({"version": 3, "entities": [{"name": "Music", "parent": -1, "audio_source": {"clip": {"guid": ")" +
                   engine::asset_db::guid_to_string(quat::test::guid_n(2)) + R"(", "path": "assets/audio/theme.ogg"}}}]})");
    auto db = std::make_shared<engine::asset_db::AssetDatabase>(proj.path());
    ASSERT_TRUE(db->scan(quat::test::plain_scan()).has_value());
    engine::core::CommandStack stack;
    std::string                selected_asset;
    ed::AssetImportState       import_state;

    Panels p;
    p.root = engine::core::path_to_utf8(proj.path());
    p.assets.dir = "assets";
    p.asset_ops.db = db;
    p.asset_ops.undo = &stack;
    p.asset_ops.enabled = true;
    const auto sweep = [&](const char* what) {
        for (float y = 2.0F; y < k_panel_h; y += 9.0F) {
            for (float x = k_panel_w * 3.0F + 6.0F; x < k_panel_w * 4.0F; x += 23.0F) {
                const ImGuiID conflict = frame(p, ImVec2(x, y));
                ASSERT_EQ(conflict, 0U) << what << ": duplicate ImGui ID under (" << x << ", " << y << ")";
            }
        }
    };
    for (const ui::Theme* theme : {&ui::dark_theme(), &ui::light_theme()}) {
        ui::apply_theme(*theme, 1.0F);
        for (int i = 0; i < 3; ++i) (void)frame(p, ImVec2(-1.0F, -1.0F));
        sweep("files");
        // The rename popup.
        ed::begin_rename(p.assets.ops, "assets/a.png", false);
        for (int i = 0; i < 3; ++i) (void)frame(p, ImVec2(k_panel_w * 3.5F, 300.0F));
        sweep("rename popup");
        ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, true);
        (void)frame(p, ImVec2(-1.0F, -1.0F));
        ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, false);
        for (int i = 0; i < 3; ++i) (void)frame(p, ImVec2(-1.0F, -1.0F));
        // The delete confirmation (the clip is referenced by the scene).
        EXPECT_FALSE(ed::asset_delete(p.asset_ops, p.assets.ops, "assets/audio/theme.ogg", false));
        ASSERT_TRUE(p.assets.ops.open_delete);
        for (int i = 0; i < 3; ++i) (void)frame(p, ImVec2(-1.0F, -1.0F));
        sweep("delete confirmation");
        ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, true);
        (void)frame(p, ImVec2(-1.0F, -1.0F));
        ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, false);
        for (int i = 0; i < 3; ++i) (void)frame(p, ImVec2(-1.0F, -1.0F));
        // The References tab, for a referenced asset and for an unreferenced one.
        for (const char* selected : {"assets/audio/theme.ogg", "assets/a.png"}) {
            p.assets.ops.selected = selected;
            p.assets.ops.show_references = true;
            for (int i = 0; i < 3; ++i) (void)frame(p, ImVec2(-1.0F, -1.0F));
            ASSERT_TRUE(p.assets.ops.references_visible);
            sweep("references");
        }
        // The Inspector's Import section, for each kind that has settings (it draws above the entity).
        for (const char* file : {"assets/a.png", "assets/audio/theme.ogg", "assets/m.glb", "assets/sky.hdr"}) {
            p.inspector.asset_selected = &selected_asset;
            p.inspector.asset_ops = &p.asset_ops;
            p.inspector.asset_import = &import_state;
            selected_asset = file;
            for (int i = 0; i < 3; ++i) (void)frame(p, ImVec2(-1.0F, -1.0F));
            for (float y = 2.0F; y < k_panel_h; y += 9.0F) {
                for (float x = k_panel_w + 6.0F; x < k_panel_w * 2.0F; x += 23.0F) {
                    const ImGuiID conflict = frame(p, ImVec2(x, y));
                    ASSERT_EQ(conflict, 0U) << file << ": duplicate ImGui ID under (" << x << ", " << y << ")";
                }
            }
        }
        p.inspector.asset_selected = nullptr;
        // Back to the Files tab (a click on it).
        p.assets.ops.references_visible = false;
    }
    EXPECT_EQ(g_errors, 0) << g_last_error;
    EXPECT_TRUE(proj.exists("assets/a.png")) << "hovering never changes an asset";
    EXPECT_TRUE(proj.exists("assets/audio/theme.ogg"));
    EXPECT_EQ(stack.undo_count(), 0U);
}

} // namespace

#endif // ENGINE_EDITOR
