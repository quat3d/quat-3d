// AssetDatabase::scan and friends (ROADMAP E2.1): the index a tree produces,
// what a scan reports about bad metas, duplicate GUIDs, moves and case
// collisions, mint, resolve and the cache.

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>

#include <gtest/gtest.h>

#include "asset_db_support.hpp"
#include "engine/asset_db/asset_database.hpp"
#include "engine/asset_db/meta_layout.hpp"
#include "support/expect_ok.hpp"
#include "support/temp_project.hpp"

namespace {

namespace fs = std::filesystem;
using namespace engine::asset_db;
using engine::asset::AssetKind;
using quat::test::age_files;
using quat::test::counting_guids;
using quat::test::guid_n;
using quat::test::meta_text;
using quat::test::plain_scan;
using quat::test::TempProject;

[[nodiscard]] bool has_diagnostic(const Index& index, Diagnostic::Severity severity, std::string_view path,
                                  std::string_view needle) {
    return std::any_of(index.diagnostics().begin(), index.diagnostics().end(), [&](const Diagnostic& d) {
        return d.severity == severity && d.path == path && d.message.find(needle) != std::string::npos;
    });
}

// A small project: two managed assets, one without a meta, noise that is no asset.
void lay_out(const TempProject& p) {
    p.write("assets/a.png", "png");
    p.write("assets/a.png.meta", meta_text(guid_n(1), "texture"));
    p.write("assets/meshes/b.glb", "glb");
    p.write("assets/meshes/b.glb.meta", meta_text(guid_n(2), "model"));
    p.write("assets/c.png", "png"); // no meta yet
    p.write("assets/notes.xyz", "?"); // not an asset kind
    p.write("assets/.hidden/h.png", "png");
    p.write("assets/.hidden/h.png.meta", meta_text(guid_n(9), "texture"));
}

TEST(AssetDatabase, ScansMetasIntoAnIndexAndSkipsWhatIsNoAsset) {
    TempProject p("quat_adb_scan");
    lay_out(p);
    AssetDatabase db(p.path());
    EXPECT_EQ(db.snapshot()->size(), 0U) << "empty before the first scan";
    auto stats = db.scan(plain_scan());
    ASSERT_OK(stats);
    const auto index = db.snapshot();
    ASSERT_EQ(index->size(), 2U);
    EXPECT_EQ(index->entries()[0].path, "assets/a.png");
    EXPECT_EQ(index->entries()[1].path, "assets/meshes/b.glb");
    EXPECT_EQ(db.guid_of("assets/a.png"), guid_n(1));
    EXPECT_EQ(db.path_of(guid_n(2)), "assets/meshes/b.glb");
    EXPECT_EQ(db.guid_of("assets\\meshes\\b.glb"), guid_n(2)) << "backslashes are separators";
    EXPECT_FALSE(db.guid_of("assets/.hidden/h.png").has_value());
    EXPECT_EQ(index->unmanaged(), std::vector<std::string>({"assets/c.png"}));
    EXPECT_EQ(index->errors(), 0U);
    EXPECT_EQ(stats->metas_read, 2U);
}

TEST(AssetDatabase, SnapshotsAreImmutableAndSwapped) {
    TempProject p("quat_adb_snap");
    lay_out(p);
    AssetDatabase db(p.path());
    ASSERT_OK(db.scan(plain_scan()));
    const auto before = db.snapshot();
    p.write("assets/d.png", "png");
    p.write("assets/d.png.meta", meta_text(guid_n(4), "texture"));
    ASSERT_OK(db.scan(plain_scan()));
    EXPECT_EQ(before->size(), 2U) << "a held snapshot never changes";
    EXPECT_EQ(db.snapshot()->size(), 3U);
}

TEST(AssetDatabase, MalformedMetasAreDiagnosedAndLeftOut) {
    TempProject p("quat_adb_bad");
    lay_out(p);
    const std::string good = meta_text(guid_n(3), "texture");
    p.write("assets/trunc.png", "x");
    p.write("assets/trunc.png.meta", good.substr(0, good.size() / 2));
    p.write("assets/badguid.png", "x");
    p.write("assets/badguid.png.meta", R"({"format":1,"guid":"nope","kind":"texture"})");
    p.write("assets/unknown.png", "x");
    p.write("assets/unknown.png.meta", R"({"format":1,"guid":"00000000000000000000000000000007","kind":"texture","extra":1})");
    p.write("assets/wrongkind.png", "x");
    p.write("assets/wrongkind.png.meta", meta_text(guid_n(8), "audio"));
    p.write("assets/huge.png", "x");
    p.write("assets/huge.png.meta", std::string(k_meta_max_bytes + 1, ' '));
    p.write("assets/newer.png", "x");
    p.write("assets/newer.png.meta", R"({"format":2,"guid":"00000000000000000000000000000006","kind":"texture"})");

    AssetDatabase db(p.path());
    ASSERT_OK(db.scan(plain_scan()));
    const auto index = db.snapshot();
    EXPECT_EQ(index->size(), 2U) << "only the two good metas are indexed";
    EXPECT_EQ(index->errors(), 6U);
    EXPECT_TRUE(has_diagnostic(*index, Diagnostic::Severity::error, "assets/trunc.png.meta", "JSON"));
    EXPECT_TRUE(has_diagnostic(*index, Diagnostic::Severity::error, "assets/badguid.png.meta", "guid"));
    EXPECT_TRUE(has_diagnostic(*index, Diagnostic::Severity::error, "assets/unknown.png.meta", "extra"));
    EXPECT_TRUE(has_diagnostic(*index, Diagnostic::Severity::error, "assets/wrongkind.png.meta", "does not match"));
    EXPECT_TRUE(has_diagnostic(*index, Diagnostic::Severity::error, "assets/huge.png.meta", "larger"));
    EXPECT_TRUE(has_diagnostic(*index, Diagnostic::Severity::error, "assets/newer.png.meta", "newer"));
    // A bad meta is never overwritten by minting: the user fixes or deletes it.
    EXPECT_FALSE(db.mint("assets/trunc.png").has_value());
    EXPECT_EQ(p.read("assets/trunc.png.meta"), good.substr(0, good.size() / 2));
}

TEST(AssetDatabase, MetaThatLinksOutOfTheRootIsRefused) {
    TempProject outside("quat_adb_outside");
    outside.write("elsewhere.meta", meta_text(guid_n(5), "texture"));
    TempProject p("quat_adb_link");
    lay_out(p);
    p.write("assets/linked.png", "x");
    std::error_code ec;
    fs::create_symlink(outside.path() / "elsewhere.meta", p.path() / "assets" / "linked.png.meta", ec);
    if (ec) GTEST_SKIP() << "cannot create symlinks here: " << ec.message();
    AssetDatabase db(p.path());
    ASSERT_OK(db.scan(plain_scan()));
    const auto index = db.snapshot();
    EXPECT_EQ(index->size(), 2U);
    EXPECT_TRUE(has_diagnostic(*index, Diagnostic::Severity::error, "assets/linked.png.meta", "leaves the project"));
    EXPECT_FALSE(db.guid_of("assets/linked.png").has_value());
}

TEST(AssetDatabase, CopiedFileGetsAFreshGuidDeterministically) {
    TempProject p("quat_adb_copy");
    lay_out(p);
    AssetDatabase db(p.path());
    ASSERT_OK(db.scan(plain_scan()));
    // A copy of a.png with its meta: the same GUID twice.
    p.write("assets/copy/a.png", "png");
    p.write("assets/copy/a.png.meta", p.read("assets/a.png.meta"));
    auto repair = plain_scan(counting_guids(100));
    repair.duplicates = DuplicateRepair::on_disk;
    auto stats = db.scan(repair);
    ASSERT_OK(stats);
    EXPECT_EQ(stats->repaired, 1U);
    const auto index = db.snapshot();
    EXPECT_EQ(db.guid_of("assets/a.png"), guid_n(1)) << "the original path (earlier in path order) keeps it";
    EXPECT_EQ(db.guid_of("assets/copy/a.png"), (Guid{0, 100}));
    EXPECT_EQ(index->size(), 3U);
    EXPECT_TRUE(has_diagnostic(*index, Diagnostic::Severity::warning, "assets/copy/a.png.meta", "copied meta"));
    // The new GUID is on disk: a second scan, from a fresh database, agrees and repairs nothing.
    AssetDatabase again(p.path());
    auto          second = again.scan(plain_scan(counting_guids(500)));
    ASSERT_OK(second);
    EXPECT_EQ(second->repaired, 0U);
    EXPECT_EQ(again.snapshot()->content_hash(), index->content_hash());
}

TEST(AssetDatabase, DuplicateWinnerIsTheAssetAtItsCachedPath) {
    TempProject p("quat_adb_dupcache");
    p.write("assets/z.png", "png");
    p.write("assets/z.png.meta", meta_text(guid_n(1), "texture"));
    AssetDatabase db(p.path());
    ASSERT_OK(db.scan(plain_scan()));
    age_files(p.path());
    ASSERT_OK(db.scan(plain_scan())); // the cache now records z.png <-> guid 1
    // The copy sorts before the original ("a" < "z").
    p.write("assets/a.png", "png");
    p.write("assets/a.png.meta", p.read("assets/z.png.meta"));
    {
        AssetDatabase warm(p.path());
        auto          repair = plain_scan(counting_guids(200));
        repair.duplicates = DuplicateRepair::on_disk;
        ASSERT_OK(warm.scan(repair));
        EXPECT_EQ(warm.guid_of("assets/z.png"), guid_n(1)) << "the cached owner keeps the GUID";
        EXPECT_EQ(warm.guid_of("assets/a.png"), (Guid{0, 200}));
    }
    // Without a cache the earliest path wins instead (and the loser is rewritten on disk).
    TempProject q("quat_adb_dupnocache");
    q.write("assets/z.png", "png");
    q.write("assets/z.png.meta", meta_text(guid_n(1), "texture"));
    q.write("assets/a.png", "png");
    q.write("assets/a.png.meta", meta_text(guid_n(1), "texture"));
    AssetDatabase cold(q.path());
    auto          opts = plain_scan(counting_guids(300));
    opts.use_cache = false;
    opts.duplicates = DuplicateRepair::on_disk;
    ASSERT_OK(cold.scan(opts));
    EXPECT_EQ(cold.guid_of("assets/a.png"), guid_n(1));
    EXPECT_EQ(cold.guid_of("assets/z.png"), (Guid{0, 300}));
}

TEST(AssetDatabase, UnrepairedDuplicateIsLeftOutWithAnError) {
    TempProject p("quat_adb_norepair");
    p.write("assets/a.png", "png");
    p.write("assets/a.png.meta", meta_text(guid_n(1), "texture"));
    p.write("assets/b.png", "png");
    p.write("assets/b.png.meta", meta_text(guid_n(1), "texture"));
    AssetDatabase db(p.path());
    auto          opts = plain_scan();
    opts.duplicates = DuplicateRepair::none;
    ASSERT_OK(db.scan(opts));
    EXPECT_EQ(db.snapshot()->size(), 1U);
    EXPECT_TRUE(has_diagnostic(*db.snapshot(), Diagnostic::Severity::error, "assets/b.png.meta", "also used by 'assets/a.png'"));
    EXPECT_EQ(p.read("assets/b.png.meta"), meta_text(guid_n(1), "texture")) << "nothing was rewritten";
}

TEST(AssetDatabase, ScansThatMayNotWriteReportACopyUnderAProvisionalGuid) {
    TempProject p("quat_adb_inmem");
    lay_out(p);
    p.write("assets/copy/a.png", "png");
    p.write("assets/copy/a.png.meta", p.read("assets/a.png.meta"));
    const std::string before_a = p.read("assets/a.png.meta");
    AssetDatabase     db(p.path());
    auto              opts = plain_scan();
    opts.write_cache = false;
    ASSERT_OK(db.scan(opts));
    const auto first = db.snapshot();
    const IndexEntry* copy = first->find_path("assets/copy/a.png");
    ASSERT_NE(copy, nullptr);
    EXPECT_TRUE(copy->provisional);
    EXPECT_NE(copy->guid, guid_n(1));
    EXPECT_EQ(db.guid_of("assets/a.png"), guid_n(1));
    EXPECT_TRUE(has_diagnostic(*first, Diagnostic::Severity::warning, "assets/copy/a.png.meta", "not stored"));
    // Nothing was written: both metas as they were, no cache, and a second scan agrees.
    EXPECT_EQ(p.read("assets/a.png.meta"), before_a);
    EXPECT_EQ(p.read("assets/copy/a.png.meta"), before_a);
    EXPECT_FALSE(p.exists(".quat"));
    ASSERT_OK(db.scan(opts));
    EXPECT_EQ(db.snapshot()->content_hash(), first->content_hash()) << "the stand-in is deterministic";
    // asset_mint on the copy stores a fresh GUID, and the index follows.
    auto minted = db.mint("assets/copy/a.png", counting_guids(900));
    ASSERT_OK(minted);
    EXPECT_EQ(*minted, (Guid{0, 900}));
    EXPECT_NE(p.read("assets/copy/a.png.meta"), before_a);
    EXPECT_EQ(p.read("assets/a.png.meta"), before_a);
    EXPECT_FALSE(db.snapshot()->find_path("assets/copy/a.png")->provisional);
    EXPECT_EQ(db.guid_of("assets/copy/a.png"), (Guid{0, 900}));
}

TEST(AssetDatabase, MovedFileKeepsItsGuid) {
    TempProject p("quat_adb_move");
    lay_out(p);
    AssetDatabase db(p.path());
    ASSERT_OK(db.scan(plain_scan()));
    fs::create_directories(p.path() / "assets" / "props");
    fs::rename(p.path() / "assets/meshes/b.glb", p.path() / "assets/props/b.glb");
    fs::rename(p.path() / "assets/meshes/b.glb.meta", p.path() / "assets/props/b.glb.meta");
    ASSERT_OK(db.scan(plain_scan()));
    EXPECT_EQ(db.path_of(guid_n(2)), "assets/props/b.glb");
    EXPECT_FALSE(db.guid_of("assets/meshes/b.glb").has_value());
    EXPECT_EQ(db.snapshot()->errors(), 0U);
    // The old path as a hint on a reference with the GUID: found, but the hint is stale.
    const Resolution r = db.resolve({guid_n(2), "assets/meshes/b.glb"});
    EXPECT_EQ(r.state, Resolution::State::stale_hint);
    EXPECT_EQ(r.path, "assets/props/b.glb");
}

TEST(AssetDatabase, FileMovedWithoutItsMetaIsAnOrphanAndAnUnmanagedFile) {
    TempProject p("quat_adb_orphan");
    lay_out(p);
    AssetDatabase db(p.path());
    ASSERT_OK(db.scan(plain_scan()));
    fs::rename(p.path() / "assets/a.png", p.path() / "assets/a2.png");
    ASSERT_OK(db.scan(plain_scan()));
    const auto index = db.snapshot();
    EXPECT_FALSE(db.path_of(guid_n(1)).has_value());
    EXPECT_TRUE(index->is_unmanaged("assets/a2.png"));
    EXPECT_TRUE(has_diagnostic(*index, Diagnostic::Severity::warning, "assets/a.png.meta", "without its file"));
}

TEST(AssetDatabase, CaseOnlyPathCollisionIsRejected) {
    TempProject p("quat_adb_case");
    p.write("assets/Tex.png", "A");
    p.write("assets/tex.png", "b");
    std::size_t count = 0;
    for (const auto& e : fs::directory_iterator(p.path() / "assets")) count += e.is_regular_file() ? 1 : 0;
    if (count != 2) GTEST_SKIP() << "a case-insensitive volume holds one of the two files";
    p.write("assets/Tex.png.meta", meta_text(guid_n(1), "texture"));
    p.write("assets/tex.png.meta", meta_text(guid_n(2), "texture"));
    AssetDatabase db(p.path());
    ASSERT_OK(db.scan(plain_scan()));
    const auto index = db.snapshot();
    ASSERT_EQ(index->size(), 1U);
    EXPECT_EQ(index->entries()[0].path, "assets/Tex.png") << "byte order decides which keeps the name";
    EXPECT_TRUE(has_diagnostic(*index, Diagnostic::Severity::error, "assets/tex.png", "only in case"));
    EXPECT_NE(index->find_path("assets/TEX.PNG"), nullptr) << "lookups fold case";
    EXPECT_TRUE(index->is_collision("assets/tex.png"));
    EXPECT_FALSE(index->is_collision("assets/Tex.png"));
    EXPECT_FALSE(has_diagnostic(*index, Diagnostic::Severity::warning, "assets/tex.png.meta", "without its file"))
        << "the rejected path still has its file: not an orphan";
    auto minted = db.mint("assets/tex.png");
    ASSERT_FALSE(minted.has_value()) << "not the winner's GUID";
    EXPECT_NE(minted.error().message.find("only in case"), std::string::npos) << minted.error().message;
}

TEST(AssetDatabase, FoldersAreAssetsOnlyWhenTheyCarryAMeta) {
    TempProject p("quat_adb_folder");
    p.write("assets/terrain/grass/albedo.png", "png");
    p.write("assets/terrain/grass.meta", meta_text(guid_n(1), "folder"));
    p.write("assets/terrain/rock/albedo.png", "png"); // organisational folder: no meta
    AssetDatabase db(p.path());
    ASSERT_OK(db.scan(plain_scan()));
    const auto index = db.snapshot();
    ASSERT_EQ(index->size(), 1U);
    EXPECT_EQ(index->entries()[0].path, "assets/terrain/grass");
    EXPECT_TRUE(index->entries()[0].type.folder);
    EXPECT_TRUE(index->is_unmanaged("assets/terrain/grass/albedo.png"));
    EXPECT_FALSE(has_diagnostic(*index, Diagnostic::Severity::warning, "assets/terrain/grass.meta", "without its file"));
    // A folder meta that claims a file kind is the wrong type.
    p.write("assets/terrain/rock.meta", meta_text(guid_n(2), "texture"));
    ASSERT_OK(db.scan(plain_scan()));
    EXPECT_TRUE(has_diagnostic(*db.snapshot(), Diagnostic::Severity::error, "assets/terrain/rock.meta", "does not match"));
}

TEST(AssetDatabase, MintWritesAMetaAndIsIdempotent) {
    TempProject p("quat_adb_mint");
    lay_out(p);
    AssetDatabase db(p.path());
    ASSERT_OK(db.scan(plain_scan()));
    auto g = db.mint("assets/c.png", counting_guids(40));
    ASSERT_OK(g);
    EXPECT_EQ(*g, (Guid{0, 40}));
    EXPECT_TRUE(p.exists("assets/c.png.meta"));
    EXPECT_NE(p.read("assets/c.png.meta").find(guid_to_string(*g)), std::string::npos);
    EXPECT_EQ(db.guid_of("assets/c.png"), *g);
    EXPECT_FALSE(db.snapshot()->is_unmanaged("assets/c.png"));
    auto again = db.mint("assets/c.png", counting_guids(41));
    ASSERT_OK(again);
    EXPECT_EQ(*again, *g);
    // A fresh scan of the disk agrees.
    AssetDatabase fresh(p.path());
    ASSERT_OK(fresh.scan(plain_scan()));
    EXPECT_EQ(fresh.guid_of("assets/c.png"), *g);

    EXPECT_FALSE(db.mint("assets/notes.xyz").has_value()) << "not an asset kind";
    EXPECT_FALSE(db.mint("assets/missing.png").has_value());
    EXPECT_FALSE(db.mint("assets/.hidden/h.png").has_value());
    EXPECT_FALSE(db.mint("../outside.png").has_value());
    EXPECT_FALSE(db.mint("elsewhere/x.png").has_value()) << "outside the asset roots";
    EXPECT_FALSE(db.mint("assets/a.png.meta").has_value());
    p.write("assets/folder/inner.png", "png");
    auto folder = db.mint("assets/folder", counting_guids(60));
    ASSERT_OK(folder);
    EXPECT_NE(p.read("assets/folder.meta").find("\"kind\": \"folder\""), std::string::npos);
}

TEST(AssetDatabase, ScanCanMintEveryMissingMeta) {
    TempProject p("quat_adb_mintall");
    lay_out(p);
    AssetDatabase db(p.path());
    auto          opts = plain_scan(counting_guids(10));
    opts.mint_missing = true;
    auto stats = db.scan(opts);
    ASSERT_OK(stats);
    EXPECT_EQ(stats->minted, 1U);
    EXPECT_EQ(db.snapshot()->size(), 3U);
    EXPECT_TRUE(db.snapshot()->unmanaged().empty());
    EXPECT_TRUE(p.exists("assets/c.png.meta"));
}

TEST(AssetDatabase, ResolveFollowsTheGuidThenTheHint) {
    TempProject p("quat_adb_resolve");
    lay_out(p);
    AssetDatabase db(p.path());
    ASSERT_OK(db.scan(plain_scan()));
    const auto ok_guid = db.resolve({guid_n(1), "assets/a.png"});
    EXPECT_EQ(ok_guid.state, Resolution::State::ok);
    EXPECT_TRUE(ok_guid.managed);
    EXPECT_EQ(db.resolve({guid_n(1), {}}).state, Resolution::State::ok);
    EXPECT_EQ(db.resolve({guid_n(1), "ASSETS\\A.PNG"}).state, Resolution::State::ok) << "the hint is compared as a path";
    const auto stale = db.resolve({guid_n(1), "assets/old/a.png"});
    EXPECT_EQ(stale.state, Resolution::State::stale_hint);
    EXPECT_EQ(stale.path, "assets/a.png");
    // Path only: ok. Unknown GUID with a good hint: adopt the file's GUID, stale.
    const auto by_path = db.resolve({std::nullopt, "assets/meshes/b.glb"});
    EXPECT_EQ(by_path.state, Resolution::State::ok);
    EXPECT_EQ(by_path.guid, guid_n(2));
    const auto adopted = db.resolve({guid_n(77), "assets/meshes/b.glb"});
    EXPECT_EQ(adopted.state, Resolution::State::stale_hint);
    EXPECT_EQ(adopted.guid, guid_n(2));
    // A file with no meta is usable by path; unknown everything is missing.
    const auto bare = db.resolve({std::nullopt, "assets/c.png"});
    EXPECT_EQ(bare.state, Resolution::State::ok);
    EXPECT_FALSE(bare.managed);
    EXPECT_FALSE(bare.guid.has_value());
    const auto gone = db.resolve({guid_n(77), "assets/gone.png"});
    EXPECT_EQ(gone.state, Resolution::State::missing);
    EXPECT_EQ(gone.guid, guid_n(77));
    EXPECT_EQ(gone.path, "assets/gone.png");
    EXPECT_EQ(db.resolve({std::nullopt, "../x"}).state, Resolution::State::missing);
}

TEST(AssetDatabase, ReadMetaReturnsImportSettings) {
    TempProject p("quat_adb_import");
    p.write("assets/m.glb", "glb");
    p.write("assets/m.glb.meta",
            R"({"format":1,"guid":"000000000000a5a50000000000000001","kind":"model","import":{"lods":3}})");
    AssetDatabase db(p.path());
    ASSERT_OK(db.scan(plain_scan()));
    const IndexEntry* e = db.snapshot()->find_path("assets/m.glb");
    ASSERT_NE(e, nullptr);
    auto meta = db.read_meta(*e);
    ASSERT_OK(meta);
    EXPECT_EQ(meta->import["lods"], 3);
}

TEST(AssetDatabase, MovedFolderKeepsItsFilesAndFolderGuids) {
    TempProject p("quat_adb_movedir");
    p.write("assets/terrain/grass/albedo.png", "png");
    p.write("assets/terrain/grass/albedo.png.meta", meta_text(guid_n(2), "texture"));
    p.write("assets/terrain/grass.meta", meta_text(guid_n(1), "folder"));
    AssetDatabase db(p.path());
    ASSERT_OK(db.scan(plain_scan()));
    ASSERT_EQ(db.snapshot()->size(), 2U);
    fs::create_directories(p.path() / "assets" / "mods" / "alpha");
    fs::rename(p.path() / "assets/terrain/grass", p.path() / "assets/mods/alpha/grass");
    fs::rename(p.path() / "assets/terrain/grass.meta", p.path() / "assets/mods/alpha/grass.meta");
    ASSERT_OK(db.scan(plain_scan()));
    EXPECT_EQ(db.path_of(guid_n(1)), "assets/mods/alpha/grass");
    EXPECT_EQ(db.path_of(guid_n(2)), "assets/mods/alpha/grass/albedo.png");
    EXPECT_EQ(db.snapshot()->errors(), 0U);
    EXPECT_FALSE(db.guid_of("assets/terrain/grass").has_value());
}

TEST(AssetDatabase, LinksLeavingTheProjectAreNeverAssets) {
    TempProject outside("quat_adb_outside2");
    outside.write("tex.png", "png");
    outside.write("dir/inner.png", "png");
    TempProject p("quat_adb_links");
    lay_out(p);
    std::error_code ec;
    fs::create_symlink(outside.path() / "tex.png", p.path() / "assets" / "out.png", ec);
    if (ec) GTEST_SKIP() << "cannot create symlinks here: " << ec.message();
    p.write("assets/out.png.meta", meta_text(guid_n(5), "texture"));
    fs::create_directory_symlink(outside.path() / "dir", p.path() / "assets" / "outdir", ec);
    if (ec) GTEST_SKIP() << "cannot create directory symlinks here: " << ec.message();
    p.write("assets/outdir.meta", meta_text(guid_n(6), "folder"));
    AssetDatabase db(p.path());
    ASSERT_OK(db.scan(plain_scan()));
    const auto index = db.snapshot();
    EXPECT_EQ(index->size(), 2U) << "only the two real assets";
    EXPECT_EQ(index->find_path("assets/out.png"), nullptr);
    EXPECT_EQ(index->find_path("assets/outdir"), nullptr);
    EXPECT_EQ(index->find_path("assets/outdir/inner.png"), nullptr);
    EXPECT_FALSE(index->is_unmanaged("assets/outdir/inner.png"));
}

TEST(AssetDatabase, VeryLargeMetaIsRefusedAtTheDefaultCap) {
    TempProject p("quat_adb_big");
    lay_out(p);
    p.write("assets/big.png", "png");
    p.write("assets/big.png.meta", std::string(1U << 20U, ' ')); // 1 MiB of whitespace
    AssetDatabase db(p.path());
    ASSERT_OK(db.scan(plain_scan()));
    EXPECT_TRUE(has_diagnostic(*db.snapshot(), Diagnostic::Severity::error, "assets/big.png.meta", "larger than"));
    EXPECT_EQ(db.snapshot()->size(), 2U);
}

// ---- The cache ---------------------------------------------------------------------

TEST(AssetDatabaseCache, WarmScanParsesNothingUnchanged) {
    TempProject p("quat_adb_cache");
    lay_out(p);
    age_files(p.path());
    AssetDatabase cold(p.path());
    auto          first = cold.scan(plain_scan());
    ASSERT_OK(first);
    EXPECT_EQ(first->metas_read, 2U);
    EXPECT_EQ(first->metas_cached, 0U);
    ASSERT_TRUE(p.exists(".quat/assetdb.cache"));

    AssetDatabase warm(p.path());
    auto          second = warm.scan(plain_scan());
    ASSERT_OK(second);
    EXPECT_EQ(second->metas_read, 0U);
    EXPECT_EQ(second->metas_cached, 2U);
    EXPECT_EQ(warm.snapshot()->content_hash(), cold.snapshot()->content_hash());

    // One meta changes (the GUID, same size, a different mtime): only it is re-read.
    p.write("assets/a.png.meta", meta_text(guid_n(3), "texture"));
    fs::last_write_time(p.path() / "assets/a.png.meta", fs::file_time_type::clock::now() - std::chrono::minutes(30));
    AssetDatabase third(p.path());
    auto          stats = third.scan(plain_scan());
    ASSERT_OK(stats);
    EXPECT_EQ(stats->metas_read, 1U);
    EXPECT_EQ(stats->metas_cached, 1U);
    EXPECT_EQ(third.guid_of("assets/a.png"), guid_n(3));
}

TEST(AssetDatabaseCache, RecentlyWrittenMetasAreNotTrusted) {
    TempProject p("quat_adb_racy");
    lay_out(p); // written just now: within the clock-granularity window
    AssetDatabase a(p.path());
    ASSERT_OK(a.scan(plain_scan()));
    AssetDatabase b(p.path());
    auto          stats = b.scan(plain_scan());
    ASSERT_OK(stats);
    EXPECT_EQ(stats->metas_read, 2U);
}

TEST(AssetDatabaseCache, CorruptOrMissingCacheIsJustAColdScan) {
    TempProject p("quat_adb_corrupt");
    lay_out(p);
    age_files(p.path());
    AssetDatabase a(p.path());
    ASSERT_OK(a.scan(plain_scan()));
    const std::uint64_t expected = a.snapshot()->content_hash();
    std::string         cache = p.read(".quat/assetdb.cache");
    for (const std::string& broken :
         {cache.substr(0, cache.size() / 2), std::string("garbage"), std::string(),
          cache.substr(0, 25) + "X" + cache.substr(26)}) {
        p.write(".quat/assetdb.cache", broken);
        AssetDatabase db(p.path());
        auto          stats = db.scan(plain_scan());
        ASSERT_OK(stats);
        EXPECT_EQ(stats->metas_cached, 0U);
        EXPECT_EQ(db.snapshot()->content_hash(), expected);
    }
    fs::remove(p.path() / ".quat/assetdb.cache");
    AssetDatabase db(p.path());
    ASSERT_OK(db.scan(plain_scan()));
    EXPECT_EQ(db.snapshot()->content_hash(), expected);
}

TEST(AssetDatabaseCache, NoCacheIsWrittenForAProjectWithoutAssets) {
    TempProject p("quat_adb_nocache");
    p.write("assets/readme.xyz", "-");
    AssetDatabase db(p.path());
    ASSERT_OK(db.scan(plain_scan()));
    EXPECT_FALSE(p.exists(".quat"));
}

// ---- Golden ---------------------------------------------------------------------------

TEST(AssetDatabaseGolden, IndexOfAFixedTreeHasAFixedHash) {
    TempProject p("quat_adb_golden");
    p.write("assets/textures/albedo.png", "1");
    p.write("assets/textures/normal.PNG", "2");
    p.write("assets/meshes/crate.glb", "3");
    p.write("assets/audio/shot.wav", "4");
    p.write("assets/data/units.json", "{}");
    p.write("assets/terrain/grass/albedo.png", "5");
    p.write("assets/terrain/grass.meta", meta_text(Guid{0x1111111111111111ULL, 1}, "folder"));
    p.write("scenes/level1.json", "{}");
    AssetDatabase db(p.path());
    auto          opts = plain_scan(counting_guids(1));
    opts.mint_missing = true;
    ASSERT_OK(db.scan(opts));
    const auto index = db.snapshot();
    ASSERT_EQ(index->size(), 8U);
    EXPECT_EQ(index->entries().front().path, "assets/audio/shot.wav");
    EXPECT_EQ(index->content_hash(), 0x000b0ffba2ed542fULL) << "golden: update only when the index format changes on purpose";
}

} // namespace
