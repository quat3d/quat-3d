// Asset ids and the asset manager cache: id stability, cache hits, default
// fallback on failure, lookup by id.

#include <expected>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>

#include <gtest/gtest.h>

#include "engine/asset/asset_manager.hpp"

namespace {

using engine::asset::asset_id_from_path;
using engine::asset::AssetId;
using engine::asset::AssetManager;
using engine::asset::AssetState;
using engine::core::Error;

// The empty path hashes zero bytes: canonical XXH64("") with seed 0.
TEST(AssetId, EmptyPathHashesToTheXxHash64ReferenceVector) {
    EXPECT_EQ(asset_id_from_path("").value, 0xEF46DB3751D8E999ULL)
        << "xxHash64 implementation broken";
}

TEST(AssetId, StableAcrossEquivalentPaths) {
    EXPECT_EQ(asset_id_from_path("meshes/duck.gltf").value,
              asset_id_from_path("./meshes/duck.gltf").value);
    EXPECT_EQ(asset_id_from_path("meshes/duck.gltf").value,
              asset_id_from_path("meshes/duck.gltf").value);
}

TEST(AssetId, DistinctPathsDiffer) {
    EXPECT_NE(asset_id_from_path("meshes/duck.gltf").value,
              asset_id_from_path("meshes/box.gltf").value);
}

struct DummyAsset {
    int         value = 0;
    std::string tag = "default";
};

class AssetManagerCache : public ::testing::Test {
protected:
    AssetManager manager;

    void SetUp() override { manager.set_default(DummyAsset{-1, "fallback"}); }

    [[nodiscard]] engine::asset::AssetHandle<DummyAsset> load_duck() {
        return manager.load<DummyAsset>(
            "meshes/duck.gltf", [](const std::filesystem::path&) -> std::expected<DummyAsset, Error> {
                return DummyAsset{42, "duck"};
            });
    }
};

TEST_F(AssetManagerCache, SuccessfulLoadYieldsTheLoadedAsset) {
    const auto duck = load_duck();
    ASSERT_TRUE(duck.valid());
    EXPECT_TRUE(duck.is_loaded());
    EXPECT_EQ(duck->value, 42);
    EXPECT_EQ(duck->tag, "duck");
}

TEST_F(AssetManagerCache, SecondLoadOfAPathIsServedFromTheCache) {
    const auto duck = load_duck();
    bool loader_ran = false;
    const auto again = manager.load<DummyAsset>(
        "meshes/duck.gltf", [&](const std::filesystem::path&) -> std::expected<DummyAsset, Error> {
            loader_ran = true;
            return DummyAsset{0, "should-not-run"};
        });
    EXPECT_FALSE(loader_ran);
    ASSERT_TRUE(again.valid());
    EXPECT_EQ(again.id().value, duck.id().value);
    EXPECT_EQ(again->value, 42);
    EXPECT_EQ(manager.count<DummyAsset>(), 1U);
}

TEST_F(AssetManagerCache, FailedLoadFallsBackToTheDefault) {
    const auto bad = manager.load<DummyAsset>(
        "meshes/missing.gltf",
        [](const std::filesystem::path&) -> std::expected<DummyAsset, Error> {
            return std::unexpected(Error{"simulated load failure"});
        });
    ASSERT_TRUE(bad.valid());
    EXPECT_EQ(bad.state(), AssetState::failed);
    EXPECT_EQ(bad->value, -1);
    EXPECT_EQ(bad->tag, "fallback");
}

// Audit C16: a failed slot used to be cached forever, so a file fixed (or
// created) after the first attempt never loaded until restart.
TEST_F(AssetManagerCache, FailedSlotIsRetriedOnTheNextLoad) {
    int attempts = 0;
    const auto loader = [&](const std::filesystem::path&) -> std::expected<DummyAsset, Error> {
        ++attempts;
        if (attempts == 1) return std::unexpected(Error{"not there yet"});
        return DummyAsset{7, "fixed"};
    };
    const auto first = manager.load<DummyAsset>("meshes/late.gltf", loader);
    ASSERT_EQ(first.state(), AssetState::failed);

    const auto second = manager.load<DummyAsset>("meshes/late.gltf", loader);
    EXPECT_EQ(attempts, 2);
    ASSERT_TRUE(second.is_loaded());
    EXPECT_EQ(second->value, 7);
    // Same slot: the handle from the failed attempt sees the asset too.
    EXPECT_TRUE(first.is_loaded());
    EXPECT_EQ(first->tag, "fixed");
    EXPECT_EQ(manager.count<DummyAsset>(), 1U);

    // Loaded now: further loads are cache hits again.
    (void)manager.load<DummyAsset>("meshes/late.gltf", loader);
    EXPECT_EQ(attempts, 2);
}

TEST_F(AssetManagerCache, RetryThatFailsAgainKeepsTheDefault) {
    const auto failing = [](const std::filesystem::path&) -> std::expected<DummyAsset, Error> {
        return std::unexpected(Error{"still broken"});
    };
    (void)manager.load<DummyAsset>("meshes/broken.gltf", failing);
    const auto again = manager.load<DummyAsset>("meshes/broken.gltf", failing);
    EXPECT_EQ(again.state(), AssetState::failed);
    EXPECT_EQ(again->tag, "fallback");
}

TEST_F(AssetManagerCache, GetFindsCachedAssetsAndNothingForUnknownIds) {
    const auto duck = load_duck();
    const auto found = manager.get<DummyAsset>(duck.id());
    ASSERT_TRUE(found.valid());
    EXPECT_EQ(found->value, 42);
    EXPECT_FALSE(manager.get<DummyAsset>(AssetId{0xDEADBEEF}).valid());
}

// #305: a model overwritten on disk is read again. invalidate() forgets a
// file's assets and its `#` sub-assets (other files keep theirs; handles
// already held keep their data); refresh_source() does it when the file's
// size or modification time changed since the previous call.
TEST_F(AssetManagerCache, InvalidateForgetsAFileAndItsSubAssetsOnly) {
    int loads = 0;
    const auto load = [&](const std::string& key, int value) {
        return manager.load<DummyAsset>(key, [&, value](const std::filesystem::path&) -> std::expected<DummyAsset, Error> {
            ++loads;
            return DummyAsset{value, key};
        });
    };
    const auto mesh = load("models/hero.glb#mesh0.prim0", 1);
    (void)load("models/hero.glb#img0", 2);
    (void)load("models/hero.glb2#mesh0", 3); // another file sharing the prefix
    (void)manager.load<int>("models/hero.glb#clip0", [](const std::filesystem::path&) -> std::expected<int, Error> {
        return 7;
    });
    EXPECT_EQ(manager.invalidate("./models//hero.glb"), 3U) << "every type, normalised path";
    EXPECT_EQ(mesh->value, 1) << "a held handle keeps its data";
    loads = 0;
    EXPECT_EQ(load("models/hero.glb#mesh0.prim0", 10)->value, 10) << "the next load reads again";
    EXPECT_EQ(load("models/hero.glb2#mesh0", 30)->value, 3) << "the other file stayed cached";
    EXPECT_EQ(loads, 1);
}

TEST_F(AssetManagerCache, RefreshSourceInvalidatesOnlyWhenTheFileChanged) {
    // Unique per run: concurrent test processes must not share it.
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() /
        ("quat_refresh_source_test_" + std::to_string(std::random_device{}()));
    std::filesystem::create_directories(dir);
    const std::filesystem::path file = dir / "hero.glb";
    const auto write = [&](const std::string& bytes) {
        std::ofstream(file, std::ios::binary | std::ios::trunc) << bytes;
    };
    write("one");
    const auto mesh = [&] {
        return manager.load<DummyAsset>("hero.glb#mesh0", [](const std::filesystem::path&) -> std::expected<DummyAsset, Error> {
            return DummyAsset{1, "mesh"};
        });
    };
    EXPECT_EQ(manager.refresh_source("hero.glb", file), 0U) << "first sight";
    (void)mesh();
    EXPECT_EQ(manager.refresh_source("hero.glb", file), 0U) << "unchanged";
    write("longer"); // the size differs whatever the clock's resolution
    EXPECT_EQ(manager.refresh_source("hero.glb", file), 1U);
    EXPECT_EQ(manager.refresh_source("hero.glb", file), 0U) << "the new stamp is recorded";
    EXPECT_EQ(manager.refresh_source("hero.glb", dir / "missing.glb"), 0U);
    std::filesystem::remove_all(dir);
}

} // namespace
