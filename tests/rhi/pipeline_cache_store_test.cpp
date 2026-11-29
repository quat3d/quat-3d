// On-disk pipeline cache files (issue #76): the envelope and header checks
// that keep an untrusted file away from the driver, the per-user location,
// and the crash-safe file round trip. The GPU round trip is in
// tests/render/pipeline_cache_persist_gpu_test.cpp.

#include <algorithm>
#include <array>
#include <chrono>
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
    id.driver_version = 0x01020304;
    for (std::size_t i = 0; i < id.uuid.size(); ++i) {
        id.uuid[i] = static_cast<std::uint8_t>(0xA0 + i);
    }
    return id;
}

void put_le(std::vector<std::byte>& blob, std::size_t offset, std::uint64_t v, std::size_t n) {
    for (std::size_t i = 0; i < n; ++i) {
        blob[offset + i] = static_cast<std::byte>((v >> (8U * i)) & 0xFFU);
    }
}

void put_le32(std::vector<std::byte>& blob, std::size_t offset, std::uint32_t v) {
    put_le(blob, offset, v, 4);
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

std::string decode_error(std::span<const std::byte> file,
                         const rhi::PipelineCacheIdentity& id = test_identity()) {
    auto r = rhi::decode_pipeline_cache_file(file, id);
    return r ? std::string() : r.error().message;
}

constexpr std::size_t k_env = rhi::k_pipeline_cache_envelope_bytes;

TEST(PipelineCacheEnvelope, RoundTripsThePayload) {
    const auto payload = make_blob(test_identity(), 300);
    const auto file = rhi::encode_pipeline_cache_file(payload, test_identity());
    ASSERT_EQ(file.size(), k_env + payload.size());
    // "QPCC", version 1, then the payload size.
    EXPECT_EQ(file[0], std::byte{'Q'});
    EXPECT_EQ(file[1], std::byte{'P'});
    EXPECT_EQ(file[2], std::byte{'C'});
    EXPECT_EQ(file[3], std::byte{'C'});
    EXPECT_EQ(file[4], std::byte{1});
    EXPECT_EQ(file[8], std::byte{static_cast<std::uint8_t>(payload.size() & 0xFFU)});
    auto decoded = rhi::decode_pipeline_cache_file(file, test_identity());
    ASSERT_OK(decoded);
    EXPECT_TRUE(std::equal(decoded->begin(), decoded->end(), payload.begin(), payload.end()));
}

// The case the envelope exists for: a valid driver header with a damaged
// body. Without the hash the driver would be handed it (VUID-00769).
TEST(PipelineCacheEnvelope, RejectsAnyFlippedPayloadByte) {
    const auto payload = make_blob(test_identity(), 200);
    const auto good = rhi::encode_pipeline_cache_file(payload, test_identity());
    for (std::size_t i = k_env; i < good.size(); i += 7) {
        auto file = good;
        file[i] ^= std::byte{0x10};
        EXPECT_NE(decode_error(file).find("hash mismatch"), std::string::npos) << i;
    }
    auto last = good;
    last.back() ^= std::byte{0x01};
    EXPECT_NE(decode_error(last).find("hash mismatch"), std::string::npos);
}

TEST(PipelineCacheEnvelope, RejectsTruncatedAndExtendedFiles) {
    const auto good =
        rhi::encode_pipeline_cache_file(make_blob(test_identity(), 64), test_identity());
    for (const std::size_t n : {std::size_t{0}, std::size_t{10}, k_env - 1}) {
        EXPECT_NE(decode_error(std::span(good).first(n)).find("shorter than its 56-byte header"),
                  std::string::npos)
            << n;
    }
    for (const std::size_t n : {k_env, k_env + 31, good.size() - 1}) {
        EXPECT_NE(decode_error(std::span(good).first(n)).find("follow the header"),
                  std::string::npos)
            << n;
    }
    auto longer = good;
    longer.push_back(std::byte{0});
    EXPECT_NE(decode_error(longer).find("follow the header"), std::string::npos);
}

TEST(PipelineCacheEnvelope, RejectsAChangedSizeField) {
    const auto good =
        rhi::encode_pipeline_cache_file(make_blob(test_identity(), 64), test_identity());
    for (const std::uint64_t size : {std::uint64_t{0}, std::uint64_t{95}, std::uint64_t{97},
                                     std::uint64_t{1} << 40U, ~std::uint64_t{0}}) {
        auto file = good;
        put_le(file, 8, size, 8);
        EXPECT_NE(decode_error(file).find("follow the header"), std::string::npos) << size;
    }
}

TEST(PipelineCacheEnvelope, RejectsAnotherFormatDeviceDriverOrBuild) {
    const auto good =
        rhi::encode_pipeline_cache_file(make_blob(test_identity(), 64), test_identity());
    struct Case {
        std::size_t offset;
        const char* expect;
    };
    for (const Case c : {Case{0, "magic"}, Case{4, "version"}, Case{24, "not this GPU"},
                         Case{28, "not this GPU"}, Case{32, "driver version"},
                         Case{36, "-bit build"}, Case{40, "UUID"}, Case{55, "UUID"},
                         Case{16, "hash mismatch"}}) {
        auto file = good;
        file[c.offset] ^= std::byte{0x01};
        EXPECT_NE(decode_error(file).find(c.expect), std::string::npos)
            << c.offset << ": " << decode_error(file);
    }
    // A driver update (same device, new driverVersion) invalidates the file.
    auto updated = test_identity();
    updated.driver_version += 1;
    EXPECT_NE(decode_error(good, updated).find("driver version"), std::string::npos);
}

TEST(PipelineCacheEnvelope, StillChecksThePayloadsOwnHeader) {
    // An envelope that is self-consistent around a foreign driver blob (as a
    // crafted file could be): the driver header check still refuses it.
    auto foreign = make_blob(test_identity(), 64);
    foreign[16] ^= std::byte{0x01};
    const auto file = rhi::encode_pipeline_cache_file(foreign, test_identity());
    EXPECT_NE(decode_error(file).find("pipeline cache UUID"), std::string::npos);
}

TEST(PipelineCacheStore, FileRoundTripIsAtomicAndCreatesTheDirectory) {
    quat::test::TempDir root("pipeline_cache_store");
    const fs::path file = root.path() / "nested" / "dir" / "pipelines.bin";
    const auto blob = make_blob(test_identity(), 200);
    ASSERT_OK(rhi::write_pipeline_cache_file(file, blob, test_identity()));
    auto read = rhi::read_pipeline_cache_file(file, test_identity());
    ASSERT_OK(read);
    EXPECT_EQ(*read, blob);
    EXPECT_EQ(fs::file_size(file), k_env + blob.size());

    // Replacing an existing file, and no temporary file left behind.
    const auto bigger = make_blob(test_identity(), 999);
    ASSERT_OK(rhi::write_pipeline_cache_file(file, bigger, test_identity()));
    read = rhi::read_pipeline_cache_file(file, test_identity());
    ASSERT_OK(read);
    EXPECT_EQ(*read, bigger);
    std::size_t entries = 0;
    for (const auto& e : fs::directory_iterator(file.parent_path())) {
        (void)e;
        ++entries;
    }
    EXPECT_EQ(entries, 1U);
}

TEST(PipelineCacheStore, WritingRefusesWhatTheNextRunWouldRefuse) {
    quat::test::TempDir root("pipeline_cache_store_refuse");
    const fs::path file = root.path() / "pipelines.bin";
    auto foreign = make_blob(test_identity());
    foreign[8] ^= std::byte{0x01};
    EXPECT_FALSE(rhi::write_pipeline_cache_file(file, foreign, test_identity()));
    EXPECT_FALSE(rhi::write_pipeline_cache_file(file, std::span(foreign).first(8),
                                                test_identity()));
    EXPECT_FALSE(fs::exists(file));
}

TEST(PipelineCacheStore, ReadingRejectsMissingCorruptForeignAndOversizeFiles) {
    quat::test::TempDir root("pipeline_cache_store_bad");
    EXPECT_FALSE(rhi::read_pipeline_cache_file(root.path() / "missing.bin", test_identity()));

    const auto good = rhi::encode_pipeline_cache_file(make_blob(test_identity()), test_identity());

    const fs::path truncated = root.path() / "truncated.bin";
    write_bytes(truncated, std::span(good).first(good.size() - 5));
    auto r = rhi::read_pipeline_cache_file(truncated, test_identity());
    ASSERT_FALSE(r);
    EXPECT_NE(r.error().message.find("follow the header"), std::string::npos);

    const fs::path flipped = root.path() / "flipped.bin";
    auto damaged = good;
    damaged[k_env + 40] ^= std::byte{0x04}; // inside the driver's data
    write_bytes(flipped, damaged);
    r = rhi::read_pipeline_cache_file(flipped, test_identity());
    ASSERT_FALSE(r);
    EXPECT_NE(r.error().message.find("hash mismatch"), std::string::npos);

    // A bare driver blob, as the first version of #76 wrote: not our format.
    const fs::path bare = root.path() / "bare.bin";
    write_bytes(bare, make_blob(test_identity()));
    r = rhi::read_pipeline_cache_file(bare, test_identity());
    ASSERT_FALSE(r);
    EXPECT_NE(r.error().message.find("magic"), std::string::npos);

    // Over the size cap: refused from its size, before anything is read
    // (a sparse file, so the test writes almost nothing).
    const fs::path oversize = root.path() / "oversize.bin";
    write_bytes(oversize, good);
    std::error_code ec;
    fs::resize_file(oversize, rhi::k_max_pipeline_cache_bytes + k_env + 1, ec);
    ASSERT_FALSE(ec) << ec.message();
    r = rhi::read_pipeline_cache_file(oversize, test_identity());
    ASSERT_FALSE(r);
    EXPECT_NE(r.error().message.find("limit"), std::string::npos);
}

TEST(PipelineCacheStore, StaleTemporaryFilesOfACrashedSaveAreRemoved) {
    quat::test::TempDir root("pipeline_cache_store_tmp");
    const fs::path file = root.path() / "pipelines.bin";
    const fs::path stale = root.path() / "pipelines.bin.tmp-42-0";
    const fs::path live = root.path() / "pipelines.bin.tmp-43-0";
    write_bytes(stale, make_blob(test_identity()));
    write_bytes(live, make_blob(test_identity()));
    std::error_code ec;
    fs::last_write_time(stale, fs::file_time_type::clock::now() - std::chrono::hours(2), ec);
    ASSERT_FALSE(ec) << ec.message();
    EXPECT_EQ(rhi::remove_stale_pipeline_cache_temps(file), 1U);
    EXPECT_FALSE(fs::exists(stale));
    EXPECT_TRUE(fs::exists(live));
}

} // namespace
