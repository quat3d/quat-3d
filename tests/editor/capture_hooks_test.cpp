// Editor capture hooks (#312): QUAT_EDITOR_FOCUS lists and QUAT_EDITOR_STATE
// tokens that put a headless editor capture into a named state, and the
// Console filter the `log` token pins so a capture shows only seeded lines.

#ifdef ENGINE_EDITOR

#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "editor/panels/console.hpp"
#include "editor/shell/capture_hooks.hpp"
#include "engine/core/log.hpp"

namespace {

namespace sh = engine::editor::shell;
namespace pn = engine::editor::panels;
namespace core = engine::core;

TEST(EditorCaptureHooks, FocusListSplitsOnCommasAndTrims) {
    EXPECT_EQ(sh::split_focus_list("Renderer,Console"),
              (std::vector<std::string>{"Renderer", "Console"}));
    EXPECT_EQ(sh::split_focus_list(" Physics , ,Stats,"),
              (std::vector<std::string>{"Physics", "Stats"}));
    EXPECT_EQ(sh::split_focus_list("Assets"), (std::vector<std::string>{"Assets"}));
    EXPECT_TRUE(sh::split_focus_list("").empty());
}

TEST(EditorCaptureHooks, StateTokensParse) {
    const sh::CaptureHooks h = sh::parse_capture_state("palette=light,gizmo=rotate,log,build");
    EXPECT_TRUE(h.palette);
    EXPECT_EQ(h.palette_query, "light");
    ASSERT_TRUE(h.gizmo.has_value());
    EXPECT_EQ(*h.gizmo, sh::GizmoOp::rotate);
    EXPECT_TRUE(h.seed_log);
    EXPECT_TRUE(h.build_dialog);
    EXPECT_TRUE(h.problems.empty());

    const sh::CaptureHooks bare = sh::parse_capture_state("palette,gizmo=scale");
    EXPECT_TRUE(bare.palette);
    EXPECT_TRUE(bare.palette_query.empty()) << "no query: the palette lists the commands";
    EXPECT_EQ(*bare.gizmo, sh::GizmoOp::scale);
    EXPECT_FALSE(bare.seed_log);
    EXPECT_FALSE(bare.build_dialog);
}

TEST(EditorCaptureHooks, UnknownTokensAreReportedNotFatal) {
    const sh::CaptureHooks h = sh::parse_capture_state("palete,gizmo=spin,build=1,log");
    EXPECT_TRUE(h.seed_log) << "valid tokens still apply";
    EXPECT_FALSE(h.palette);
    EXPECT_FALSE(h.gizmo.has_value());
    EXPECT_EQ(h.problems, (std::vector<std::string>{"palete", "gizmo=spin", "build=1"}));
    EXPECT_TRUE(sh::parse_capture_state("").problems.empty());
}

TEST(EditorCaptureHooks, UnknownPanelTitlesAreFound) {
    EXPECT_TRUE(sh::unknown_panel_titles("Renderer,Console,physics").empty())
        << "titles match case-insensitively";
    EXPECT_EQ(sh::unknown_panel_titles("Renderer,Rendrer,,Nope"),
              (std::vector<std::string>{"Rendrer", "Nope"}));
    EXPECT_NE(sh::valid_panel_titles_text().find("Console"), std::string::npos);
    EXPECT_NE(sh::valid_state_tokens_text().find("palette"), std::string::npos);
}

TEST(EditorCaptureHooks, ApplySetsTheShellState) {
    sh::GizmoOp gizmo = sh::GizmoOp::translate;
    bool palette = false;
    std::string seed;
    bool build = false;
    pn::ConsoleState console;
    const sh::CaptureTargets t{gizmo, palette, seed, build, console};

    sh::apply_capture_hooks(t, sh::parse_capture_state(""));
    EXPECT_EQ(gizmo, sh::GizmoOp::translate);
    EXPECT_FALSE(palette);
    EXPECT_FALSE(build);
    EXPECT_FALSE(console.pinned_times);

    sh::apply_capture_hooks(t, sh::parse_capture_state("palette=snap,build,gizmo=scale,log,bogus"));
    EXPECT_EQ(gizmo, sh::GizmoOp::scale);
    EXPECT_TRUE(palette);
    EXPECT_EQ(seed, "snap");
    EXPECT_TRUE(build);
    EXPECT_TRUE(console.pinned_times);
    EXPECT_EQ(console.model.only_category, sh::k_capture_log_category);
    // The seeded lines reached the process-wide ring (a later console poll shows them).
    EXPECT_GE(core::log_ring().size(), sh::seeded_log_lines().size());
}

TEST(EditorCaptureHooks, SeededLogHasAWarningAndAnError) {
    bool warn = false;
    bool error = false;
    for (const sh::SeedLine& l : sh::seeded_log_lines()) {
        warn = warn || l.level == core::LogLevel::warn;
        error = error || l.level == core::LogLevel::error;
        EXPECT_FALSE(l.message.empty());
    }
    EXPECT_TRUE(warn);
    EXPECT_TRUE(error);
}

TEST(EditorCaptureHooks, ConsoleCategoryFilterHidesLiveLines) {
    core::LogRing ring(64);
    (void)ring.push(core::LogLevel::warn, "vulkan", "live noise");
    for (const sh::SeedLine& l : sh::seeded_log_lines()) {
        (void)ring.push(l.level, sh::k_capture_log_category, l.message);
    }
    pn::ConsoleModel m;
    ASSERT_EQ(m.poll(ring), 1 + sh::seeded_log_lines().size());
    const std::size_t all = m.lines().size();
    m.only_category = sh::k_capture_log_category;
    std::size_t shown = 0;
    for (const core::LogLine& l : m.lines()) shown += m.visible(l) ? 1U : 0U;
    EXPECT_LT(shown, all);
    for (const core::LogLine& l : m.lines()) {
        if (l.category == "vulkan") EXPECT_FALSE(m.visible(l));
    }
    const auto counts = m.counts();
    std::size_t total = 0;
    for (const std::size_t c : counts) total += c;
    EXPECT_EQ(total, sh::seeded_log_lines().size()) << "level counts follow the filter";
}

} // namespace

#endif // ENGINE_EDITOR
