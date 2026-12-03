// Parallax height maps on the uncooked load path (#459): an image referenced
// only from a material's quat_parallax extras is single-channel data, so a
// KTX2 / Basis height map transcodes to BC4 at load exactly as the cooker
// would treat it, not to the BC7 colour default.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <fastgltf/core.hpp>
#include <gtest/gtest.h>

#include "engine/cook/gltf_cooker.hpp"
#include "engine/scene/gltf_loader.hpp"
#include "scene/gltf/internal.hpp"
#include "support/expect_ok.hpp"
#include "support/temp_dir.hpp"

namespace {

namespace a = engine::asset;
namespace fs = std::filesystem;
namespace g = engine::scene::gltf_detail;

constexpr std::uint32_t k_size = 32;
constexpr engine::rhi::TextureCaps k_bc{true, false, false};

void write_file(const fs::path& p, const void* data, std::size_t size) {
    std::ofstream f(p, std::ios::binary);
    f.write(static_cast<const char*>(data), static_cast<std::streamsize>(size));
}

// A grey ramp encoded the way an artist's loose KTX2 would be: as colour, so
// its descriptor does not say single-channel and only the material use can.
std::vector<std::byte> height_ktx2() {
    std::vector<std::byte> px(std::size_t{k_size} * k_size * 4);
    for (std::uint32_t i = 0; i < k_size * k_size; ++i) {
        const auto h = static_cast<std::byte>((i % k_size) * 255 / (k_size - 1));
        px[i * 4 + 0] = px[i * 4 + 1] = px[i * 4 + 2] = h;
        px[i * 4 + 3] = std::byte{255};
    }
    engine::cook::TextureCookOptions o;
    o.color_codec = engine::cook::BasisCodec::uastc;
    o.threads = 1;
    auto file = engine::cook::encode_ktx2(px, k_size, k_size, a::TextureRole::color,
                                          a::TextureColorSpace::linear, o);
    EXPECT_TRUE(file.has_value()) << (file ? "" : file.error().message);
    return file ? *file : std::vector<std::byte>{};
}

fs::path write_gltf(const fs::path& dir) {
    const std::vector<std::byte> ktx2 = height_ktx2();
    write_file(dir / "height.ktx2", ktx2.data(), ktx2.size());
    const std::string text =
        R"({"asset":{"version":"2.0"},)"
        R"("extensionsUsed":["KHR_texture_basisu"],"extensionsRequired":["KHR_texture_basisu"],)"
        R"("images":[{"uri":"height.ktx2","mimeType":"image/ktx2"}],)"
        R"("textures":[{"extensions":{"KHR_texture_basisu":{"source":0}}}],)"
        R"("materials":[{"extras":{"quat_parallax":)"
        R"({"height_texture":{"index":0},"scale":0.02}}}]})";
    const fs::path path = dir / "relief.gltf";
    write_file(path, text.data(), text.size());
    return path;
}

TEST(GltfParallaxTexture, ExtrasOnlyHeightMapLoadsSingleChannel) {
    const quat::test::TempDir dir("gltf-parallax-tex");
    const fs::path path = write_gltf(dir.path());
    auto data = fastgltf::GltfDataBuffer::FromPath(path);
    ASSERT_EQ(data.error(), fastgltf::Error::None);
    g::GltfExtras extras;
    auto asset = g::parse_gltf(data.get(), dir.path(), &extras, dir.path());
    ASSERT_OK(asset);

    auto with = g::extract_textures(*asset, k_bc, {}, &extras);
    ASSERT_OK(with);
    ASSERT_EQ(with->size(), 1U);
    EXPECT_EQ((*with)[0].format, a::TexelFormat::bc4);
    EXPECT_EQ((*with)[0].swizzle, a::TextureSwizzle::rrr1);

    // Without the extras the material use is unknown and the image is colour.
    auto without = g::extract_textures(*asset, k_bc);
    ASSERT_OK(without);
    EXPECT_EQ((*without)[0].format, a::TexelFormat::bc7);
}

} // namespace
