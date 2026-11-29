// A VkPipelineCache persisted to disk and handed back (issue #76): a cache
// that built real pipelines (the wind-field pass's) saves a blob the driver
// produced; the next cache loads it; corrupt and foreign files (a single
// flipped byte included) fall back to an empty cache before the driver sees
// them; autosave writes on a worker thread; nothing is saved after
// disable_persistence() or when no pipeline was built.

#include <chrono>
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

// The driver blob inside a saved file, or empty if the file does not decode.
std::vector<std::byte> payload_of(const quat::test::GpuContext& g, const fs::path& file) {
    const std::vector<std::byte> bytes = read_all(file);
    auto payload = rhi::decode_pipeline_cache_file(bytes, rhi::pipeline_cache_identity(g.device));
    if (!payload) {
        ADD_FAILURE() << payload.error().message;
        return {};
    }
    return {payload->begin(), payload->end()};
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
    const std::vector<std::byte> blob = payload_of(*g, *file);
    ASSERT_GE(blob.size(), rhi::k_pipeline_cache_header_bytes);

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
    constexpr std::size_t k_env = rhi::k_pipeline_cache_envelope_bytes;
    ASSERT_GE(good.size(), k_env + rhi::k_pipeline_cache_header_bytes);

    struct Bad {
        std::vector<std::byte> bytes;
        const char*            reason; // in load_status().ignored_because
    };
    std::vector<Bad> bad;
    // One flipped bit in the driver's data, its header or its last byte: the
    // envelope's hash catches it, so the driver never sees the blob (which
    // would say "the driver refused" instead).
    for (const std::size_t at : {k_env, k_env + 16, good.size() - 1}) {
        auto flipped = good;
        flipped[at] ^= std::byte{0x01};
        bad.push_back({flipped, "hash mismatch"});
    }
    bad.push_back({{good.begin(), good.end() - 1}, "follow the header"}); // truncated
    bad.push_back({{good.begin(), good.begin() + 20}, "shorter than"});    // torn header
    auto uuid = good;
    uuid[40] ^= std::byte{0xFF}; // another driver build
    bad.push_back({uuid, "UUID"});
    auto driver = good;
    driver[32] ^= std::byte{0x01}; // the same GPU after a driver update
    bad.push_back({driver, "driver version"});
    // A bare driver blob, as the first version of #76 wrote: refused as not
    // our format, by its magic, or, where the driver's blob is shorter than
    // our header (lavapipe's is its 32-byte header alone), by its size.
    bad.push_back({{good.begin() + k_env, good.end()}, "pipeline cache file"});
    bad.push_back({std::vector<std::byte>(good.size(), std::byte{0xCD}), "magic"}); // garbage

    for (std::size_t i = 0; i < bad.size(); ++i) {
        write_all(*file, bad[i].bytes);
        auto cache = rhi::PipelineCache::create(g->device, {.file = *file});
        ASSERT_OK(cache) << i;
        EXPECT_FALSE(cache->load_status().loaded) << i;
        EXPECT_NE(cache->load_status().ignored_because.find(bad[i].reason), std::string::npos)
            << i << ": " << cache->load_status().ignored_because;
        build_pipelines(*g, *cache); // an empty cache works
    } // each destroyed cache saves a fresh, valid file over the bad one
    EXPECT_FALSE(payload_of(*g, *file).empty());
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

TEST(GpuPipelineCachePersist, AutosaveWritesOnAWorkerAndSaveWaitsForIt) {
    QUAT_REQUIRE_GPU(g);
    quat::test::TempDir root("pipeline_cache_autosave");
    auto file = rhi::pipeline_cache_file_for(g->device, root.path(), {});
    ASSERT_OK(file);
    // A temporary file a crashed save left behind long ago.
    fs::path stale = *file;
    stale += ".tmp-1-0";
    write_all(stale, std::vector<std::byte>(8, std::byte{0}));
    std::error_code ec;
    fs::last_write_time(stale, fs::file_time_type::clock::now() - std::chrono::hours(1), ec);
    ASSERT_FALSE(ec) << ec.message();

    auto cache = rhi::PipelineCache::create(
        g->device, {.file = *file, .autosave_interval = std::chrono::seconds(0)});
    ASSERT_OK(cache);
    EXPECT_FALSE(fs::exists(stale));
    cache->autosave(std::chrono::steady_clock::now()); // nothing built: nothing to write
    auto none = cache->save();
    ASSERT_OK(none);
    EXPECT_FALSE(*none);
    EXPECT_FALSE(fs::exists(*file));

    build_pipelines(*g, *cache);
    cache->autosave(std::chrono::steady_clock::now()); // snapshot here, write on a worker
    auto after = cache->save(); // waits for the worker; nothing new to write
    ASSERT_OK(after);
    EXPECT_FALSE(*after);
    EXPECT_FALSE(payload_of(*g, *file).empty());
}

TEST(GpuPipelineCachePersist, ARelativeDirectoryOverrideIsRefused) {
    QUAT_REQUIRE_GPU(g);
    auto file = rhi::pipeline_cache_file_for(g->device, fs::path("relative/dir"), {});
    ASSERT_FALSE(file);
    EXPECT_NE(file.error().message.find("relative"), std::string::npos);
}

} // namespace
