// A VkPipelineCache persisted to disk and handed back (issue #76): a cache
// that built real pipelines (the wind-field pass's) saves a blob the driver
// produced; the next cache loads it; corrupt and foreign files fall back to
// an empty cache without an error; nothing is saved after
// disable_persistence() or when no pipeline was built.

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <span>
#include <string>
#include <system_error>
#include <vector>

#include <gtest/gtest.h>

#include "engine/renderer/wind_field_pass.hpp"
#include "engine/rhi/pipeline_cache.hpp"
#include "engine/rhi/pipeline_cache_store.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/temp_dir.hpp"

namespace {

namespace fs = std::filesystem;
namespace rhi = engine::rhi;
namespace r = engine::renderer;

std::vector<std::byte> read_all(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::vector<char> chars((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::vector<std::byte> out(chars.size());
    for (std::size_t i = 0; i < chars.size(); ++i) out[i] = static_cast<std::byte>(chars[i]);
    return out;
}

void write_all(const fs::path& path, std::span<const std::byte> bytes) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(bytes.data()),
              static_cast<std::streamsize>(bytes.size()));
}

// Builds the wind-field pass's pipelines into `cache` (a private cache, so
// the shared test cache is untouched).
void build_pipelines(const quat::test::GpuContext& g, rhi::PipelineCache& cache) {
    auto pass = r::WindFieldPass::create(g.device, g.allocator, cache, g.shader_dir);
    ASSERT_OK(pass);
}

TEST(GpuPipelineCachePersist, SavedCacheIsLoadedByTheNextRun) {
    QUAT_REQUIRE_GPU(g);
    quat::test::TempDir root("pipeline_cache_persist");
    auto file = rhi::pipeline_cache_file_for(g->device, root.path(), {});
    ASSERT_OK(file);
    EXPECT_EQ(file->parent_path(), root.path());

    {
        auto cache = rhi::PipelineCache::create(g->device, {.file = *file});
        ASSERT_OK(cache);
        EXPECT_FALSE(cache->load_status().loaded); // no file yet
        EXPECT_NE(cache->load_status().ignored_because, "");
        build_pipelines(*g, *cache);
        auto saved = cache->save();
        ASSERT_OK(saved);
        EXPECT_TRUE(*saved);
        auto again = cache->save(); // nothing new since
        ASSERT_OK(again);
        EXPECT_FALSE(*again);
    }
    const std::vector<std::byte> blob = read_all(*file);
    ASSERT_GE(blob.size(), rhi::k_pipeline_cache_header_bytes);
    EXPECT_OK(rhi::validate_pipeline_cache_blob(blob, rhi::pipeline_cache_identity(g->device)));

    // The next run hands the blob to the driver, and pipelines still build.
    auto cache = rhi::PipelineCache::create(g->device, {.file = *file});
    ASSERT_OK(cache);
    EXPECT_TRUE(cache->load_status().loaded) << cache->load_status().ignored_because;
    EXPECT_EQ(cache->load_status().bytes, blob.size());
    build_pipelines(*g, *cache);
}

TEST(GpuPipelineCachePersist, CorruptOrForeignFilesStartEmpty) {
    QUAT_REQUIRE_GPU(g);
    quat::test::TempDir root("pipeline_cache_bad");
    auto file = rhi::pipeline_cache_file_for(g->device, root.path(), {});
    ASSERT_OK(file);

    // A real blob from this device, then damaged copies of it.
    {
        auto cache = rhi::PipelineCache::create(g->device, {.file = *file});
        ASSERT_OK(cache);
        build_pipelines(*g, *cache);
        ASSERT_OK(cache->save());
    }
    const std::vector<std::byte> good = read_all(*file);
    ASSERT_GE(good.size(), rhi::k_pipeline_cache_header_bytes);

    std::vector<std::vector<std::byte>> bad;
    bad.emplace_back(good.begin(), good.begin() + 20); // truncated header
    auto uuid = good;
    uuid[16] ^= std::byte{0xFF}; // another driver build
    bad.push_back(uuid);
    auto vendor = good;
    vendor[8] ^= std::byte{0x01}; // another vendor
    bad.push_back(vendor);
    bad.emplace_back(good.size(), std::byte{0xCD}); // garbage

    for (std::size_t i = 0; i < bad.size(); ++i) {
        write_all(*file, bad[i]);
        auto cache = rhi::PipelineCache::create(g->device, {.file = *file});
        ASSERT_OK(cache) << i;
        EXPECT_FALSE(cache->load_status().loaded) << i;
        EXPECT_NE(cache->load_status().ignored_because, "") << i;
        build_pipelines(*g, *cache); // an empty cache works
    } // each destroyed cache saves a fresh, valid blob over the bad file
    EXPECT_OK(rhi::validate_pipeline_cache_blob(read_all(*file),
                                                rhi::pipeline_cache_identity(g->device)));
}

TEST(GpuPipelineCachePersist, NothingIsSavedWithoutNewPipelinesOrAfterDisabling) {
    QUAT_REQUIRE_GPU(g);
    quat::test::TempDir root("pipeline_cache_nosave");
    auto file = rhi::pipeline_cache_file_for(g->device, root.path(), {});
    ASSERT_OK(file);
    {
        auto cache = rhi::PipelineCache::create(g->device, {.file = *file});
        ASSERT_OK(cache);
    } // no pipeline built: no file
    EXPECT_FALSE(fs::exists(*file));
    {
        auto cache = rhi::PipelineCache::create(g->device, {.file = *file});
        ASSERT_OK(cache);
        build_pipelines(*g, *cache);
        cache->disable_persistence(); // e.g. after a device loss
        auto saved = cache->save();
        ASSERT_OK(saved);
        EXPECT_FALSE(*saved);
    }
    EXPECT_FALSE(fs::exists(*file));
}

} // namespace
