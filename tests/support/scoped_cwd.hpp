#pragma once

// Makes `dir` the working directory for one scope and restores the previous
// one afterwards: scene files name their assets relative to the project
// root, which the game makes its working directory (app/asset_root.cpp).

#include <filesystem>
#include <system_error>

#include <gtest/gtest.h>

namespace quat::test {

class ScopedCwd {
public:
    explicit ScopedCwd(const std::filesystem::path& dir) {
        std::error_code ec;
        old_ = std::filesystem::current_path(ec);
        std::filesystem::current_path(dir, ec);
        ok_ = !ec;
        EXPECT_TRUE(ok_) << "cannot enter " << dir << ": " << ec.message();
    }
    ~ScopedCwd() {
        std::error_code ec;
        if (ok_) std::filesystem::current_path(old_, ec);
    }
    ScopedCwd(const ScopedCwd&) = delete;
    ScopedCwd& operator=(const ScopedCwd&) = delete;

private:
    std::filesystem::path old_;
    bool                  ok_ = false;
};

} // namespace quat::test
