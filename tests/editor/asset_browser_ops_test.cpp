// The asset browser's operations (ROADMAP E2.5): rename / move / duplicate / delete
// as undoable steps through the asset database, delete refusing while referenced.

#ifdef ENGINE_EDITOR

#include <memory>
#include <string>

#include <gtest/gtest.h>

#include "asset_db/asset_db_support.hpp"
#include "editor/asset_browser.hpp"
#include "editor/asset_browser_ops.hpp"
#include "editor/ui/toasts.hpp"
#include "editor/ui/widgets.hpp"
#include "engine/asset_db/asset_db_api.hpp"
#include "engine/asset_db/asset_database.hpp"
#include "engine/core/command_stack.hpp"
#include "support/expect_ok.hpp"
#include "support/temp_project.hpp"

namespace {

namespace ed = engine::editor;
using quat::test::guid_n;
using quat::test::meta_text;

struct Fixture {
    quat::test::TempProject                   p{"quat_browser_ops"};
    std::shared_ptr<engine::asset_db::AssetDatabase> db = std::make_shared<engine::asset_db::AssetDatabase>(p.path());
    engine::core::CommandStack                stack;
    ed::AssetOpsState                         state;
    ed::AssetBrowserOps                       ops;
    Fixture() {
        p.write("assets/a.png", "png-a");
        p.write("assets/a.png.meta", meta_text(guid_n(1), "texture"));
        p.write("assets/audio/theme.ogg", "ogg");
        p.write("assets/audio/theme.ogg.meta", meta_text(guid_n(2), "audio"));
        p.write("assets/props/crate.gltf", "{}");
        p.write("assets/props/crate.gltf.meta", meta_text(guid_n(3), "model"));
        p.write("assets/scenes/level.json",
                R"({"version": 3, "entities": [{"name": "Music", "parent": -1,
                    "audio_source": {"clip": {"guid": ")" + engine::asset_db::guid_to_string(guid_n(2)) +
                    R"(", "path": "assets/audio/theme.ogg"}}}]})");
        EXPECT_TRUE(db->scan(quat::test::plain_scan()).has_value());
        ops.db = db;
        ops.undo = &stack;
        ops.enabled = true;
        ed::ui::toasts().clear();
    }
    ~Fixture() { ed::ui::toasts().clear(); }
};

TEST(AssetBrowserOps, RenamedPathKeepsTheExtensionAndRefusesBadNames) {
    EXPECT_EQ(ed::renamed_path("assets/a.png", false, "b"), "assets/b.png");
    EXPECT_EQ(ed::renamed_path("assets/a.png", false, "  b  "), "assets/b.png");
    EXPECT_EQ(ed::renamed_path("assets/a.png", false, "b.jpg"), "assets/b.jpg") << "a typed extension is the user's (the move refuses a kind change)";
    EXPECT_EQ(ed::renamed_path("assets/sub", true, "other"), "assets/other");
    EXPECT_EQ(ed::renamed_path("a.png", false, "b"), "b.png");
    for (const char* bad : {"", "  ", ".", "..", "x/y", "x\\y", ".hidden"}) {
        EXPECT_TRUE(ed::renamed_path("assets/a.png", false, bad).empty()) << bad;
    }
}

TEST(AssetBrowserOps, DuplicateTargetCountsUp) {
    Fixture f;
    EXPECT_EQ(ed::duplicate_target(f.p.path(), "assets/a.png"), "assets/a copy.png");
    f.p.write("assets/a copy.png", "x");
    EXPECT_EQ(ed::duplicate_target(f.p.path(), "assets/a.png"), "assets/a copy 2.png");
    EXPECT_EQ(ed::duplicate_target(f.p.path(), "assets/props"), "assets/props copy");
}

TEST(AssetBrowserOps, MoveAndRenameAreOneUndoStepEach) {
    Fixture f;
    ASSERT_TRUE(ed::asset_move(f.ops, "assets/a.png", "assets/props/a.png"));
    EXPECT_EQ(f.stack.undo_count(), 1U);
    EXPECT_EQ(f.p.read("assets/props/a.png"), "png-a");
    EXPECT_TRUE(f.p.exists("assets/props/a.png.meta"));
    ASSERT_OK(f.stack.undo());
    EXPECT_EQ(f.p.read("assets/a.png"), "png-a");
    EXPECT_TRUE(f.p.exists("assets/a.png.meta"));
    EXPECT_FALSE(f.p.exists("assets/props/a.png"));
    ASSERT_OK(f.stack.redo());
    EXPECT_EQ(f.db->path_of(guid_n(1)), "assets/props/a.png");
    // A rename is a move in the same folder.
    ASSERT_TRUE(ed::asset_move(f.ops, "assets/props/a.png", ed::renamed_path("assets/props/a.png", false, "z")));
    EXPECT_TRUE(f.p.exists("assets/props/z.png.meta"));
    ASSERT_OK(f.stack.undo());
    ASSERT_OK(f.stack.undo());
    EXPECT_EQ(f.db->path_of(guid_n(1)), "assets/a.png");
}

TEST(AssetBrowserOps, AFailedMoveIsAToastAndNoUndoStep) {
    Fixture f;
    EXPECT_FALSE(ed::asset_move(f.ops, "assets/a.png", "assets/audio/theme.ogg"));
    EXPECT_EQ(f.stack.undo_count(), 0U);
    ASSERT_EQ(ed::ui::toasts().items().size(), 1U);
    EXPECT_EQ(ed::ui::toasts().items().front().kind, ed::ui::ToastKind::error);
    EXPECT_NE(ed::ui::toasts().items().front().text.find("already exists"), std::string::npos);
    EXPECT_EQ(f.p.read("assets/a.png"), "png-a");
}

TEST(AssetBrowserOps, NothingRunsWhenTheSceneIsPlayingOrThereIsNoDatabase) {
    Fixture f;
    f.ops.enabled = false;
    EXPECT_FALSE(f.ops.available());
    EXPECT_FALSE(ed::asset_move(f.ops, "assets/a.png", "assets/b.png"));
    EXPECT_FALSE(ed::asset_delete(f.ops, f.state, "assets/a.png", false));
    EXPECT_FALSE(ed::asset_duplicate(f.ops, f.state, "assets/a.png"));
    EXPECT_TRUE(f.p.exists("assets/a.png"));
    EXPECT_FALSE(ed::AssetBrowserOps{}.available());
}

TEST(AssetBrowserOps, DeleteWithoutReferrersIsUndoable) {
    Fixture f;
    ASSERT_TRUE(ed::asset_delete(f.ops, f.state, "assets/a.png", false));
    EXPECT_FALSE(f.p.exists("assets/a.png"));
    EXPECT_FALSE(f.p.exists("assets/a.png.meta"));
    EXPECT_FALSE(f.state.open_delete);
    ASSERT_OK(f.stack.undo());
    EXPECT_EQ(f.p.read("assets/a.png"), "png-a");
    EXPECT_EQ(f.db->path_of(guid_n(1)), "assets/a.png") << "the same GUID is back";
    ASSERT_OK(f.stack.redo());
    EXPECT_FALSE(f.p.exists("assets/a.png"));
}

TEST(AssetBrowserOps, DeleteRefusesWhileReferencedAndAsksBeforeForcing) {
    Fixture f;
    EXPECT_FALSE(ed::asset_delete(f.ops, f.state, "assets/audio/theme.ogg", false));
    EXPECT_TRUE(f.state.open_delete) << "the confirmation opens";
    EXPECT_EQ(f.state.delete_path, "assets/audio/theme.ogg");
    ASSERT_EQ(f.state.delete_referrers.scenes.size(), 1U);
    EXPECT_EQ(f.state.delete_referrers.scenes[0].scene, "assets/scenes/level.json");
    EXPECT_TRUE(f.p.exists("assets/audio/theme.ogg")) << "nothing deleted yet";
    EXPECT_EQ(f.stack.undo_count(), 0U);
    // "Delete anyway".
    ASSERT_TRUE(ed::asset_delete(f.ops, f.state, "assets/audio/theme.ogg", true));
    EXPECT_FALSE(f.p.exists("assets/audio/theme.ogg"));
    ASSERT_OK(f.stack.undo());
    EXPECT_TRUE(f.p.exists("assets/audio/theme.ogg.meta"));
    // A folder is refused for what outside it references inside; its own scenes do not count.
    Fixture g;
    EXPECT_FALSE(ed::asset_delete(g.ops, g.state, "assets/audio", false));
    EXPECT_TRUE(g.state.open_delete);
    Fixture h;
    EXPECT_TRUE(ed::asset_delete(h.ops, h.state, "assets/scenes", false)) << "no one references a scene";
}

TEST(AssetBrowserOps, DuplicateSelectsTheCopyAndUndoRemovesIt) {
    Fixture f;
    ASSERT_TRUE(ed::asset_duplicate(f.ops, f.state, "assets/a.png"));
    EXPECT_EQ(f.state.selected, "assets/a copy.png");
    EXPECT_TRUE(f.p.exists("assets/a copy.png.meta"));
    EXPECT_NE(f.db->guid_of("assets/a copy.png"), guid_n(1));
    ASSERT_OK(f.stack.undo());
    EXPECT_FALSE(f.p.exists("assets/a copy.png"));
    ASSERT_OK(f.stack.redo());
    EXPECT_TRUE(f.p.exists("assets/a copy.png"));
}

TEST(AssetBrowserOps, ReferencesTabListsTheSelectedAssetsReferrers) {
    Fixture f;
    f.state.selected = "assets/audio/theme.ogg";
    ed::refresh_references(f.ops, f.state, false);
    ASSERT_TRUE(f.state.refs_valid);
    ASSERT_EQ(f.state.refs.scenes.size(), 1U);
    EXPECT_NE(f.state.refs.scenes[0].sites[0].find("audio_source.clip"), std::string::npos);
    f.state.selected = "assets/a.png";
    ed::refresh_references(f.ops, f.state, false);
    EXPECT_TRUE(f.state.refs.scenes.empty());
    f.state.selected.clear();
    ed::refresh_references(f.ops, f.state, false);
    EXPECT_FALSE(f.state.refs_valid);
}

TEST(AssetBrowserOps, TheListingHidesMetaFiles) {
    Fixture f;
    const auto entries = ed::list_assets(f.p.path(), "assets", "");
    for (const auto& e : entries) EXPECT_FALSE(e.name.ends_with(".meta")) << e.name;
    EXPECT_FALSE(ed::list_assets(f.p.path(), "assets", "png").empty());
    for (const auto& e : ed::list_assets(f.p.path(), "assets", "a.png")) EXPECT_FALSE(e.name.ends_with(".meta")) << e.name;
}


// A loaded scene keeps the path it was loaded with: after an in-editor move the field is not red
// (the asset resolves by GUID), and a genuinely deleted or never-known asset is.
TEST(AssetBrowserOps, AFieldHoldingAMovedAssetsOldPathIsNotMissing) {
    Fixture f;
    const auto shared = engine::asset_db::shared_database(f.p.path());
    ASSERT_OK(engine::asset_db::refresh(*shared));
    ed::AssetBrowserOps ops;
    ops.db = shared;
    ops.undo = &f.stack;
    ops.enabled = true;
    EXPECT_FALSE(ed::ui::asset_path_missing(f.p.path(), "assets/a.png")) << "on disk";
    EXPECT_FALSE(ed::ui::asset_path_missing(f.p.path(), "")) << "an empty field is not a missing file";
    ASSERT_TRUE(ed::asset_move(ops, "assets/a.png", "assets/props/a2.png"));
    EXPECT_FALSE(ed::ui::asset_path_missing(f.p.path(), "assets/a.png")) << "moved: resolves by GUID";
    EXPECT_EQ(shared->resolve({std::nullopt, "assets/a.png"}).path, "assets/props/a2.png");
    EXPECT_TRUE(ed::ui::asset_path_missing(f.p.path(), "assets/never.png"));
    // Deleted (not just moved): the old path names nothing.
    ASSERT_TRUE(ed::asset_delete(ops, f.state, "assets/props/a2.png", false));
    EXPECT_TRUE(ed::ui::asset_path_missing(f.p.path(), "assets/a.png")) << "deleted: red";
    EXPECT_TRUE(ed::ui::asset_path_missing(f.p.path(), "assets/props/a2.png"));
    // Undo brings it back: found again, on disk at its new path.
    ASSERT_OK(f.stack.undo());
    EXPECT_FALSE(ed::ui::asset_path_missing(f.p.path(), "assets/props/a2.png"));
    EXPECT_FALSE(ed::ui::asset_path_missing(f.p.path(), "assets/a.png"));
}

} // namespace

#endif // ENGINE_EDITOR
