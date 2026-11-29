// On-disk pipeline cache blobs (issue #76): the header checks that keep an
// untrusted file away from the driver, the per-user location, and the atomic
// file round trip. The GPU round trip is in
// tests/render/pipeline_cache_persist_gpu_test.cpp.

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <span>
#include <string>
#include <system_error>
#include <vector>

#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/rhi/pipeline_cache_store.hpp"
#include "support/expect_ok.hpp"
#include "support/temp_dir.hpp"

namespace {

namespace fs = std::filesystem;
namespace rhi = engine::rhi;

rhi::PipelineCacheIdentity test_identity() {
    rhi::PipelineCacheIdentity id;
    id.vendor_id = 0x10005;
    id.device_id = 0x0000;
    for (std::size_t i = 0; i < id.uuid.size(); ++i) {
        id.uuid[i] = static_cast<std::uint8_t>(0xA0 + i);
    }
    return id;
}

void put_le32(std::vector<std::byte>& blob, std::size_t offset, std::uint32_t v) {
    for (std::size_t i = 0; i < 4; ++i) {
        blob[offset + i] = static_cast<std::byte>((v >> (8U * i)) & 0xFFU);
    }
}

// A well-formed blob for `id`: the 32-byte header and `payload` driver bytes.
std::vector<std::byte> make_blob(const rhi::PipelineCacheIdentity& id, std::size_t payload = 64) {
    std::vector<std::byte> blob(rhi::k_pipeline_cache_header_bytes + payload, std::byte{0x5A});
    put_le32(blob, 0, static_cast<std::uint32_t>(rhi::k_pipeline_cache_header_bytes));
    put_le32(blob, 4, static_cast<std::uint32_t>(VK_PIPELINE_CACHE_HEADER_VERSION_ONE));
    put_le32(blob, 8, id.vendor_id);
    put_le32(blob, 12, id.device_id);
    for (std::size_t i = 0; i < id.uuid.size(); ++i) blob[16 + i] = std::byte{id.uuid[i]};
    return blob;
}

std::string error_of(std::span<const std::byte> blob) {
    auto r = rhi::validate_pipeline_cache_blob(blob, test_identity());
    return r ? std::string() : r.error().message;
}

void write_bytes(const fs::path& path, std::span<const std::byte> bytes) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(bytes.data()),
              static_cast<std::streamsize>(bytes.size()));
}

TEST(PipelineCacheStore, AcceptsAWellFormedBlobForThisDevice) {
    const auto blob = make_blob(test_identity());
    EXPECT_OK(rhi::validate_pipeline_cache_blob(blob, test_identity()));
    // A header-only blob (an empty driver cache) is valid too.
    EXPECT_OK(rhi::validate_pipeline_cache_blob(make_blob(test_identity(), 0), test_identity()));
}

TEST(PipelineCacheStore, RejectsTruncatedBlobs) {
    const auto blob = make_blob(test_identity());
    EXPECT_NE(error_of({}), "");
    for (const std::size_t n : {std::size_t{1}, std::size_t{4}, std::size_t{16}, std::size_t{31}}) {
        EXPECT_NE(error_of(std::span(blob).first(n)).find("shorter than its 32-byte header"),
                  std::string::npos)
            << n;
    }
}

TEST(PipelineCacheStore, RejectsHeaderSizesOutsideTheBlob) {
    auto small = make_blob(test_identity());
    put_le32(small, 0, 16); // shorter than VkPipelineCacheHeaderVersionOne
    EXPECT_NE(error_of(small).find("header size 16"), std::string::npos);

    auto past_end = make_blob(test_identity(), 8);
    put_le32(past_end, 0, 4096); // claims more header than there are bytes
    EXPECT_NE(error_of(past_end).find("header size 4096"), std::string::npos);

    auto huge = make_blob(test_identity());
    put_le32(huge, 0, 0xFFFFFFFFU);
    EXPECT_NE(error_of(huge), "");
}

TEST(PipelineCacheStore, RejectsOtherHeaderVersions) {
    auto blob = make_blob(test_identity());
    put_le32(blob, 4, 2);
    EXPECT_NE(error_of(blob).find("VK_PIPELINE_CACHE_HEADER_VERSION_ONE"), std::string::npos);
}

TEST(PipelineCacheStore, RejectsAnotherVendorOrDevice) {
    auto vendor = make_blob(test_identity());
    put_le32(vendor, 8, 0x10DE);
    EXPECT_NE(error_of(vendor).find("not this GPU"), std::string::npos);

    auto device = make_blob(test_identity());
    put_le32(device, 12, 0x2204);
    EXPECT_NE(error_of(device).find("not this GPU"), std::string::npos);
}

TEST(PipelineCacheStore, RejectsAnotherDriversUuid) {
    for (const std::size_t byte : {std::size_t{0}, std::size_t{7}, std::size_t{15}}) {
        auto blob = make_blob(test_identity());
        blob[16 + byte] ^= std::byte{0x01};
        EXPECT_NE(error_of(blob).find("UUID"), std::string::npos) << byte;
    }
}

TEST(PipelineCacheStore, RejectsCorruptBytes) {
    // Not a pipeline cache at all: text where the header should be.
    const std::string text = "this is not a pipeline cache, just some text in a file";
    std::vector<std::byte> blob(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) blob[i] = static_cast<std::byte>(text[i]);
    EXPECT_NE(error_of(blob), "");
    // All zeros and all ones.
    EXPECT_NE(error_of(std::vector<std::byte>(64, std::byte{0x00})), "");
    EXPECT_NE(error_of(std::vector<std::byte>(64, std::byte{0xFF})), "");
}

TEST(PipelineCacheStore, FileNameNamesTheDevice) {
    EXPECT_EQ(rhi::pipeline_cache_file_name(test_identity()),
              "pipelines-00010005-00000000-a0a1a2a3a4a5a6a7a8a9aaabacadaeaf.bin");
}

TEST(PipelineCacheStore, DefaultDirectoryFollowsThePlatformRules) {
    rhi::PipelineCacheDirEnv env;
    EXPECT_FALSE(rhi::default_pipeline_cache_dir(env)); // nothing known: an error
#if defined(_WIN32)
    env.local_app_data = fs::path("C:/Users/u/AppData/Local");
    auto dir = rhi::default_pipeline_cache_dir(env);
    ASSERT_OK(dir);
    EXPECT_EQ(*dir, fs::path("C:/Users/u/AppData/Local") / "quat-3d" / "pipeline-cache");
#elif defined(__APPLE__)
    env.home = fs::path("/Users/u");
    auto dir = rhi::default_pipeline_cache_dir(env);
    ASSERT_OK(dir);
    EXPECT_EQ(*dir, fs::path("/Users/u/Library/Caches/quat-3d/pipeline-cache"));
#else
    env.home = fs::path("/home/u");
    auto dir = rhi::default_pipeline_cache_dir(env);
    ASSERT_OK(dir);
    EXPECT_EQ(*dir, fs::path("/home/u/.cache/quat-3d/pipeline-cache"));
    env.xdg_cache_home = fs::path("relative/cache"); // relative: ignored (XDG spec)
    dir = rhi::default_pipeline_cache_dir(env);
    ASSERT_OK(dir);
    EXPECT_EQ(*dir, fs::path("/home/u/.cache/quat-3d/pipeline-cache"));
    env.xdg_cache_home = fs::path("/var/cache/u");
    dir = rhi::default_pipeline_cache_dir(env);
    ASSERT_OK(dir);
    EXPECT_EQ(*dir, fs::path("/var/cache/u/quat-3d/pipeline-cache"));
#endif
}

TEST(PipelineCacheStore, FileRoundTripIsAtomicAndCreatesTheDirectory) {
    quat::test::TempDir root("pipeline_cache_store");
    const fs::path file = root.path() / "nested" / "dir" / "pipelines.bin";
    const auto blob = make_blob(test_identity(), 200);
    ASSERT_OK(rhi::write_pipeline_cache_file(file, blob));
    auto read = rhi::read_pipeline_cache_file(file, test_identity());
    ASSERT_OK(read);
    EXPECT_EQ(*read, blob);

    // Replacing an existing file, and no temporary file left behind.
    const auto bigger = make_blob(test_identity(), 999);
    ASSERT_OK(rhi::write_pipeline_cache_file(file, bigger));
    read = rhi::read_pipeline_cache_file(file, test_identity());
    ASSERT_OK(read);
    EXPECT_EQ(read->size(), bigger.size());
    std::size_t entries = 0;
    for (const auto& e : fs::directory_iterator(file.parent_path())) {
        (void)e;
        ++entries;
    }
    EXPECT_EQ(entries, 1U);
}

TEST(PipelineCacheStore, ReadingRejectsMissingCorruptForeignAndOversizeFiles) {
    quat::test::TempDir root("pipeline_cache_store_bad");
    EXPECT_FALSE(rhi::read_pipeline_cache_file(root.path() / "missing.bin", test_identity()));

    const fs::path truncated = root.path() / "truncated.bin";
    const auto blob = make_blob(test_identity());
    write_bytes(truncated, std::span(blob).first(20));
    EXPECT_FALSE(rhi::read_pipeline_cache_file(truncated, test_identity()));

    const fs::path foreign = root.path() / "foreign.bin";
    auto other = make_blob(test_identity());
    other[20] ^= std::byte{0x80}; // another driver's UUID
    write_bytes(foreign, other);
    auto r = rhi::read_pipeline_cache_file(foreign, test_identity());
    ASSERT_FALSE(r);
    EXPECT_NE(r.error().message.find("UUID"), std::string::npos);

    // Over the size cap: refused from its size, before anything is read
    // (a sparse file, so the test writes almost nothing).
    const fs::path oversize = root.path() / "oversize.bin";
    write_bytes(oversize, blob);
    std::error_code ec;
    fs::resize_file(oversize, rhi::k_max_pipeline_cache_bytes + 1, ec);
    ASSERT_FALSE(ec) << ec.message();
    r = rhi::read_pipeline_cache_file(oversize, test_identity());
    ASSERT_FALSE(r);
    EXPECT_NE(r.error().message.find("limit"), std::string::npos);
}

} // namespace
