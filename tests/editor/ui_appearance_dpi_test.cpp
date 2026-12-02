// Display-scale changes rebuild the editor's fonts without breaking the next
// frame (#320).
//
// Moving the editor from a Retina display (pixel density 2) to a 1x monitor
// crashed in ImGui::NewFrame: Appearance::update() cleared and re-filled the
// font atlas, but the renderer only rebuilt it after NewFrame. The engine's
// ImGui renderer is a legacy (no RendererHasTextures) backend, so Dear ImGui
// 1.92 locks the atlas at NewFrame and the first text it measured — the
// implicit Debug window — got a null baked font. These tests drive the same
// path headless: an ImGui context with the repository's fonts, the renderer
// stood in for by the GetTexDataAsRGBA32 call it makes when it uploads the
// atlas, which (as in Application) happens after NewFrame.

#ifdef ENGINE_EDITOR

#include <array>
#include <filesystem>
#include <string>

#include <gtest/gtest.h>
#include <imgui.h>

#include "editor/ui/appearance.hpp"
#include "editor/ui/fonts.hpp"
#include "editor/ui/icons.hpp"
#include "editor/ui/metrics.hpp"
#include "editor/ui/theme.hpp"
#include "engine/core/utf8_path.hpp"

namespace {

namespace fs = std::filesystem;
namespace ui = engine::editor::ui;
namespace icon = engine::editor::icon;

constexpr ui::DpiScale k_retina{1.0F, 2.0F};   // macOS built-in display
constexpr ui::DpiScale k_external{1.0F, 1.0F}; // 1080p monitor at 100 %
constexpr ui::DpiScale k_windows_200{2.0F, 1.0F};
constexpr ui::DpiScale k_windows_150{1.5F, 1.0F};

constexpr std::array k_roles{ui::FontRole::body, ui::FontRole::heading, ui::FontRole::mono,
                             ui::FontRole::icon_large};

class EditorAppearanceDpi : public ::testing::Test {
protected:
    void SetUp() override {
        ctx_ = ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.DisplaySize = ImVec2(1280.0F, 800.0F);
        io.DeltaTime = 1.0F / 60.0F;
    }
    void TearDown() override {
        ui::set_fonts({});
        ImGui::DestroyContext(ctx_);
    }

    void init(ui::DpiScale dpi, ui::ThemeId theme = ui::ThemeId::dark) {
        appearance_.init(dpi, engine::core::path_from_utf8(QUAT_PROJECT_ROOT), theme);
        ASSERT_TRUE(ui::fonts().inter);
        ASSERT_TRUE(ui::fonts().icons);
        (void)upload_atlas(); // ImGuiPass::create
    }

    // One editor frame as EditorLayer::begin_frame + Application run it:
    // Appearance::update, NewFrame, the renderer's atlas re-upload when the
    // atlas changed, then every font role with text and an icon, Render.
    // Returns whether update() rebuilt the atlas.
    bool frame(ui::DpiScale dpi) {
        const bool changed = appearance_.update(dpi);
        ImFontAtlas& atlas = *ImGui::GetIO().Fonts;
        // The fix's contract: a rebuilt atlas is built once, before
        // NewFrame. The renderer's later upload must get exactly those
        // pixels; a second build there (e.g. a format mismatch) would repack
        // the locked atlas under this frame's glyph UVs.
        const ImTextureData* built = atlas.TexData;
        const unsigned char* built_pixels = built != nullptr ? built->Pixels : nullptr;
        if (changed) {
            EXPECT_TRUE(atlas.TexIsBuilt);
            EXPECT_NE(built_pixels, nullptr);
        }
        ImGui::GetIO().DisplayFramebufferScale = ImVec2(dpi.raster, dpi.raster);
        ImGui::NewFrame();
        if (changed) {
            EXPECT_EQ(upload_atlas(), built_pixels);
            EXPECT_EQ(atlas.TexData, built);
        }
        ImGui::Begin("Inspector");
        for (const ui::FontRole role : k_roles) {
            ui::FontScope scope(role);
            // An icon plus the punctuation the editor's strings use (… →).
            const std::string text =
                std::string(ui::ic(icon::play)) + " Play \xE2\x80\xA6 \xE2\x86\x92";
            ImGui::TextUnformatted(text.c_str());
            ++text_frames_;
        }
        ImGui::End();
        ImGui::Render();
        return changed;
    }

    // What ImGuiPass::upload_font_atlas reads; returns the pixels it got.
    static const unsigned char* upload_atlas() {
        unsigned char* pixels = nullptr;
        int w = 0;
        int h = 0;
        ImGui::GetIO().Fonts->GetTexDataAsRGBA32(&pixels, &w, &h);
        EXPECT_NE(pixels, nullptr);
        EXPECT_GT(w, 0);
        EXPECT_GT(h, 0);
        return pixels;
    }

    // The baked size `role` draws at, read inside a frame.
    static float baked_size(ui::FontRole role) {
        ui::FontScope scope(role);
        return ImGui::GetFontSize();
    }

    // Whether the icon glyph is baked into `role` (no tofu after a move).
    static bool has_icon_glyph(ui::FontRole role) {
        ui::FontScope scope(role);
        return ImGui::GetFontBaked()->FindGlyphNoFallback(
                   static_cast<ImWchar>(icon::k_icons[0].codepoint)) != nullptr;
    }

    ImGuiContext*  ctx_ = nullptr;
    ui::Appearance appearance_;
    int            text_frames_ = 0;
};

TEST_F(EditorAppearanceDpi, RetinaToExternalMonitorAndBack) {
    init(k_retina);
    EXPECT_FALSE(frame(k_retina));
    EXPECT_TRUE(frame(k_external)); // crashed here before #320
    EXPECT_FLOAT_EQ(appearance_.dpi().raster, 1.0F);
    EXPECT_FALSE(frame(k_external));
    EXPECT_TRUE(frame(k_retina));
    EXPECT_FLOAT_EQ(appearance_.dpi().raster, 2.0F);
    EXPECT_FALSE(frame(k_retina));
    EXPECT_EQ(text_frames_, 5 * static_cast<int>(k_roles.size()));
}

TEST_F(EditorAppearanceDpi, ExternalMonitorToRetina) {
    init(k_external);
    EXPECT_FALSE(frame(k_external));
    EXPECT_TRUE(frame(k_retina));
    EXPECT_FALSE(frame(k_retina));
}

// Windows / Linux report the scale as a content scale (pixel density 1): the
// fonts and the style's sizes both follow it.
TEST_F(EditorAppearanceDpi, ContentScaleResizesFontsAndStyle) {
    init(k_external);
    EXPECT_FALSE(frame(k_external));
    EXPECT_TRUE(frame(k_windows_200));

    ImGui::NewFrame();
    EXPECT_FLOAT_EQ(baked_size(ui::FontRole::body), ui::font_px(ui::TypeScale::body, 2.0F));
    EXPECT_FLOAT_EQ(baked_size(ui::FontRole::mono), ui::font_px(ui::TypeScale::mono, 2.0F));
    EXPECT_FLOAT_EQ(baked_size(ui::FontRole::icon_large),
                    ui::font_px(ui::TypeScale::icon_large, 2.0F));
    EXPECT_FLOAT_EQ(ImGui::GetStyle().FramePadding.x, ui::Spacing::xs * 2.0F);
    EXPECT_FLOAT_EQ(ui::ui_scale(), 2.0F);
    ImGui::EndFrame();

    EXPECT_TRUE(frame(k_external));
    ImGui::NewFrame();
    EXPECT_FLOAT_EQ(baked_size(ui::FontRole::body), ui::TypeScale::body);
    EXPECT_FLOAT_EQ(ImGui::GetStyle().FramePadding.x, ui::Spacing::xs);
    ImGui::EndFrame();
}

// A window dragged across three monitors changes scale on consecutive frames.
TEST_F(EditorAppearanceDpi, SeveralChangesInARow) {
    init(k_retina);
    const std::array path{k_external, k_windows_150, k_windows_200, k_retina, k_external,
                          k_retina};
    for (const ui::DpiScale dpi : path) {
        EXPECT_TRUE(frame(dpi));
    }
    EXPECT_FALSE(frame(k_retina));
}

// A theme switch and a display move land in the same update(); the light
// theme and the icon font survive the rebuild.
TEST_F(EditorAppearanceDpi, LightThemeAndIconsSurviveAMove) {
    init(k_retina);
    EXPECT_FALSE(frame(k_retina));
    appearance_.set_theme(ui::ThemeId::light);
    EXPECT_TRUE(frame(k_external));
    EXPECT_EQ(appearance_.theme_id(), ui::ThemeId::light);
    EXPECT_EQ(&ui::tokens(), &ui::theme(ui::ThemeId::light));
    EXPECT_TRUE(ui::fonts().icons);

    ImGui::NewFrame();
    for (const ui::FontRole role : k_roles) {
        EXPECT_TRUE(has_icon_glyph(role)) << "role " << static_cast<int>(role);
    }
    ImGui::EndFrame();
}

} // namespace

#endif // ENGINE_EDITOR
