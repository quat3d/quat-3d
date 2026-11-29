// Crash-safe file replacement (engine/core/durable_file.hpp): the round trip,
// replacing an existing file without leftovers, and cleaning up temporary
// files that a crashed writer left behind without touching a live writer's.

#include <chrono>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <vector>

#include <gtest/gtest.h>

#include "engine/core/durable_file.hpp"
#include "support/expect_ok.hpp"
#include "support/temp_dir.hpp"

namespace {

namespace fs = std::filesystem;
using engine::core::remove_stale_temp_files;
using engine::core::write_file_durably;

std::vector<std::byte> bytes_of(const std::string& text) {
    std::vector<std::byte> out(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) out[i] = static_cast<std::byte>(text[i]);
    return out;
}

std::string read_text(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

std::vector<std::string> names_in(const fs::path& dir) {
    std::vector<std::string> names;
    for (const auto& e : fs::directory_iterator(dir)) names.push_back(e.path().filename().string());
    return names;
}

void touch(const fs::path& path) { std::ofstream(path, std::ios::binary) << "x"; }

TEST(DurableFile, WritesReplacesAndCreatesTheDirectory) {
    quat::test::TempDir root("durable_file");
    const fs::path file = root.path() / "a" / "b" / "data.bin";
    ASSERT_OK(write_file_durably(file, bytes_of("first")));
    EXPECT_EQ(read_text(file), "first");
    ASSERT_OK(write_file_durably(file, bytes_of("second, longer")));
    EXPECT_EQ(read_text(file), "second, longer");
    ASSERT_OK(write_file_durably(file, {}));
    EXPECT_EQ(read_text(file), "");
    EXPECT_EQ(names_in(file.parent_path()), std::vector<std::string>{"data.bin"});
}

TEST(DurableFile, FailsWhenTheDirectoryCannotBeCreated) {
    quat::test::TempDir root("durable_file_fail");
    touch(root.path() / "plain");
    EXPECT_FALSE(write_file_durably(root.path() / "plain" / "data.bin", bytes_of("x")));
}

TEST(DurableFile, RemovesOnlyOldTemporaryFilesOfThatFile) {
    quat::test::TempDir root("durable_file_stale");
    const fs::path file = root.path() / "data.bin";
    const fs::path old_tmp = root.path() / "data.bin.tmp-123-0";
    const fs::path fresh_tmp = root.path() / "data.bin.tmp-456-0";
    const fs::path other_tmp = root.path() / "other.bin.tmp-123-0";
    for (const fs::path& p : {file, old_tmp, fresh_tmp, other_tmp}) touch(p);
    const auto an_hour_ago = fs::file_time_type::clock::now() - std::chrono::hours(1);
    std::error_code ec;
    fs::last_write_time(old_tmp, an_hour_ago, ec);
    ASSERT_FALSE(ec) << ec.message();
    fs::last_write_time(other_tmp, an_hour_ago, ec);
    ASSERT_FALSE(ec) << ec.message();

    EXPECT_EQ(remove_stale_temp_files(file, std::chrono::minutes(10)), 1U);
    EXPECT_FALSE(fs::exists(old_tmp));
    EXPECT_TRUE(fs::exists(fresh_tmp)); // may be a writer at work
    EXPECT_TRUE(fs::exists(other_tmp)); // another file's
    EXPECT_TRUE(fs::exists(file));

    EXPECT_EQ(remove_stale_temp_files(root.path() / "missing" / "x.bin", std::chrono::seconds(0)),
              0U);
}

} // namespace
