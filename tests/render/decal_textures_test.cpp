// DecalTextures housekeeping (#469): textures nobody has asked for in a while
// are dropped and loaded again on demand, and changed files are reloaded only
// when hot reload is on (editor builds).

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <chrono>
#include <string>
#include <thread>

#include <gtest/gtest.h>

#include "engine/remote/image_encode.hpp"
#include "engine/renderer/decal_textures.hpp"
#include "support/async_lockstep_scope.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/temp_dir.hpp"

namespace {

namespace r = engine::renderer;

constexpr const char* k_path = "tex/mark.png";

// A solid `size` x `size` PNG of colour (rgb).
void write_png(const std::filesystem::path& file, std::uint32_t size, std::uint8_t rgb) {
    std::filesystem::create_directories(file.parent_path());
    engine::remote::RgbImage img{.width = size, .height = size, .pixels = {}};
    for (std::uint32_t i = 0; i < size * size; ++i) img.pixels.insert(img.pixels.end(), {rgb, rgb, rgb});
    auto png = engine::remote::encode_png(img);
    ASSERT_TRUE(png.has_value());
    std::ofstream out(file, std::ios::binary);
    out.write(reinterpret_cast<const char*>(png->data()), static_cast<std::streamsize>(png->size()));
}

// Asks for k_path as an albedo for one frame.
[[nodiscard]] bool asked_and_ready(r::DecalTextures& t) {
    t.begin_frame();
    return t.slots(k_path, "", "").has_value();
}

TEST(GpuDecalTextures, UnusedTexturesAreDroppedAndLoadedAgainOnDemand) {
    QUAT_REQUIRE_GPU(g);
    quat::test::TempDir project("decal-textures");
    write_png(project.path() / k_path, 4, 200);
    r::DecalTextures t(g->allocator, g->transfer);
    t.set_roots(project.path(), {});
    t.set_evict_after_frames(3);

    EXPECT_FALSE(asked_and_ready(t)) << "the first ask starts the load";
    (void)t.wait();
    ASSERT_TRUE(asked_and_ready(t));
    ASSERT_TRUE(t.status(k_path, r::DecalTextureKind::albedo).has_value());
    EXPECT_EQ(t.status(k_path, r::DecalTextureKind::albedo)->state, r::DecalTextureState::loaded);

    // Within the limit it stays; past it, it is gone.
    for (int i = 0; i < 3; ++i) {
        t.begin_frame();
        (void)t.poll();
    }
    EXPECT_TRUE(t.status(k_path, r::DecalTextureKind::albedo).has_value()) << "not idle for long enough";
    for (int i = 0; i < 2; ++i) {
        t.begin_frame();
        (void)t.poll();
    }
    EXPECT_FALSE(t.status(k_path, r::DecalTextureKind::albedo).has_value()) << "dropped once idle";

    // A decal naming it again loads it again.
    EXPECT_FALSE(asked_and_ready(t));
    (void)t.wait();
    EXPECT_TRUE(asked_and_ready(t));
}

TEST(GpuDecalTextures, AskedForTexturesAreNeverDropped) {
    QUAT_REQUIRE_GPU(g);
    quat::test::TempDir project("decal-textures");
    write_png(project.path() / k_path, 4, 200);
    r::DecalTextures t(g->allocator, g->transfer);
    t.set_roots(project.path(), {});
    t.set_evict_after_frames(2);
    (void)asked_and_ready(t);
    (void)t.wait();
    for (int i = 0; i < 20; ++i) {
        ASSERT_TRUE(asked_and_ready(t)) << "frame " << i;
        (void)t.poll();
    }
    EXPECT_EQ(t.status(k_path, r::DecalTextureKind::albedo)->state, r::DecalTextureState::loaded);
}

// An evicted texture is not destroyed at once: a frame in flight may still
// sample its view, so it is retired for k_retire_polls polls (like a texture
// a hot reload replaced).
TEST(GpuDecalTextures, AnEvictedTextureIsReleasedOnlyAfterTheRetirePolls) {
    QUAT_REQUIRE_GPU(g);
    quat::test::TempDir project("decal-textures");
    write_png(project.path() / k_path, 4, 200);
    r::DecalTextures t(g->allocator, g->transfer);
    t.set_roots(project.path(), {});
    t.set_evict_after_frames(2);
    (void)asked_and_ready(t);
    (void)t.wait();
    ASSERT_TRUE(asked_and_ready(t));
    EXPECT_EQ(t.retired_count(), 0U);
    // Idle until the poll that drops it.
    for (int i = 0; i < 10 && t.status(k_path, r::DecalTextureKind::albedo).has_value(); ++i) {
        t.begin_frame();
        (void)t.poll();
    }
    ASSERT_FALSE(t.status(k_path, r::DecalTextureKind::albedo).has_value());
    EXPECT_EQ(t.retired_count(), 1U) << "dropped, but kept for the frames in flight";
    for (int i = 0; i < r::DecalTextures::k_retire_polls - 1; ++i) {
        (void)t.poll();
        EXPECT_EQ(t.retired_count(), 1U) << "poll " << i + 1;
    }
    (void)t.poll();
    EXPECT_EQ(t.retired_count(), 0U) << "released after " << r::DecalTextures::k_retire_polls << " polls";
}

// A decal the view culls asks for nothing, but still owns its textures: the
// caller keeps them alive, and they outlast any number of idle frames. A
// path nobody has asked for is not loaded by it.
TEST(GpuDecalTextures, KeepAliveSparesAnUnaskedTextureAndLoadsNothing) {
    QUAT_REQUIRE_GPU(g);
    quat::test::TempDir project("decal-textures");
    write_png(project.path() / k_path, 4, 200);
    write_png(project.path() / "tex/other.png", 4, 90);
    r::DecalTextures t(g->allocator, g->transfer);
    t.set_roots(project.path(), {});
    t.set_evict_after_frames(2);
    (void)asked_and_ready(t);
    (void)t.wait();
    for (int i = 0; i < 20; ++i) {
        t.begin_frame();
        t.keep_alive(k_path, "", "tex/other.png");
        (void)t.poll();
    }
    const auto kept = t.status(k_path, r::DecalTextureKind::albedo);
    ASSERT_TRUE(kept.has_value());
    EXPECT_EQ(kept->state, r::DecalTextureState::loaded) << "never idle: a live decal owns it";
    EXPECT_FALSE(t.status("tex/other.png", r::DecalTextureKind::orm).has_value())
        << "keeping alive starts no load";
    // Without it, the same texture goes.
    for (int i = 0; i < 4; ++i) {
        t.begin_frame();
        (void)t.poll();
    }
    EXPECT_FALSE(t.status(k_path, r::DecalTextureKind::albedo).has_value());
}

TEST(GpuDecalTextures, ChangedFilesReloadOnlyWithHotReload) {
    QUAT_REQUIRE_GPU(g);
    quat::test::TempDir project("decal-textures");
    write_png(project.path() / k_path, 4, 200);
    r::DecalTextures t(g->allocator, g->transfer);
    t.set_roots(project.path(), {});
    (void)asked_and_ready(t);
    (void)t.wait();
    ASSERT_TRUE(asked_and_ready(t));
    const VkImageView first = t.views()[0];

    // A different file (another size, so the stamp differs whatever the clock).
    write_png(project.path() / k_path, 8, 50);
    for (int i = 0; i < 5; ++i) (void)t.poll();
    (void)t.wait();
    ASSERT_TRUE(asked_and_ready(t));
    EXPECT_EQ(t.views()[0], first) << "hot reload is off by default: the file is not even looked at";

    t.set_hot_reload(true, std::chrono::milliseconds(0));
    (void)t.poll(); // sees the change, starts the reload
    (void)t.wait();
    ASSERT_TRUE(asked_and_ready(t));
    EXPECT_NE(t.views()[0], first) << "with hot reload on, the changed file is loaded";
}

// #604: in a reproducible run a finished decode is taken on the second poll,
// not on whichever poll first finds it done (free-running: the first poll
// after the worker finishes). The decode has long finished at the first poll
// here, so the two modes differ by exactly that poll.
TEST(GpuDecalTextures, LockstepTakesAFinishedDecodeOnTheSecondPoll) {
    QUAT_REQUIRE_GPU(g);
    for (const bool lockstep : {false, true}) {
        const quat::test::AsyncLockstepScope scope(lockstep);
        quat::test::TempDir project("decal-textures-lockstep");
        write_png(project.path() / k_path, 4, 200);
        r::DecalTextures t(g->allocator, g->transfer);
        t.set_roots(project.path(), {});
        EXPECT_FALSE(asked_and_ready(t)) << "the first ask starts the load";
        std::this_thread::sleep_for(std::chrono::milliseconds(300)); // the worker is done
        t.begin_frame();
        (void)t.poll();
        const auto after_first = t.status(k_path, r::DecalTextureKind::albedo);
        ASSERT_TRUE(after_first.has_value());
        EXPECT_EQ(after_first->state == r::DecalTextureState::loaded, !lockstep)
            << "lockstep " << lockstep << ": the first poll";
        t.begin_frame();
        (void)t.poll();
        const auto after_second = t.status(k_path, r::DecalTextureKind::albedo);
        ASSERT_TRUE(after_second.has_value());
        EXPECT_EQ(after_second->state, r::DecalTextureState::loaded)
            << "lockstep " << lockstep << ": the second poll";
    }
}

} // namespace
