// Move, trash, restore and duplicate of assets (ROADMAP E2.5, docs/design/asset-db.md D7):
// a file and its .meta travel together, a failure puts everything back.

#include <filesystem>
#include <string>

#include <gtest/gtest.h>

#include "asset_db_support.hpp"
#include "engine/asset_db/asset_commands.hpp"
#include "engine/core/command_stack.hpp"
#include "support/expect_ok.hpp"

namespace {

namespace fs = std::filesystem;
using namespace engine::asset_db;
using quat::test::guid_n;
using quat::test::meta_text;

struct Fixture {
    quat::test::TempProject p{"quat_assetops"};
    AssetDatabase           db{p.path()};
    Fixture() {
        p.write("assets/a.png", "png-a");
        p.write("assets/a.png.meta", meta_text(guid_n(1), "texture"));
        p.write("assets/sub/b.wav", "wav-b");
        p.write("assets/sub/b.wav.meta", meta_text(guid_n(2), "audio"));
        p.write("assets/sub/deep/c.png", "png-c");
        p.write("assets/sub/deep/c.png.meta", meta_text(guid_n(3), "texture"));
        p.write("assets/sub.meta", meta_text(guid_n(9), "folder"));
        p.write("assets/plain.txt", "no meta");
        p.write("assets/m.gltf", R"({"buffers":[{"uri":"m.bin"}]})");
        p.write("assets/m.gltf.meta", meta_text(guid_n(4), "model"));
        p.write("assets/m.bin", "bin");
        p.write("assets/solo.gltf", R"({"asset":{"version":"2.0"}})");
        p.write("assets/solo.gltf.meta", meta_text(guid_n(5), "model"));
        scan();
    }
    void scan() { ASSERT_TRUE(db.scan(quat::test::plain_scan()).has_value()); }
    [[nodiscard]] bool has(const std::string& rel) const { return p.exists(rel); }
};

TEST(AssetOps, MovingAFileMovesItsMetaAndKeepsTheGuid) {
    Fixture f;
    auto    moved = f.db.move("assets/a.png", "assets/sub/renamed.png");
    ASSERT_TRUE(moved.has_value()) << moved.error().message;
    ASSERT_EQ(moved->size(), 1U);
    EXPECT_EQ((*moved)[0].guid, guid_n(1));
    EXPECT_EQ((*moved)[0].from, "assets/a.png");
    EXPECT_EQ((*moved)[0].to, "assets/sub/renamed.png");
    EXPECT_FALSE(f.has("assets/a.png"));
    EXPECT_FALSE(f.has("assets/a.png.meta"));
    EXPECT_EQ(f.p.read("assets/sub/renamed.png"), "png-a");
    EXPECT_NE(f.p.read("assets/sub/renamed.png.meta").find(guid_to_string(guid_n(1))), std::string::npos);
    EXPECT_EQ(f.db.path_of(guid_n(1)), "assets/sub/renamed.png") << "the index follows at once";
    EXPECT_EQ(f.db.guid_of("assets/a.png"), guid_n(1)) << "the old path still names the asset this session";
}

TEST(AssetOps, AMovedAssetIsStillFoundByItsOldPathThisSession) {
    Fixture f;
    ASSERT_OK(f.db.move("assets/a.png", "assets/sub/a.png"));
    // A scene loaded before the move still holds the old path: saving it must write the GUID.
    EXPECT_EQ(f.db.guid_of("assets/a.png"), guid_n(1));
    const auto r = f.db.resolve({std::nullopt, "assets/a.png"});
    EXPECT_EQ(r.state, Resolution::State::stale_hint);
    EXPECT_EQ(r.path, "assets/sub/a.png");
    EXPECT_EQ(r.guid, guid_n(1));
    // Moving it back makes the old path a file again, and the new one the alias.
    ASSERT_OK(f.db.move("assets/sub/a.png", "assets/a.png"));
    EXPECT_EQ(f.db.resolve({std::nullopt, "assets/a.png"}).state, Resolution::State::ok);
    // A path that was never an asset is still missing; a deleted asset's old path too.
    EXPECT_EQ(f.db.resolve({std::nullopt, "assets/never.png"}).state, Resolution::State::missing);
    ASSERT_OK(f.db.move("assets/a.png", "assets/gone.png"));
    ASSERT_OK(f.db.trash("assets/gone.png", "t9"));
    EXPECT_FALSE(f.db.guid_of("assets/a.png").has_value()) << "no asset has that GUID any more";
    EXPECT_EQ(f.db.resolve({std::nullopt, "assets/a.png"}).state, Resolution::State::missing);
}

TEST(AssetOps, AFileWithoutAMetaMovesAlone) {
    Fixture f;
    auto    moved = f.db.move("assets/plain.txt", "assets/sub/plain.txt");
    ASSERT_TRUE(moved.has_value()) << moved.error().message;
    ASSERT_EQ(moved->size(), 1U);
    EXPECT_FALSE((*moved)[0].guid.has_value());
    EXPECT_EQ(f.p.read("assets/sub/plain.txt"), "no meta");
    EXPECT_FALSE(f.has("assets/sub/plain.txt.meta"));
}

TEST(AssetOps, AFolderMovesWithEveryMetaInsideAndItsOwn) {
    Fixture f;
    auto    moved = f.db.move("assets/sub", "assets/moved");
    ASSERT_TRUE(moved.has_value()) << moved.error().message;
    EXPECT_FALSE(f.has("assets/sub"));
    EXPECT_FALSE(f.has("assets/sub.meta"));
    EXPECT_EQ(f.p.read("assets/moved/b.wav"), "wav-b");
    EXPECT_TRUE(f.has("assets/moved/b.wav.meta"));
    EXPECT_EQ(f.p.read("assets/moved/deep/c.png"), "png-c");
    EXPECT_TRUE(f.has("assets/moved/deep/c.png.meta"));
    EXPECT_TRUE(f.has("assets/moved.meta")) << "the asset folder's own meta";
    EXPECT_EQ(f.db.path_of(guid_n(2)), "assets/moved/b.wav");
    EXPECT_EQ(f.db.path_of(guid_n(3)), "assets/moved/deep/c.png");
    EXPECT_EQ(f.db.path_of(guid_n(9)), "assets/moved");
    bool saw_c = false;
    for (const auto& m : *moved) saw_c = saw_c || (m.guid == guid_n(3) && m.to == "assets/moved/deep/c.png");
    EXPECT_TRUE(saw_c);
}

TEST(AssetOps, RefusesWhatWouldBreakOrOverwrite) {
    Fixture f;
    const auto message = [&](const std::string& from, const std::string& to) {
        auto r = f.db.move(from, to);
        EXPECT_FALSE(r.has_value()) << from << " -> " << to;
        return r ? std::string() : r.error().message;
    };
    EXPECT_NE(message("assets/a.png", "assets/sub/b.wav").find("already exists"), std::string::npos);
    EXPECT_NE(message("assets/a.png", "assets/A.png").find("same path"), std::string::npos) << "a case-only rename is the same path";
    EXPECT_NE(message("assets/a.png", "assets/a.wav").find("kind"), std::string::npos);
    EXPECT_NE(message("assets/sub", "assets/sub/deep/inner").find("inside"), std::string::npos);
    EXPECT_NE(message("assets/nope.png", "assets/x.png").find("no file or folder"), std::string::npos);
    EXPECT_NE(message("assets/a.png", "../outside.png").find("to:"), std::string::npos);
    EXPECT_NE(message("assets/a.png", "other/a.png").find("asset root"), std::string::npos);
    EXPECT_NE(message("assets/a.png.meta", "assets/x.meta").find("meta"), std::string::npos);
    EXPECT_NE(message("assets/a.png", "assets/.hidden/a.png").find("hidden"), std::string::npos);
    // Nothing was touched by any of those.
    EXPECT_EQ(f.p.read("assets/a.png"), "png-a");
    EXPECT_TRUE(f.has("assets/a.png.meta"));
}

TEST(AssetOps, AGltfWithExternalFilesStaysWhereTheyAreButCanBeRenamedThere) {
    Fixture f;
    auto    away = f.db.move("assets/m.gltf", "assets/sub/m.gltf");
    ASSERT_FALSE(away.has_value());
    EXPECT_NE(away.error().message.find("m.bin"), std::string::npos) << away.error().message;
    EXPECT_OK(f.db.move("assets/m.gltf", "assets/renamed.gltf")) << "same folder: the relative URIs still resolve";
    EXPECT_OK(f.db.move("assets/solo.gltf", "assets/sub/solo.gltf")) << "no external files: free to move";
}

TEST(AssetOps, AFailureHalfwayPutsEverythingBack) {
    Fixture f;
    // The meta's target is taken by a directory: the file moves, its meta cannot.
    fs::create_directories(f.p.path() / "assets/sub/x.png.meta");
    auto r = f.db.move("assets/a.png", "assets/sub/x.png");
    ASSERT_FALSE(r.has_value());
    EXPECT_EQ(f.p.read("assets/a.png"), "png-a") << "the file is back";
    EXPECT_TRUE(f.has("assets/a.png.meta"));
    EXPECT_FALSE(f.has("assets/sub/x.png"));
    EXPECT_EQ(f.db.path_of(guid_n(1)), "assets/a.png");
}

TEST(AssetOps, TrashTakesAnAssetOutAndRestoreBringsItBack) {
    Fixture f;
    auto    gone = f.db.trash("assets/sub", "t1");
    ASSERT_TRUE(gone.has_value()) << gone.error().message;
    EXPECT_FALSE(f.has("assets/sub"));
    EXPECT_FALSE(f.has("assets/sub.meta"));
    EXPECT_TRUE(f.has(".quat/trash/t1/assets/sub/b.wav"));
    EXPECT_TRUE(f.has(".quat/trash/t1/assets/sub.meta"));
    EXPECT_FALSE(f.db.path_of(guid_n(2)).has_value()) << "out of the index";
    auto back = f.db.restore("assets/sub", "t1");
    ASSERT_TRUE(back.has_value()) << back.error().message;
    EXPECT_EQ(f.p.read("assets/sub/b.wav"), "wav-b");
    EXPECT_EQ(f.p.read("assets/sub/deep/c.png"), "png-c");
    EXPECT_TRUE(f.has("assets/sub.meta"));
    EXPECT_EQ(f.db.path_of(guid_n(3)), "assets/sub/deep/c.png") << "the same GUIDs come back";
    EXPECT_FALSE(f.has(".quat/trash/t1/assets")) << "the emptied trash folders go";
    // A single file, and restore refuses when the path is taken again.
    ASSERT_OK(f.db.trash("assets/a.png", "t2"));
    f.p.write("assets/a.png", "new");
    auto taken = f.db.restore("assets/a.png", "t2");
    ASSERT_FALSE(taken.has_value());
    EXPECT_NE(taken.error().message.find("exists again"), std::string::npos) << taken.error().message;
    EXPECT_FALSE(f.db.trash("assets/a.png", "bad id!").has_value());
    f.db.empty_trash();
    EXPECT_FALSE(f.has(".quat/trash"));
}

TEST(AssetOps, DuplicateGivesEveryCopyAFreshGuidAndKeepsTheImportSettings) {
    Fixture f;
    f.p.write("assets/t.png", "png-t");
    f.p.write("assets/t.png.meta",
              R"({"format":1,"guid":")" + guid_to_string(guid_n(20)) + R"(","kind":"texture","import":{"max_size":256}})");
    f.scan();
    auto copy = f.db.duplicate("assets/t.png", "assets/t copy.png");
    ASSERT_TRUE(copy.has_value()) << copy.error().message;
    ASSERT_EQ(copy->size(), 1U);
    const auto fresh = (*copy)[0].guid;
    ASSERT_TRUE(fresh.has_value());
    EXPECT_NE(*fresh, guid_n(20));
    EXPECT_EQ((*copy)[0].from, "assets/t.png");
    EXPECT_EQ((*copy)[0].to, "assets/t copy.png");
    EXPECT_EQ(f.p.read("assets/t copy.png"), "png-t");
    EXPECT_EQ(f.p.read("assets/t.png"), "png-t") << "the source stays";
    EXPECT_EQ(f.db.guid_of("assets/t copy.png"), fresh);
    EXPECT_EQ(f.db.guid_of("assets/t.png"), guid_n(20));
    EXPECT_NE(f.p.read("assets/t copy.png.meta").find("\"max_size\": 256"), std::string::npos);
    // A folder: every asset inside gets its own new GUID.
    auto folder = f.db.duplicate("assets/sub", "assets/sub2");
    ASSERT_TRUE(folder.has_value()) << folder.error().message;
    EXPECT_EQ(f.p.read("assets/sub2/deep/c.png"), "png-c");
    const auto b = f.db.guid_of("assets/sub2/b.wav");
    const auto c = f.db.guid_of("assets/sub2/deep/c.png");
    ASSERT_TRUE(b && c);
    EXPECT_NE(*b, guid_n(2));
    EXPECT_NE(*c, guid_n(3));
    EXPECT_NE(*b, *c);
    EXPECT_EQ(f.db.guid_of("assets/sub/b.wav"), guid_n(2)) << "the originals keep theirs";
    // No overwriting, no other kind.
    EXPECT_FALSE(f.db.duplicate("assets/t.png", "assets/a.png").has_value());
    EXPECT_FALSE(f.db.duplicate("assets/t.png", "assets/t2.wav").has_value());
    EXPECT_FALSE(f.db.duplicate("assets/sub", "assets/sub/inner").has_value());
}

// The commands the editor and the remote methods run on the CommandStack: one
// undo step each, restoring the project exactly.
struct Undoable {
    Fixture                        f;
    engine::core::CommandStack     stack;
    std::shared_ptr<AssetDatabase> db = std::make_shared<AssetDatabase>(f.p.path());
    Undoable() { EXPECT_TRUE(db->scan(quat::test::plain_scan()).has_value()); }
};

TEST(AssetOpsUndo, MoveAndRenameUndoAndRedo) {
    Undoable u;
    ASSERT_OK(u.stack.execute(make_move_command(u.db, "assets/a.png", "assets/sub/b2.png")));
    EXPECT_EQ(u.stack.undo_label(), "Move a.png") << "a different folder is a move";
    EXPECT_EQ(u.db->path_of(guid_n(1)), "assets/sub/b2.png");
    ASSERT_OK(u.stack.undo());
    EXPECT_EQ(u.f.p.read("assets/a.png"), "png-a");
    EXPECT_TRUE(u.f.has("assets/a.png.meta"));
    EXPECT_FALSE(u.f.has("assets/sub/b2.png"));
    EXPECT_EQ(u.db->path_of(guid_n(1)), "assets/a.png");
    ASSERT_OK(u.stack.redo());
    EXPECT_EQ(u.db->path_of(guid_n(1)), "assets/sub/b2.png");
    ASSERT_OK(u.stack.execute(make_move_command(u.db, "assets/sub/b2.png", "assets/sub/b3.png")));
    EXPECT_EQ(u.stack.undo_label(), "Rename b2.png") << "the same folder is a rename";
    ASSERT_OK(u.stack.undo());
    ASSERT_OK(u.stack.undo());
    EXPECT_EQ(u.db->path_of(guid_n(1)), "assets/a.png");
}

TEST(AssetOpsUndo, AFailingMoveIsNotRecorded) {
    Undoable u;
    EXPECT_FALSE(u.stack.execute(make_move_command(u.db, "assets/a.png", "assets/sub/b.wav")).has_value());
    EXPECT_EQ(u.stack.undo_count(), 0U);
    EXPECT_EQ(u.f.p.read("assets/a.png"), "png-a");
}

TEST(AssetOpsUndo, DeleteUndoesWithTheSameGuidsAndTheMetas) {
    Undoable u;
    ASSERT_OK(u.stack.execute(make_delete_command(u.db, "assets/sub")));
    EXPECT_EQ(u.stack.undo_label(), "Delete sub");
    EXPECT_FALSE(u.f.has("assets/sub"));
    EXPECT_FALSE(u.db->path_of(guid_n(2)).has_value());
    ASSERT_OK(u.stack.undo());
    EXPECT_EQ(u.f.p.read("assets/sub/b.wav"), "wav-b");
    EXPECT_TRUE(u.f.has("assets/sub.meta"));
    EXPECT_EQ(u.db->path_of(guid_n(3)), "assets/sub/deep/c.png");
    ASSERT_OK(u.stack.redo());
    EXPECT_FALSE(u.f.has("assets/sub"));
    ASSERT_OK(u.stack.undo());
    EXPECT_EQ(u.db->path_of(guid_n(2)), "assets/sub/b.wav");
}

TEST(AssetOpsUndo, DuplicateUndoRemovesTheCopyAndRedoBringsTheSameOneBack) {
    Undoable u;
    ASSERT_OK(u.stack.execute(make_duplicate_command(u.db, "assets/a.png", "assets/a copy.png")));
    const auto first = u.db->guid_of("assets/a copy.png");
    ASSERT_TRUE(first.has_value());
    EXPECT_NE(*first, guid_n(1));
    ASSERT_OK(u.stack.undo());
    EXPECT_FALSE(u.f.has("assets/a copy.png"));
    EXPECT_FALSE(u.f.has("assets/a copy.png.meta"));
    EXPECT_FALSE(u.db->guid_of("assets/a copy.png").has_value());
    EXPECT_EQ(u.db->path_of(guid_n(1)), "assets/a.png") << "the original is untouched";
    ASSERT_OK(u.stack.redo());
    EXPECT_EQ(u.db->guid_of("assets/a copy.png"), first) << "a redo restores the copy, GUID and all";
}

TEST(AssetOpsUndo, TrashIdsDoNotRepeat) {
    EXPECT_NE(new_trash_id(), new_trash_id());
}

} // namespace
