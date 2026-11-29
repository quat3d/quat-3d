// Issue #235: while the right mouse button flies the viewport camera, the
// editor UI must not react to the (hidden) cursor. A headless ImGui context
// with two panels stands in for the editor: the look's SDL events are kept
// from ImGui (event_reaches_ui), and the backend's own per-frame mouse poll,
// which leaks the cursor position regardless (the bug's cause), is simulated
// by feeding the sweep's positions to ImGui anyway. No item or window may be
// hovered during the sweep; after the look ends hovering works again.

#ifdef ENGINE_EDITOR

#include <cfloat>

#include <SDL3/SDL.h>
#include <gtest/gtest.h>
#include <imgui.h>
#include <imgui_internal.h>

#include "editor/mouse_look.hpp"

namespace {

using engine::editor::begin_mouse_look;
using engine::editor::end_mouse_look;
using engine::editor::event_reaches_ui;

struct FrameResult {
    bool any_item_hovered = false;
    bool any_window_hovered = false;
    bool key_w_down = false;
};

class MouseLook : public ::testing::Test {
protected:
    void SetUp() override {
        ctx_ = ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.DisplaySize = ImVec2(1600.0F, 900.0F);
        io.DeltaTime = 1.0F / 60.0F;
        unsigned char* pixels = nullptr;
        int w = 0;
        int h = 0;
        io.Fonts->GetTexDataAsRGBA32(&pixels, &w, &h);
    }
    void TearDown() override { ImGui::DestroyContext(ctx_); }

    // One editor frame: a Hierarchy panel on the left, an Inspector on the
    // right, each filled with a button; the viewport is the gap between.
    static FrameResult frame() {
        ImGui::NewFrame();
        panel("Hierarchy", ImVec2(0.0F, 0.0F));
        panel("Inspector", ImVec2(1300.0F, 0.0F));
        FrameResult r;
        r.any_item_hovered = ImGui::IsAnyItemHovered();
        r.any_window_hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow);
        r.key_w_down = ImGui::IsKeyDown(ImGuiKey_W);
        ImGui::Render();
        return r;
    }

    static void panel(const char* name, ImVec2 pos) {
        ImGui::SetNextWindowPos(pos);
        ImGui::SetNextWindowSize(ImVec2(300.0F, 900.0F));
        ImGui::Begin(name, nullptr, ImGuiWindowFlags_NoSavedSettings);
        ImGui::Button("Wide button", ImVec2(280.0F, 800.0F));
        ImGui::SetItemTooltip("tooltip");
        ImGui::End();
    }

    static SDL_Event motion(float x, float y) {
        SDL_Event e{};
        e.type = SDL_EVENT_MOUSE_MOTION;
        e.motion.x = x;
        e.motion.y = y;
        e.motion.xrel = 8.0F;
        return e;
    }

    static SDL_Event button(SDL_EventType type, Uint8 which) {
        SDL_Event e{};
        e.type = type;
        e.button.button = which;
        e.button.down = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
        return e;
    }

    ImGuiContext* ctx_ = nullptr;
};

TEST_F(MouseLook, OutsideALookEveryEventReachesTheUi) {
    EXPECT_TRUE(event_reaches_ui(motion(10.0F, 10.0F), false));
    EXPECT_TRUE(event_reaches_ui(button(SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_RIGHT), false));
    SDL_Event key{};
    key.type = SDL_EVENT_KEY_DOWN;
    EXPECT_TRUE(event_reaches_ui(key, false));
}

TEST_F(MouseLook, DuringALookMouseAndKeysStayOffTheUi) {
    EXPECT_FALSE(event_reaches_ui(motion(10.0F, 10.0F), true));
    // The press that starts the look is not a context-menu click.
    EXPECT_FALSE(event_reaches_ui(button(SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_RIGHT), true));
    EXPECT_FALSE(event_reaches_ui(button(SDL_EVENT_MOUSE_BUTTON_UP, SDL_BUTTON_RIGHT), true));
    EXPECT_FALSE(event_reaches_ui(button(SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT), true));
    SDL_Event e{};
    for (const SDL_EventType type : {SDL_EVENT_MOUSE_WHEEL, SDL_EVENT_KEY_DOWN, SDL_EVENT_KEY_UP,
                                     SDL_EVENT_TEXT_INPUT, SDL_EVENT_TEXT_EDITING}) {
        e.type = type;
        EXPECT_FALSE(event_reaches_ui(e, true)) << type;
    }
    // Window and display events still do (resize, DPI change, focus).
    for (const SDL_EventType type :
         {SDL_EVENT_WINDOW_RESIZED, SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED,
          SDL_EVENT_WINDOW_FOCUS_LOST, SDL_EVENT_QUIT}) {
        e.type = type;
        EXPECT_TRUE(event_reaches_ui(e, true)) << type;
    }
}

TEST_F(MouseLook, LookDragAcrossPanelsHoversNothing) {
    ImGuiIO& io = ImGui::GetIO();
    // The panels hover normally.
    io.AddMousePosEvent(100.0F, 300.0F);
    (void)frame();
    FrameResult r = frame();
    EXPECT_TRUE(r.any_item_hovered);
    EXPECT_TRUE(r.any_window_hovered);

    // Right-press over the viewport, with W held from before.
    const ImVec2 anchor(800.0F, 450.0F);
    io.AddMousePosEvent(anchor.x, anchor.y);
    io.AddKeyEvent(ImGuiKey_W, true);
    (void)frame();
    r = frame();
    EXPECT_FALSE(r.any_item_hovered);
    EXPECT_TRUE(r.key_w_down);

    const int saved = begin_mouse_look(io);
    // Sweep the hidden cursor across both panels. The look's motion events
    // are filtered, but the backend's global-mouse poll still reports each
    // position: ImGui must ignore it.
    for (float x = 0.0F; x <= 1600.0F; x += 50.0F) {
        const SDL_Event e = motion(x, 300.0F);
        ASSERT_FALSE(event_reaches_ui(e, true));
        io.AddMousePosEvent(x, 300.0F); // the leak
        r = frame();
        EXPECT_FALSE(r.any_item_hovered) << "x=" << x;
        EXPECT_FALSE(r.any_window_hovered) << "x=" << x;
        EXPECT_FALSE(r.key_w_down) << "the look took the keyboard";
        EXPECT_EQ(GImGui->HoveredWindow, nullptr) << "x=" << x;
    }
    EXPECT_FALSE(io.WantCaptureMouse); // the camera, not the UI, owns the mouse

    // Release: the mouse comes back where the look began (the viewport).
    end_mouse_look(io, saved, anchor.x, anchor.y);
    EXPECT_EQ(io.ConfigFlags & ImGuiConfigFlags_NoMouse, 0);
    (void)frame();
    r = frame();
    EXPECT_FALSE(r.any_item_hovered);
    EXPECT_EQ(GImGui->IO.MousePos.x, anchor.x);

    // Normal hovering resumes.
    io.AddMousePosEvent(1400.0F, 300.0F);
    (void)frame();
    r = frame();
    EXPECT_TRUE(r.any_item_hovered);
    EXPECT_TRUE(r.any_window_hovered);
}

TEST_F(MouseLook, EndRestoresFlagsSetBeforeTheLook) {
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    const int saved = begin_mouse_look(io);
    EXPECT_NE(io.ConfigFlags & ImGuiConfigFlags_NoMouse, 0);
    end_mouse_look(io, saved, 0.0F, 0.0F);
    EXPECT_EQ(io.ConfigFlags & ImGuiConfigFlags_NoMouse, 0);
    EXPECT_NE(io.ConfigFlags & ImGuiConfigFlags_NoMouseCursorChange, 0);
}

} // namespace

#endif // ENGINE_EDITOR
