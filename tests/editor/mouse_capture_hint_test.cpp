// The viewport's mouse-capture hint (#514): drawn along the bottom edge of
// the viewport image, centred, and entirely inside it.

#ifdef ENGINE_EDITOR

#include <algorithm>
#include <filesystem>

#include <gtest/gtest.h>
#include <imgui.h>

#include "editor/shell/editor_shell.hpp"
#include "editor/ui/fonts.hpp"
#include "editor/ui/theme.hpp"

namespace {

namespace ui = engine::editor::ui;

TEST(MouseCaptureHint, SitsCentredAtTheBottomOfTheViewport) {
    ImGuiContext* ctx = ImGui::CreateContext();
    ImGuiIO&      io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2(1000.0F, 700.0F);
    io.DeltaTime = 1.0F / 60.0F;
    (void)ui::load_fonts(*io.Fonts, std::filesystem::path(QUAT_PROJECT_ROOT) / "assets/fonts",
                         ui::DpiScale{1.0F, 1.0F});
    unsigned char* pixels = nullptr;
    int            w = 0;
    int            h = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &w, &h);

    ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImVec2(0.0F, 0.0F));
    ImGui::SetNextWindowSize(ImVec2(1000.0F, 700.0F));
    ImGui::Begin("viewport-test");
    const ImVec2 min(100.0F, 50.0F);
    const ImVec2 max(900.0F, 650.0F);
    ImDrawList*  dl = ImGui::GetWindowDrawList();
    const int    before = dl->VtxBuffer.Size;
    engine::editor::shell::draw_mouse_capture_hint(min, max);
    ASSERT_GT(dl->VtxBuffer.Size, before) << "the hint draws something";

    float lo_x = 1e9F;
    float hi_x = -1e9F;
    float lo_y = 1e9F;
    float hi_y = -1e9F;
    for (int i = before; i < dl->VtxBuffer.Size; ++i) {
        const ImVec2 p = dl->VtxBuffer[i].pos;
        lo_x = std::min(lo_x, p.x);
        hi_x = std::max(hi_x, p.x);
        lo_y = std::min(lo_y, p.y);
        hi_y = std::max(hi_y, p.y);
    }
    ImGui::End();
    ImGui::EndFrame();

    EXPECT_GE(lo_x, min.x);
    EXPECT_LE(hi_x, max.x);
    EXPECT_GE(lo_y, min.y);
    EXPECT_LE(hi_y, max.y);
    EXPECT_NEAR((lo_x + hi_x) * 0.5F, (min.x + max.x) * 0.5F, 2.0F) << "centred";
    EXPECT_GT(lo_y, (min.y + max.y) * 0.5F) << "in the lower half";

    ui::set_fonts({});
    ImGui::DestroyContext(ctx);
}

} // namespace

#endif // ENGINE_EDITOR
