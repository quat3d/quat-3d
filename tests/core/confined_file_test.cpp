// core::read_confined / write_confined (#385): the file opened is the one
// confined. A directory swapped for a symlink between the steps of the walk
// (the check-then-use race of confine_to_root + open) cannot redirect a read
// or a write outside the root; links that stay inside keep working.

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include <gtest/gtest.h>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winioctl.h>
#endif

#include "core/confined_file_internal.hpp"
#if defined(_WIN32)
#include "core/confined_file_win32.hpp"
#endif
#include "engine/core/confined_file.hpp"
#include "engine/core/path_confine.hpp"
#include "engine/core/utf8_path.hpp"
#include "support/expect_ok.hpp"
#include "support/temp_project.hpp"

namespace {

namespace fs = std::filesystem;
using engine::core::ConfinedError;
using engine::core::read_confined;
using engine::core::write_confined;
using Kind = ConfinedError::Kind;

constexpr std::uint64_t k_limit = 1U << 20;

void put(const fs::path& file, std::string_view text) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
}

[[nodiscard]] std::string slurp(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

[[nodiscard]] std::string text(const std::vector<std::byte>& bytes) {
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

[[nodiscard]] std::span<const std::byte> bytes_of(std::string_view s) {
    return {reinterpret_cast<const std::byte*>(s.data()), s.size()};
}

// Kind of a failed result (io when it unexpectedly succeeded).
template <typename T>
[[nodiscard]] Kind kind(const std::expected<T, ConfinedError>& r) {
    return r ? Kind::io : r.error().kind;
}

TEST(ConfinedFile, ReadsAndWritesInsideTheRoot) {
    quat::test::TempProject root("quat_confined_rw");
    put(root.path() / "assets" / "a.txt", "hello");
    auto read = read_confined(root.path(), "assets/./x/../a.txt", k_limit);
    ASSERT_TRUE(read.has_value()) << read.error().message;
    EXPECT_EQ(text(*read), "hello");

    ASSERT_TRUE(write_confined(root.path(), "new/dir/b.txt", bytes_of("made")).has_value());
    EXPECT_EQ(slurp(root.path() / "new" / "dir" / "b.txt"), "made");
    ASSERT_TRUE(write_confined(root.path(), "new/dir/b.txt", bytes_of("again")).has_value());
    EXPECT_EQ(slurp(root.path() / "new" / "dir" / "b.txt"), "again");
}

TEST(ConfinedFile, RefusesMalformedMissingAndOversizedPaths) {
    quat::test::TempProject root("quat_confined_bad");
    put(root.path() / "big.bin", std::string(100, 'x'));
    fs::create_directories(root.path() / "dir");
    EXPECT_EQ(kind(read_confined(root.path(), "", k_limit)), Kind::invalid);
    EXPECT_EQ(kind(read_confined(root.path(), ".", k_limit)), Kind::invalid);
    EXPECT_EQ(kind(read_confined(root.path(), "/etc/passwd", k_limit)), Kind::invalid);
    EXPECT_EQ(kind(read_confined(root.path(), std::string_view("a\0b", 3), k_limit)), Kind::invalid);
    EXPECT_EQ(kind(read_confined(root.path(), "../x", k_limit)), Kind::escapes);
    EXPECT_EQ(kind(read_confined(root.path(), "a/../../x", k_limit)), Kind::escapes);
    EXPECT_EQ(kind(read_confined(root.path(), "missing.txt", k_limit)), Kind::not_found);
    EXPECT_EQ(kind(read_confined(root.path(), "nope/missing.txt", k_limit)), Kind::not_found);
    EXPECT_EQ(kind(read_confined(root.path(), "dir", k_limit)), Kind::not_regular);
    EXPECT_EQ(kind(read_confined(root.path(), "big.bin", 99)), Kind::too_large);
    EXPECT_TRUE(read_confined(root.path(), "big.bin", 100).has_value());
    EXPECT_EQ(kind(write_confined(root.path(), "../out.txt", bytes_of("x"))), Kind::escapes);
    EXPECT_EQ(kind(write_confined(root.path(), "dir", bytes_of("x"))), Kind::not_regular);
}

// Links inside the project keep working; links out of it are refused.
TEST(ConfinedFile, FollowsLinksOnlyInsideTheRoot) {
    quat::test::TempProject root("quat_confined_links");
    quat::test::TempProject outside("quat_confined_outside");
    put(root.path() / "real" / "a.txt", "inside");
    put(outside.path() / "a.txt", "secret");
    std::error_code ec;
    fs::create_directory_symlink("real", root.path() / "rel", ec);
    if (ec) GTEST_SKIP() << "no directory symlinks here: " << ec.message();
    fs::create_directory_symlink(outside.path(), root.path() / "out", ec);
    ASSERT_FALSE(ec) << ec.message();
    fs::create_directory_symlink(root.path() / "real", root.path() / "abs", ec);
    ASSERT_FALSE(ec) << ec.message();
    fs::create_directory_symlink(fs::path("..") / "..", root.path() / "real" / "up", ec);
    ASSERT_FALSE(ec) << ec.message();

    auto via_rel = read_confined(root.path(), "rel/a.txt", k_limit);
    ASSERT_TRUE(via_rel.has_value()) << via_rel.error().message;
    EXPECT_EQ(text(*via_rel), "inside");
    auto via_abs = read_confined(root.path(), "abs/a.txt", k_limit);
    ASSERT_TRUE(via_abs.has_value()) << via_abs.error().message;
    EXPECT_EQ(text(*via_abs), "inside");

    EXPECT_EQ(kind(read_confined(root.path(), "out/a.txt", k_limit)), Kind::escapes);
    const std::string up_name = "real/up/" + engine::core::path_to_utf8(outside.path().filename()) + "/a.txt";
    const auto up = read_confined(root.path(), up_name, k_limit);
    EXPECT_FALSE(up.has_value()) << "read through a link above the root";
    EXPECT_FALSE(write_confined(root.path(), "out/w.txt", bytes_of("x")).has_value());
    EXPECT_FALSE(fs::exists(outside.path() / "w.txt"));
}

// #434: a read that names a directory is classified from what was opened.
// A directory inside the root is "not a regular file"; one reached through
// a link out of the root is an escape, whatever it holds.
// Discriminates on Windows only: POSIX gave the same kinds before #434.
TEST(ConfinedFile, DirectoryReadsAreClassifiedByWhereTheyLead) {
    quat::test::TempProject root("quat_confined_dirkind");
    quat::test::TempProject outside("quat_confined_dirkind_out");
    fs::create_directories(root.path() / "inner");
    EXPECT_EQ(kind(read_confined(root.path(), "inner", k_limit)), Kind::not_regular);
    std::error_code ec;
    fs::create_directory_symlink(outside.path(), root.path() / "away", ec);
    if (ec) GTEST_SKIP() << "no directory symlinks here: " << ec.message();
    EXPECT_EQ(kind(read_confined(root.path(), "away", k_limit)), Kind::escapes);
    fs::create_directory_symlink("inner", root.path() / "near", ec);
    ASSERT_FALSE(ec) << ec.message();
    EXPECT_EQ(kind(read_confined(root.path(), "near", k_limit)), Kind::not_regular);
}

// The #385 race: `assets` is a real directory when the path is checked and a
// symlink out of the project by the time it is opened.
struct Swap {
    fs::path dir;     // the directory to replace
    fs::path target;  // where the symlink that replaces it points
    bool     done = false;
    bool     failed = false;
};

void swap_now(void* user, std::size_t step) {
    auto& s = *static_cast<Swap*>(user);
    if (s.done || step != 0) return;
    s.done = true;
    std::error_code ec;
    fs::rename(s.dir, fs::path(s.dir) += "_old", ec);
    if (!ec) fs::create_directory_symlink(s.target, s.dir, ec);
    s.failed = static_cast<bool>(ec);
}

class ConfinedFileRace : public ::testing::Test {
protected:
    void SetUp() override {
        put(root.path() / "assets" / "a.txt", "inside");
        put(outside.path() / "a.txt", "secret");
        std::error_code ec;
        fs::create_directory_symlink(outside.path(), root.path() / "probe", ec);
        if (ec) GTEST_SKIP() << "no directory symlinks here: " << ec.message();
        fs::remove(root.path() / "probe");
        swap.dir = root.path() / "assets";
        swap.target = outside.path();
    }
    void TearDown() override { engine::core::detail::set_confine_step_hook(nullptr, nullptr); }

    quat::test::TempProject root{"quat_confined_race"};
    quat::test::TempProject outside{"quat_confined_race_out"};
    Swap                    swap;
};

TEST_F(ConfinedFileRace, CheckThenOpenByPathEscapes) {
    // What every confine_to_root caller did before #385: the check passes,
    // then the path is opened after the swap and the read leaves the root.
    auto checked = engine::core::confine_to_root(root.path(), "assets/a.txt");
    ASSERT_TRUE(checked.has_value());
    swap_now(&swap, 0);
    ASSERT_FALSE(swap.failed);
    EXPECT_EQ(slurp(*checked), "secret") << "the unconfined open no longer escapes?";
}

TEST_F(ConfinedFileRace, ReadIsNotRedirected) {
    engine::core::detail::set_confine_step_hook(&swap_now, &swap);
    auto read = read_confined(root.path(), "assets/a.txt", k_limit);
    ASSERT_TRUE(swap.done && !swap.failed);
    ASSERT_FALSE(read.has_value()) << "read '" << text(*read) << "' through the swapped link";
    EXPECT_EQ(read.error().kind, Kind::escapes) << read.error().message;
}

TEST_F(ConfinedFileRace, WriteIsNotRedirected) {
    engine::core::detail::set_confine_step_hook(&swap_now, &swap);
    auto wrote = write_confined(root.path(), "assets/a.txt", bytes_of("pwned"));
    ASSERT_TRUE(swap.done && !swap.failed);
    EXPECT_FALSE(wrote.has_value()) << "wrote through the swapped link";
    EXPECT_EQ(slurp(outside.path() / "a.txt"), "secret");
}

// A symlink at the target itself is replaced (or deleted), never written or
// deleted through.
TEST(ConfinedFile, LeafLinksAreReplacedAndRemovedNotFollowed) {
    quat::test::TempProject root("quat_confined_leaf");
    put(root.path() / "real.txt", "target");
    std::error_code ec;
    fs::create_symlink("real.txt", root.path() / "link.txt", ec);
    if (ec) GTEST_SKIP() << "no symlinks here: " << ec.message();
    fs::create_symlink("real.txt", root.path() / "link2.txt", ec);
    ASSERT_FALSE(ec) << ec.message();

    ASSERT_TRUE(write_confined(root.path(), "link.txt", bytes_of("new")).has_value());
    EXPECT_FALSE(fs::is_symlink(root.path() / "link.txt"));
    EXPECT_EQ(slurp(root.path() / "link.txt"), "new");
    EXPECT_EQ(slurp(root.path() / "real.txt"), "target");

    ASSERT_TRUE(engine::core::remove_confined(root.path(), "link2.txt").has_value());
    EXPECT_FALSE(fs::exists(fs::symlink_status(root.path() / "link2.txt")));
    EXPECT_TRUE(fs::exists(root.path() / "real.txt"));
}

TEST(ConfinedFile, RemoveRefusesMissingDirectoriesAndEscapes) {
    quat::test::TempProject root("quat_confined_rm");
    put(root.path() / "a" / "f.txt", "x");
    EXPECT_EQ(kind(engine::core::remove_confined(root.path(), "a/missing.txt")), Kind::not_found);
    EXPECT_EQ(kind(engine::core::remove_confined(root.path(), "a")), Kind::not_regular);
    EXPECT_EQ(kind(engine::core::remove_confined(root.path(), "../x")), Kind::escapes);
    ASSERT_TRUE(engine::core::remove_confined(root.path(), "a/f.txt").has_value());
    EXPECT_FALSE(fs::exists(root.path() / "a" / "f.txt"));
}

TEST(ConfinedFile, HandleReadsAndSeeks) {
    quat::test::TempProject root("quat_confined_handle");
    put(root.path() / "h.bin", "0123456789");
    auto file = engine::core::open_confined(root.path(), "h.bin");
    ASSERT_TRUE(file.has_value()) << file.error().message;
    EXPECT_EQ(file->size(), 10U);
    std::vector<std::byte> buf(4);
    file->seek(6);
    auto n = file->read(buf);
    ASSERT_TRUE(n.has_value());
    EXPECT_EQ(*n, 4U);
    EXPECT_EQ(text(buf), "6789");
    EXPECT_EQ(file->tell(), 10U);
    auto end = file->read(buf);
    ASSERT_TRUE(end.has_value());
    EXPECT_EQ(*end, 0U);
}

TEST_F(ConfinedFileRace, RemoveIsNotRedirected) {
    engine::core::detail::set_confine_step_hook(&swap_now, &swap);
    auto removed = engine::core::remove_confined(root.path(), "assets/a.txt");
    ASSERT_TRUE(swap.done && !swap.failed);
    EXPECT_FALSE(removed.has_value());
    EXPECT_TRUE(fs::exists(outside.path() / "a.txt"));
}

// A base below the root (#434, the review of #432): `assets/data` is reached
// by a confined walk, then paths are confined to it, so a folder under it
// linked elsewhere in the project (game.json's folder) is refused.
TEST(ConfinedFile, BaseBoundaryHoldsInsideTheProject) {
    quat::test::TempProject root("quat_confined_base");
    put(root.path() / "game.json", "project");
    put(root.path() / "assets" / "data" / "units.json", "units");
    const engine::core::ConfinedRoot data{root.path(), "assets/data"};
    auto units = read_confined(data, "units.json", k_limit);
    ASSERT_TRUE(units.has_value()) << units.error().message;
    EXPECT_EQ(text(*units), "units");
    EXPECT_EQ(kind(read_confined(data, "../../game.json", k_limit)), Kind::escapes);

    std::error_code ec;
    fs::create_directory_symlink(fs::path("..") / "..", root.path() / "assets" / "data" / "up", ec);
    if (ec) GTEST_SKIP() << "no directory symlinks here: " << ec.message();
    EXPECT_FALSE(read_confined(data, "up/game.json", k_limit).has_value());
    EXPECT_FALSE(write_confined(data, "up/game.json", bytes_of("pwned")).has_value());
    EXPECT_EQ(slurp(root.path() / "game.json"), "project");
    // The same paths from the project root itself are fine: the base is what
    // narrows them.
    EXPECT_TRUE(read_confined(root.path(), "assets/data/up/game.json", k_limit).has_value());
}

// The review's scenario as a race: `assets/data/sub` is a real folder when
// the path is checked and a link to the project root when it is walked.
TEST(ConfinedFile, BaseBoundaryHoldsAgainstASwapBelowIt) {
    quat::test::TempProject root("quat_confined_base_race");
    put(root.path() / "game.json", "project");
    put(root.path() / "assets" / "data" / "sub" / "game.json", "data");
    std::error_code ec;
    fs::create_directory_symlink(root.path(), root.path() / "probe", ec);
    if (ec) GTEST_SKIP() << "no directory symlinks here: " << ec.message();
    fs::remove(root.path() / "probe");

    // `sub -> ../..`: the project root, reached the way #434 describes.
    Swap swap{root.path() / "assets" / "data" / "sub", fs::path("..") / ".."};
    // The walk opens "assets", then "data" (the base), then "sub": swap
    // right before the third step, the first one below the base.
    struct Late {
        Swap*       inner;
        std::size_t calls = 0;
    } late{&swap};
    engine::core::detail::set_confine_step_hook(
        [](void* user, std::size_t step) {
            if (step == engine::core::detail::k_step_before_dir_open) return;
            auto& l = *static_cast<Late*>(user);
            if (++l.calls == 3) swap_now(l.inner, 0);
        },
        &late);
    auto wrote = write_confined(engine::core::ConfinedRoot{root.path(), "assets/data"}, "sub/game.json",
                                bytes_of("pwned"));
    engine::core::detail::set_confine_step_hook(nullptr, nullptr);
    ASSERT_TRUE(swap.done && !swap.failed);
    EXPECT_FALSE(wrote.has_value());
    EXPECT_EQ(slurp(root.path() / "game.json"), "project");
}

// Review of #432: after the walk, right before the file is created and
// renamed, the leaf's parent is renamed away and a link out put in its place.
// Windows: the pinned parent cannot be renamed (the swap fails) and the write
// lands where it should. POSIX: the write follows the walked directory's
// descriptor into its new name inside the root. Either way nothing is
// written outside the root.
TEST(ConfinedFile, ParentSwappedAfterTheWalkIsNotWrittenThrough) {
    quat::test::TempProject root("quat_confined_after");
    quat::test::TempProject outside("quat_confined_after_out");
    put(root.path() / "assets" / "scenes" / "level.json", "old");
    std::error_code ec;
    fs::create_directory_symlink(outside.path(), root.path() / "probe", ec);
    if (ec) GTEST_SKIP() << "no directory symlinks here: " << ec.message();
    fs::remove(root.path() / "probe");

    Swap swap{root.path() / "assets" / "scenes", outside.path()};
    engine::core::detail::set_confine_step_hook(
        [](void* user, std::size_t step) {
            if (step == engine::core::detail::k_step_after_walk) swap_now(user, 0);
        },
        &swap);
    auto wrote = write_confined(root.path(), "assets/scenes/level.json", bytes_of("new"));
    engine::core::detail::set_confine_step_hook(nullptr, nullptr);
    ASSERT_TRUE(swap.done);
    EXPECT_FALSE(fs::exists(outside.path() / "level.json")) << "written through the swapped link";
    if (swap.failed) {
        // The parent was pinned (Windows): the write landed in place.
        ASSERT_TRUE(wrote.has_value()) << wrote.error().message;
        EXPECT_EQ(slurp(root.path() / "assets" / "scenes" / "level.json"), "new");
    } else if (wrote) {
        // The walked directory moved inside the root (POSIX): so did the write.
        EXPECT_EQ(slurp(root.path() / "assets" / "scenes_old" / "level.json"), "new");
    }
}

// Review of #432: swapping the base folder itself for a link elsewhere in the
// project (`data -> ../scenes`) must not move the boundary there.
TEST(ConfinedFile, BaseThatIsALinkIsRefused) {
    quat::test::TempProject root("quat_confined_base_link");
    put(root.path() / "assets" / "scenes" / "level.json", "scene");
    std::error_code ec;
    fs::create_directory_symlink("scenes", root.path() / "assets" / "data", ec);
    if (ec) GTEST_SKIP() << "no directory symlinks here: " << ec.message();
    const engine::core::ConfinedRoot data{root.path(), "assets/data"};
    EXPECT_EQ(kind(read_confined(data, "level.json", k_limit)), Kind::escapes);
    EXPECT_EQ(kind(write_confined(data, "level.json", bytes_of("pwned"))), Kind::escapes);
    EXPECT_EQ(slurp(root.path() / "assets" / "scenes" / "level.json"), "scene");
}

// #434: the same with a link made by fs::create_symlink, which on Windows is
// a *file* symlink even when it points at a directory. Walking through it
// is still a link on the way (an escape), never "not found": a caller that
// treats a missing file as "use the defaults" must not read that instead.
// Discriminates on Windows only (file symlinks): POSIX passed before #434.
TEST(ConfinedFile, BaseThatIsAFileStyleLinkIsRefused) {
    quat::test::TempProject root("quat_confined_base_filelink");
    put(root.path() / "assets" / "scenes" / "level.json", "scene");
    std::error_code ec;
    fs::create_symlink(root.path() / "assets" / "scenes", root.path() / "assets" / "data", ec);
    if (ec) GTEST_SKIP() << "no symlinks here: " << ec.message();
    const engine::core::ConfinedRoot data{root.path(), "assets/data"};
    EXPECT_EQ(kind(read_confined(data, "level.json", k_limit)), Kind::escapes);
    EXPECT_EQ(kind(read_confined(data, "missing.json", k_limit)), Kind::escapes);
    EXPECT_EQ(kind(write_confined(data, "level.json", bytes_of("pwned"))), Kind::escapes);
    EXPECT_EQ(slurp(root.path() / "assets" / "scenes" / "level.json"), "scene");
}

// Review of #476: a folder that becomes a symlink between the walk's fstatat
// and its O_DIRECTORY | O_NOFOLLOW openat. Linux answers that openat with
// ENOTDIR, not ELOOP; it must still read as a link (followed inside the
// root, an escape otherwise), never as "not found", which callers such as
// terrain_set.json treat as "use the defaults". POSIX only: Windows pins
// each folder by handle and reports no such step.
struct LateSwap {
    fs::path    dir;    // replaced by a symlink to `target`
    fs::path    target;
    std::size_t at = 1; // on the at-th directory open
    std::size_t seen = 0;
    bool        done = false;
    bool        failed = false;
};

void swap_before_dir_open(void* user, std::size_t step) {
    auto& s = *static_cast<LateSwap*>(user);
    if (s.done || step != engine::core::detail::k_step_before_dir_open || ++s.seen != s.at) return;
    s.done = true;
    std::error_code ec;
    fs::rename(s.dir, fs::path(s.dir) += "_old", ec);
    if (!ec) fs::create_directory_symlink(s.target, s.dir, ec);
    s.failed = static_cast<bool>(ec);
}

TEST(ConfinedFile, FolderTurnedIntoALinkBeforeItsOpenIsALink) {
    quat::test::TempProject root("quat_confined_late_link");
    quat::test::TempProject outside("quat_confined_late_link_out");
    std::error_code ec;
    fs::create_directory_symlink(outside.path(), root.path() / "probe", ec);
    if (ec) GTEST_SKIP() << "no directory symlinks here: " << ec.message();
    fs::remove(root.path() / "probe");
    put(outside.path() / "a.txt", "secret");
    put(outside.path() / "terrain_set.json", "secret");

    struct Case {
        const char*                 what;
        engine::core::ConfinedRoot  at;
        std::string                 relative;
        fs::path                    dir;
        fs::path                    target;
        std::size_t                 open_index; // which directory open to race
        std::optional<std::string>  expect_text; // nullopt: an escape
    };
    put(root.path() / "real" / "a.txt", "inside");
    const Case cases[] = {
        // The base's own open (after "assets" was opened): an escape.
        {"a base swapped for a link", {root.path(), "assets/sets"}, "terrain_set.json",
         root.path() / "assets" / "sets", outside.path(), 2, std::nullopt},
        // An inner folder swapped for a link out of the root: an escape.
        {"an inner folder linked out", {root.path(), {}}, "sub/a.txt", root.path() / "sub",
         outside.path(), 1, std::nullopt},
        // An inner folder swapped for a link inside the root: followed.
        {"an inner folder linked inside", {root.path(), {}}, "sub/a.txt", root.path() / "sub",
         root.path() / "real", 1, std::string("inside")},
    };
    for (const Case& c : cases) {
        SCOPED_TRACE(c.what);
        fs::remove_all(root.path() / "assets");
        fs::remove_all(root.path() / "sub");
        fs::remove_all(root.path() / "sub_old");
        put(root.path() / "assets" / "sets" / "terrain_set.json", "{}");
        put(root.path() / "sub" / "a.txt", "original");
        LateSwap swap{c.dir, c.target, c.open_index};
        engine::core::detail::set_confine_step_hook(&swap_before_dir_open, &swap);
        auto read = read_confined(c.at, c.relative, k_limit);
        engine::core::detail::set_confine_step_hook(nullptr, nullptr);
        if (!swap.done) GTEST_SKIP() << "this platform's walk reports no directory-open step";
        ASSERT_FALSE(swap.failed);
        if (c.expect_text) {
            ASSERT_TRUE(read.has_value()) << read.error().message;
            EXPECT_EQ(text(*read), *c.expect_text);
        } else {
            ASSERT_FALSE(read.has_value()) << "read '" << text(*read) << "'";
            EXPECT_EQ(read.error().kind, Kind::escapes) << read.error().message;
        }
        fs::remove(c.dir);
        fs::remove_all(fs::path(c.dir) += "_old");
    }
}

// A write creates a missing base (asset.write_text into a project without
// assets/data yet); a read of a missing base is simply not found.
TEST(ConfinedFile, WriteCreatesAMissingBase) {
    quat::test::TempProject root("quat_confined_base_new");
    const engine::core::ConfinedRoot data{root.path(), "assets/data"};
    EXPECT_EQ(kind(read_confined(data, "units.json", k_limit)), Kind::not_found);
    auto wrote = write_confined(data, "units.json", bytes_of("{}"));
    ASSERT_TRUE(wrote.has_value()) << wrote.error().message;
    EXPECT_EQ(slurp(root.path() / "assets" / "data" / "units.json"), "{}");
}

// #479: where a Windows link's stored target leads decides whether the walk
// may follow it; shares, devices and pipes are refused before any open. Pure
// string logic, so it runs everywhere.
TEST(ConfinedLinkTarget, ClassifiesStoredTargets) {
    using engine::core::confined::classify_link_target;
    using K = engine::core::confined::LinkTarget::Kind;
    const auto kind_of_target = [](std::wstring_view s, bool relative) { return classify_link_target(s, relative).kind; };

    EXPECT_EQ(kind_of_target(L"real\\sub", true), K::relative);
    EXPECT_EQ(kind_of_target(L"..\\..", true), K::relative);
    EXPECT_EQ(kind_of_target(L"\\??\\C:\\proj\\x", false), K::absolute);
    EXPECT_EQ(classify_link_target(L"\\??\\c:\\proj\\x", false).path, L"c:\\proj\\x");
    EXPECT_EQ(kind_of_target(L"\\\\?\\D:\\x", false), K::absolute);

    EXPECT_EQ(kind_of_target(L"\\??\\UNC\\host\\share\\a", false), K::refused);
    EXPECT_EQ(kind_of_target(L"\\??\\unc\\host\\share", false), K::refused);
    EXPECT_EQ(kind_of_target(L"\\\\host\\share\\a", false), K::refused);
    EXPECT_EQ(kind_of_target(L"\\??\\pipe\\name", false), K::refused);
    EXPECT_EQ(kind_of_target(L"\\\\.\\pipe\\name", false), K::refused);
    EXPECT_EQ(kind_of_target(L"\\??\\Volume{01234567-89ab-cdef-0123-456789abcdef}\\x", false), K::refused);
    EXPECT_EQ(kind_of_target(L"\\Device\\HarddiskVolume3\\x", false), K::refused);
    EXPECT_EQ(kind_of_target(L"\\??\\C:x", false), K::refused); // drive-relative
    EXPECT_EQ(kind_of_target(L"\\x", true), K::refused);          // relative to the volume root
    EXPECT_EQ(kind_of_target(L"C:x", true), K::refused);
    EXPECT_EQ(kind_of_target(L"", true), K::refused);
    EXPECT_FALSE(classify_link_target(L"\\??\\UNC\\h\\s", false).why.empty());
}

#if defined(_WIN32)
// #479: Windows reads walk relative to handles and read link targets in user
// space. Nothing a link names outside the root is opened: not a share (SMB
// connection with the user's credentials), not a device or named pipe (the
// server could impersonate the client). These tests exist only on Windows.

// The pipe server sees no client: a read through a link to it is refused
// before the link's target is opened.
TEST(ConfinedFileWindows, LinkToANamedPipeIsRefusedUnopened) {
    quat::test::TempProject root("quat_confined_pipe");
    const std::wstring pipe = L"\\\\.\\pipe\\quat_confined_" + std::to_wstring(GetCurrentProcessId()) + L"_" +
                              std::to_wstring(GetTickCount64());
    const HANDLE server = CreateNamedPipeW(pipe.c_str(), PIPE_ACCESS_DUPLEX, PIPE_TYPE_BYTE | PIPE_NOWAIT, 1,
                                           512, 512, 0, nullptr);
    ASSERT_NE(server, INVALID_HANDLE_VALUE) << GetLastError();
    std::error_code ec;
    fs::create_symlink(fs::path(pipe), root.path() / "pipe.txt", ec);
    if (ec) {
        CloseHandle(server);
        GTEST_SKIP() << "no symlinks here: " << ec.message();
    }
    EXPECT_EQ(kind(read_confined(root.path(), "pipe.txt", k_limit)), Kind::escapes);
    // Still listening: no client connected (a refused-late open would have).
    EXPECT_EQ(ConnectNamedPipe(server, nullptr), FALSE);
    EXPECT_EQ(GetLastError(), static_cast<DWORD>(ERROR_PIPE_LISTENING))
        << "the read connected to the pipe the link names";
    CloseHandle(server);
}

// A UNC target is refused as an escape, not opened (which would be an io
// error from the network stack, after trying to connect).
TEST(ConfinedFileWindows, LinksToSharesAreRefusedAsEscapes) {
    quat::test::TempProject root("quat_confined_unc");
    const fs::path share = L"\\\\127.0.0.1\\quat_confined_no_such_share\\a.txt";
    std::error_code ec;
    fs::create_symlink(share, root.path() / "file_link.txt", ec);
    if (ec) GTEST_SKIP() << "no symlinks here: " << ec.message();
    fs::create_directory_symlink(share.parent_path(), root.path() / "dir_link", ec);
    ASSERT_FALSE(ec) << ec.message();
    EXPECT_EQ(kind(read_confined(root.path(), "file_link.txt", k_limit)), Kind::escapes);
    EXPECT_EQ(kind(read_confined(root.path(), "dir_link/a.txt", k_limit)), Kind::escapes);
}

// Sets `tag` (no data worth reading) on the empty directory `dir`.
[[nodiscard]] bool set_reparse_tag(const fs::path& dir, DWORD tag) {
    const HANDLE h = CreateFileW(dir.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                                 FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    struct {
        DWORD tag;
        WORD  data_length;
        WORD  reserved;
        BYTE  data[4];
    } buf{tag, 4, 0, {}};
    DWORD     returned = 0;
    const BOOL ok = DeviceIoControl(h, FSCTL_SET_REPARSE_POINT, &buf, sizeof(buf), nullptr, 0, &returned, nullptr);
    CloseHandle(h);
    return ok != FALSE;
}

// Only name surrogates (symlinks, mount points) are links. A directory with
// another tag (Cloud Files placeholders, dedup...) is not "a link outside the
// root": here nothing handles the tag, so opening it fails like any I/O error,
// and it must not be reported as an escape (which tells a model its path is
// wrong, when the file system is).
TEST(ConfinedFileWindows, OtherReparseTagsAreNotLinks) {
    quat::test::TempProject root("quat_confined_tag");
    fs::create_directories(root.path() / "odd");
    constexpr DWORD k_unhandled_tag = 0x8000F123; // Microsoft range, no name-surrogate bit, no driver
    if (!set_reparse_tag(root.path() / "odd", k_unhandled_tag)) {
        GTEST_SKIP() << "cannot set a reparse point here: " << GetLastError();
    }
    // Nothing handles the tag, so the open fails like any I/O error: exactly
    // `io` (not `escapes`, which says the path is wrong; not `not_found`, which
    // callers read as "use the defaults").
    const auto wrote = write_confined(root.path(), "odd/x.txt", bytes_of("x"));
    ASSERT_FALSE(wrote.has_value()) << "wrote through a folder nothing serves";
    EXPECT_EQ(wrote.error().kind, Kind::io) << wrote.error().message;
    const auto read = read_confined(root.path(), "odd/x.txt", k_limit);
    ASSERT_FALSE(read.has_value());
    EXPECT_EQ(read.error().kind, Kind::io) << read.error().message;
    fs::remove(root.path() / "odd"); // deleting the reparse point itself needs no handler
}

// ---- #541: links the walk follows in user space ------------------------------------

// Makes `junction` (an empty folder it creates) a mount point to the folder
// `target`: the tag, the reparse data length, then the substitute and print
// names of IO_REPARSE_TAG_MOUNT_POINT.
[[nodiscard]] bool make_junction(const fs::path& junction, const fs::path& target) {
    std::error_code ec;
    fs::create_directories(junction, ec);
    if (ec) return false;
    const std::wstring substitute = L"\\??\\" + fs::absolute(target).wstring();
    const std::size_t  names = (substitute.size() + 1 + 1) * sizeof(wchar_t); // both NUL-terminated, print name empty
    std::vector<unsigned char> buf(8 + 8 + names, 0);
    const auto put16 = [&](std::size_t at, std::size_t value) {
        buf[at] = static_cast<unsigned char>(value & 0xFFU);
        buf[at + 1] = static_cast<unsigned char>((value >> 8U) & 0xFFU);
    };
    const DWORD tag = IO_REPARSE_TAG_MOUNT_POINT;
    std::memcpy(buf.data(), &tag, sizeof(tag));
    put16(4, 8 + names);                                         // ReparseDataLength
    put16(8, 0);                                                 // SubstituteNameOffset
    put16(10, substitute.size() * sizeof(wchar_t));              // SubstituteNameLength
    put16(12, (substitute.size() + 1) * sizeof(wchar_t));        // PrintNameOffset
    put16(14, 0);                                                // PrintNameLength
    std::memcpy(buf.data() + 16, substitute.c_str(), substitute.size() * sizeof(wchar_t));
    const HANDLE h = CreateFileW(junction.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                                 FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD      returned = 0;
    const BOOL ok = DeviceIoControl(h, FSCTL_SET_REPARSE_POINT, buf.data(), static_cast<DWORD>(buf.size()),
                                    nullptr, 0, &returned, nullptr);
    CloseHandle(h);
    return ok != FALSE;
}

// Removes the junction itself (never what it points at) when the test ends,
// whatever the assertions did: the temp folder's cleanup must not walk into it.
struct JunctionGuard {
    std::vector<fs::path> junctions;
    ~JunctionGuard() {
        for (const fs::path& j : junctions) RemoveDirectoryW(j.c_str());
    }
};

// A junction is a link like a symlink: followed inside the root, refused as an
// escape when it leads out, and never written through.
TEST(ConfinedFileWindows, JunctionsAreFollowedOnlyInsideTheRoot) {
    quat::test::TempProject root("quat_confined_junction");
    quat::test::TempProject outside("quat_confined_junction_out");
    put(root.path() / "real" / "a.txt", "inside");
    put(outside.path() / "a.txt", "secret");
    JunctionGuard guard;
    guard.junctions = {root.path() / "jin", root.path() / "jout"};
    if (!make_junction(root.path() / "jin", root.path() / "real") ||
        !make_junction(root.path() / "jout", outside.path())) {
        GTEST_SKIP() << "cannot make junctions here: " << GetLastError();
    }
    const auto inside = read_confined(root.path(), "jin/a.txt", k_limit);
    ASSERT_TRUE(inside.has_value()) << inside.error().message;
    EXPECT_EQ(text(*inside), "inside");
    EXPECT_EQ(kind(read_confined(root.path(), "jout/a.txt", k_limit)), Kind::escapes);
    EXPECT_EQ(kind(read_confined(root.path(), "jout", k_limit)), Kind::escapes);
    const auto wrote = write_confined(root.path(), "jout/w.txt", bytes_of("pwned"));
    ASSERT_FALSE(wrote.has_value()) << "wrote through a junction out of the root";
    EXPECT_EQ(wrote.error().kind, Kind::escapes) << wrote.error().message;
    EXPECT_FALSE(fs::exists(outside.path() / "w.txt"));
    EXPECT_EQ(slurp(outside.path() / "a.txt"), "secret");
}

// Absolute links that stay in the root (the restart of the walk at a stored
// absolute target), for a file, a folder and a chain of them.
TEST(ConfinedFileWindows, AbsoluteLinksInsideTheRootAreFollowed) {
    quat::test::TempProject root("quat_confined_abs");
    put(root.path() / "real" / "a.txt", "inside");
    std::error_code ec;
    fs::create_symlink(root.path() / "real" / "a.txt", root.path() / "file_link.txt", ec);
    if (ec) GTEST_SKIP() << "no symlinks here: " << ec.message();
    fs::create_directory_symlink(root.path() / "real", root.path() / "dir_link", ec);
    ASSERT_FALSE(ec) << ec.message();
    fs::create_directory_symlink(root.path() / "dir_link", root.path() / "chain", ec); // a link to a link
    ASSERT_FALSE(ec) << ec.message();

    for (const char* via : {"file_link.txt", "dir_link/a.txt", "chain/a.txt"}) {
        SCOPED_TRACE(via);
        const auto read = read_confined(root.path(), via, k_limit);
        ASSERT_TRUE(read.has_value()) << read.error().message;
        EXPECT_EQ(text(*read), "inside");
    }
}

// A link target that climbs with `..` is resolved from the link's own folder,
// folder by folder: it may come back to the root, never past it. (The request's
// own `..` are normalised lexically before the walk, so only a link's target
// brings one into it.)
TEST(ConfinedFileWindows, LinkTargetsThatClimbNeverLeaveTheRoot) {
    quat::test::TempProject root("quat_confined_dotdot");
    put(root.path() / "top.txt", "top");
    put(root.path() / "real" / "a.txt", "inside");
    std::error_code ec;
    fs::create_symlink(fs::path("..") / "top.txt", root.path() / "real" / "back.txt", ec);
    if (ec) GTEST_SKIP() << "no symlinks here: " << ec.message();
    fs::create_directory_symlink("..", root.path() / "real" / "up_one", ec);
    ASSERT_FALSE(ec) << ec.message();
    fs::create_symlink(fs::path("..") / ".." / "elsewhere" / "a.txt", root.path() / "real" / "out.txt", ec);
    ASSERT_FALSE(ec) << ec.message();
    fs::create_directory_symlink(fs::path("..") / "..", root.path() / "real" / "up_two", ec);
    ASSERT_FALSE(ec) << ec.message();

    // Up one level from `real` is the root: both links come back to it.
    const auto file = read_confined(root.path(), "real/back.txt", k_limit);
    ASSERT_TRUE(file.has_value()) << file.error().message;
    EXPECT_EQ(text(*file), "top");
    const auto folder = read_confined(root.path(), "real/up_one/top.txt", k_limit);
    ASSERT_TRUE(folder.has_value()) << folder.error().message;
    EXPECT_EQ(text(*folder), "top");
    // Up two levels is the root's parent: an escape, whether or not anything is there.
    EXPECT_EQ(kind(read_confined(root.path(), "real/out.txt", k_limit)), Kind::escapes);
    EXPECT_EQ(kind(read_confined(root.path(), "real/up_two/" + engine::core::path_to_utf8(root.path().filename()) + "/top.txt",
                                 k_limit)),
              Kind::escapes);
    EXPECT_EQ(kind(read_confined(root.path(), "real/up_two", k_limit)), Kind::escapes);
}

namespace winfs = engine::core::winfs;

// #541: an entry opened by a name is "directly in its folder" when the handle's
// real name is that name (any case) or the name is its 8.3 alias; a different
// folder or a different name is not.
TEST(ConfinedFileWindows, EntryNamesMatchTheirRealNameOrShortAlias) {
    quat::test::TempProject root("quat_confined_names");
    const fs::path          file = root.path() / "a rather long folder name" / "an equally long file name.txt";
    put(file, "x");
    const auto open_final = [](const fs::path& p) {
        return winfs::Handle(CreateFileW(p.c_str(), FILE_READ_ATTRIBUTES, winfs::k_share_all, nullptr, OPEN_EXISTING,
                                         FILE_FLAG_BACKUP_SEMANTICS, nullptr));
    };
    const winfs::Handle folder = open_final(file.parent_path());
    const winfs::Handle entry = open_final(file);
    const winfs::Handle top = open_final(root.path());
    ASSERT_TRUE(folder.valid() && entry.valid() && top.valid()) << GetLastError();
    const std::wstring parent_path = winfs::final_path(folder.get());
    const std::wstring entry_path = winfs::final_path(entry.get());
    ASSERT_FALSE(parent_path.empty());
    ASSERT_FALSE(entry_path.empty());

    EXPECT_TRUE(winfs::is_child_named(parent_path, entry_path, L"an equally long file name.txt"));
    EXPECT_TRUE(winfs::is_child_named(parent_path, entry_path, L"AN EQUALLY LONG FILE NAME.TXT"));
    EXPECT_FALSE(winfs::is_child_named(parent_path, entry_path, L"another name.txt"));
    EXPECT_FALSE(winfs::is_child_named(parent_path, entry_path, L"long file name.txt"));
    // The entry is not directly in the folder above its folder, nor in itself.
    EXPECT_FALSE(winfs::is_child_named(winfs::final_path(top.get()), entry_path,
                                       L"an equally long file name.txt"));
    EXPECT_FALSE(winfs::is_child_named(entry_path, entry_path, L"an equally long file name.txt"));

    // The 8.3 alias (where the volume has them): a lookup by it returns the same
    // entry, whose final path carries the long name.
    const std::wstring alias(winfs::split_last(winfs::short_form(entry_path)).leaf);
    if (winfs::equal_ignore_case(alias, L"an equally long file name.txt")) {
        GTEST_SKIP() << "this volume keeps no 8.3 names";
    }
    EXPECT_TRUE(winfs::is_child_named(parent_path, entry_path, alias)) << "alias '" << fs::path(alias).string() << "'";
    EXPECT_FALSE(winfs::is_child_named(parent_path, entry_path, L"ANOTHE~2.TXT"));
}
#endif

} // namespace
