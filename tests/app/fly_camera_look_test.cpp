// Issue #235, the app side of the right-drag look: FlyCamera's look state
// (press, re-press, release, focus loss, anchor), the order in which an
// event reaches the camera and the editor UI (route_look_event), and the
// editor's input gates during a look. SDL events are built by hand; no SDL_Init
// (the camera's calls on a null window fail harmlessly).

#include <array>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include <SDL3/SDL.h>
#include <gtest/gtest.h>

#include "app/app_config.hpp"
#include "app/fly_camera.hpp"
#include "engine/scene/scene.hpp"

namespace {

using quat::app::FlyCamera;

[[nodiscard]] SDL_Event button(SDL_EventType type, Uint8 which, float x = 0.0F, float y = 0.0F) {
    SDL_Event e{};
    e.type = type;
    e.button.button = which;
    e.button.down = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
    e.button.x = x;
    e.button.y = y;
    return e;
}

[[nodiscard]] SDL_Event of_type(SDL_EventType type) {
    SDL_Event e{};
    e.type = type;
    return e;
}

struct FlyLook : ::testing::Test {
    engine::scene::Scene scene;
    FlyCamera            camera = FlyCamera::create(scene, FlyCamera::Start{.editor = true});
};

TEST_F(FlyLook, RightPressOverTheViewportStartsALookAtThePressPosition) {
    camera.handle_event(button(SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_RIGHT, 420.0F, 310.0F),
                        nullptr, /*accept_clicks=*/true);
    EXPECT_TRUE(camera.looking());
    EXPECT_EQ(camera.look_anchor(), (std::array<float, 2>{420.0F, 310.0F}));
    camera.handle_event(button(SDL_EVENT_MOUSE_BUTTON_UP, SDL_BUTTON_RIGHT), nullptr, true);
    EXPECT_FALSE(camera.looking());
    EXPECT_EQ(camera.look_anchor(), (std::array<float, 2>{420.0F, 310.0F}))
        << "the release keeps the anchor the cursor returns to";
}

TEST_F(FlyLook, APressOverAPanelStartsNoLook) {
    camera.handle_event(button(SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_RIGHT), nullptr,
                        /*accept_clicks=*/false);
    EXPECT_FALSE(camera.looking());
    camera.handle_event(button(SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT), nullptr, true);
    EXPECT_FALSE(camera.looking()) << "only the right button looks";
}

TEST_F(FlyLook, ASecondPressDuringALookKeepsTheFirstAnchor) {
    camera.handle_event(button(SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_RIGHT, 10.0F, 20.0F),
                        nullptr, true);
    camera.handle_event(button(SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_RIGHT, 900.0F, 700.0F),
                        nullptr, true);
    EXPECT_TRUE(camera.looking());
    EXPECT_EQ(camera.look_anchor(), (std::array<float, 2>{10.0F, 20.0F}));
}

TEST_F(FlyLook, LosingFocusEndsTheLook) {
    camera.handle_event(button(SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_RIGHT), nullptr, true);
    ASSERT_TRUE(camera.looking());
    camera.handle_event(of_type(SDL_EVENT_WINDOW_FOCUS_LOST), nullptr, true);
    EXPECT_FALSE(camera.looking()) << "Alt-Tab: the release goes to another window";
}

// The editor's side, recording what it saw and whether its look capture was
// on when each event reached it.
class RecordingUi final : public quat::app::LookUi {
public:
    struct Seen {
        SDL_EventType type;
        bool          look_on;
    };
    void set_mouse_look(bool active, float, float) override { look_on = active; }
    void process_event(const SDL_Event& event) override {
        seen.push_back({static_cast<SDL_EventType>(event.type), look_on});
    }
    bool              look_on = false;
    std::vector<Seen> seen;
};

// A look's own press and release reach the UI only while its capture is on
// (EditorLayer then filters them, so neither is a click or a context menu);
// everything before and after reaches it with the capture off.
TEST_F(FlyLook, ALooksPressAndReleaseReachTheUiWithTheCaptureOn) {
    RecordingUi ui;
    const auto route = [&](const SDL_Event& e) {
        quat::app::route_look_event(camera, &ui, e, nullptr, /*accept_clicks=*/true);
    };
    route(of_type(SDL_EVENT_MOUSE_MOTION));
    route(button(SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_RIGHT, 5.0F, 6.0F));
    route(of_type(SDL_EVENT_MOUSE_MOTION));
    route(of_type(SDL_EVENT_KEY_DOWN));
    route(button(SDL_EVENT_MOUSE_BUTTON_UP, SDL_BUTTON_RIGHT));
    route(of_type(SDL_EVENT_MOUSE_MOTION));
    ASSERT_EQ(ui.seen.size(), 6U);
    EXPECT_FALSE(ui.seen[0].look_on);
    EXPECT_TRUE(ui.seen[1].look_on) << "the press that starts the look";
    EXPECT_TRUE(ui.seen[2].look_on);
    EXPECT_TRUE(ui.seen[3].look_on);
    EXPECT_TRUE(ui.seen[4].look_on) << "the release that ends it";
    EXPECT_FALSE(ui.seen[5].look_on);
    EXPECT_FALSE(ui.look_on);
}

TEST_F(FlyLook, FocusLossMidLookClearsTheCaptureAfterTheEvent) {
    RecordingUi ui;
    quat::app::route_look_event(camera, &ui, button(SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_RIGHT),
                                nullptr, true);
    quat::app::route_look_event(camera, &ui, of_type(SDL_EVENT_WINDOW_FOCUS_LOST), nullptr, true);
    ASSERT_EQ(ui.seen.size(), 2U);
    EXPECT_TRUE(ui.seen[1].look_on);
    EXPECT_FALSE(ui.look_on);
    EXPECT_FALSE(camera.looking());
}

TEST_F(FlyLook, WithoutAnEditorTheCameraStillLooks) {
    quat::app::route_look_event(camera, nullptr,
                                button(SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_RIGHT), nullptr, true);
    EXPECT_TRUE(camera.looking());
}

TEST(EditorInputGate, ALookOwnsTheKeyboardEvenWithATextFieldFocused) {
    using quat::app::editor_fly_gate;
    // Typing in a field, no look: no fly keys.
    auto gate = editor_fly_gate(true, /*text_input=*/true, /*looking=*/false, false, true);
    EXPECT_FALSE(gate.wasd);
    EXPECT_FALSE(gate.arrows);
    // The same field focused, during a look: WASD flies.
    gate = editor_fly_gate(true, true, /*looking=*/true, false, false);
    EXPECT_TRUE(gate.wasd);
    EXPECT_TRUE(gate.arrows);
    // No look, viewport hovered: arrows only (W/E/R are the gizmo's).
    gate = editor_fly_gate(true, false, false, false, true);
    EXPECT_FALSE(gate.wasd);
    EXPECT_TRUE(gate.arrows);
    // Character mode flies with WASD.
    EXPECT_TRUE(editor_fly_gate(true, false, false, true, false).wasd);
    // No editor UI: everything flies.
    gate = editor_fly_gate(false, false, false, false, false);
    EXPECT_TRUE(gate.wasd && gate.arrows);

    EXPECT_TRUE(quat::app::editor_keyboard_captured(/*text_input=*/true, /*looking=*/false));
    EXPECT_FALSE(quat::app::editor_keyboard_captured(true, /*looking=*/true));
    EXPECT_FALSE(quat::app::editor_keyboard_captured(false, false));
}

TEST(EditorInputGate, DuringALookTheCameraKeepsTheMouseOverPanels) {
    using quat::app::editor_camera_accepts_clicks;
    EXPECT_FALSE(editor_camera_accepts_clicks(true, /*looking=*/false, /*viewport_hovered=*/false));
    EXPECT_TRUE(editor_camera_accepts_clicks(true, /*looking=*/true, false));
    EXPECT_TRUE(editor_camera_accepts_clicks(true, false, true));
    EXPECT_TRUE(editor_camera_accepts_clicks(false, false, false));
}

// #236: the running window's Wayland app_id / X11 WM_CLASS is the engine's
// app id, which must name the desktop entry (and its StartupWMClass) for the
// dock to show the quat-3d icon.
TEST(AppId, MatchesTheDesktopEntry) {
    const quat::app::AppConfig config;
    EXPECT_EQ(config.app_id, "quat-3d");
    const std::string entry =
        std::string(QUAT_PROJECT_ROOT) + "/packaging/linux/" + config.app_id + ".desktop.in";
    std::ifstream in(entry);
    ASSERT_TRUE(in.good()) << entry;
    std::stringstream text;
    text << in.rdbuf();
    EXPECT_NE(text.str().find("\nStartupWMClass=" + config.app_id + "\n"), std::string::npos);
    EXPECT_NE(text.str().find("\nIcon=" + config.app_id + "\n"), std::string::npos);
}

} // namespace
