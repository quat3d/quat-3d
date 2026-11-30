// #236: the window icon defaults to the quat-3d icon, the same generated
// image the executables and the app bundle use. The engine's data root (the
// source tree in tests) must hold it; scripts/gen-branding-icons.py --check
// (the branding_icons CTest) verifies it matches the SVG.

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>

#include <gtest/gtest.h>

#include "app/window_icon.hpp"

namespace {

TEST(WindowIcon, DefaultIsTheQuat3dIconUnderTheDataRoot) {
    const std::filesystem::path icon = quat::app::default_window_icon(QUAT_PROJECT_ROOT);
    EXPECT_EQ(icon.filename(), "quat-3d-256.png");
    ASSERT_TRUE(std::filesystem::is_regular_file(icon)) << icon;

    // A 256x256 PNG: signature, then the IHDR's big-endian width / height.
    std::ifstream in(icon, std::ios::binary);
    std::array<unsigned char, 24> head{};
    in.read(reinterpret_cast<char*>(head.data()), head.size());
    ASSERT_TRUE(in.good());
    const std::array<unsigned char, 8> signature{0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    for (std::size_t i = 0; i < signature.size(); ++i) EXPECT_EQ(head[i], signature[i]) << i;
    const auto be32 = [&](std::size_t at) {
        return (std::uint32_t{head[at]} << 24) | (std::uint32_t{head[at + 1]} << 16) |
               (std::uint32_t{head[at + 2]} << 8) | std::uint32_t{head[at + 3]};
    };
    EXPECT_EQ(be32(16), 256U);
    EXPECT_EQ(be32(20), 256U);
}

} // namespace
