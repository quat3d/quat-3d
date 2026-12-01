// quat-cook --terrain-layer (R26.2): a PBR texture set becomes albedo /
// normal / packed KTX2 files of one power-of-two size with full mip chains,
// normals flipped to +Y along +v, packed R roughness / G occlusion / B height
// (normalised), decodable by the engine's own KTX2 path.

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <span>
#include <string>
#include <cstdlib>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>
#include <stb_image_write.h>

#include "engine/asset/ktx2_texture.hpp"
#include "engine/cook/terrain_layer.hpp"
#include "engine/cook/terrain_set.hpp"
#include "engine/terrain/texture_set.hpp"
#include "support/expect_ok.hpp"

namespace {

namespace fs = std::filesystem;
namespace a = engine::asset;

constexpr int k_src = 64;

void write_png(const fs::path& p, const std::vector<std::uint8_t>& rgba) {
    std::vector<std::uint8_t> png;
    stbi_write_png_to_func(
        [](void* ctx, void* data, int size) {
            auto* out = static_cast<std::vector<std::uint8_t>*>(ctx);
            const auto* b = static_cast<const std::uint8_t*>(data);
            out->insert(out->end(), b, b + size);
        },
        &png, k_src, k_src, 4, rgba.data(), k_src * 4);
    std::ofstream f(p, std::ios::binary);
    f.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
}

std::vector<std::uint8_t> solid(std::uint8_t r, std::uint8_t g, std::uint8_t b) {
    std::vector<std::uint8_t> px(static_cast<std::size_t>(k_src) * k_src * 4);
    for (std::size_t i = 0; i < px.size(); i += 4) {
        px[i] = r;
        px[i + 1] = g;
        px[i + 2] = b;
        px[i + 3] = 255;
    }
    return px;
}

class TerrainLayerCook : public ::testing::Test {
protected:
    fs::path dir;
    void SetUp() override {
        dir = fs::temp_directory_path() /
              ("quat_terrain_layer_" + std::to_string(::testing::UnitTest::GetInstance()->random_seed()));
        fs::remove_all(dir);
        fs::create_directories(dir / "src");
        write_png(dir / "src/albedo.png", solid(200, 120, 60));
        // OpenGL normal tilted toward +Y (up in the image): G above 128.
        write_png(dir / "src/normal.png", solid(128, 200, 220));
        write_png(dir / "src/arm.png", solid(90, 180, 0)); // AO 90, roughness 180
        // Height: a left-to-right ramp (normalised to 0..1 by the cook).
        std::vector<std::uint8_t> h = solid(0, 0, 0);
        for (int y = 0; y < k_src; ++y) {
            for (int x = 0; x < k_src; ++x) {
                const auto v = static_cast<std::uint8_t>(40 + x * 2);
                const std::size_t i = (static_cast<std::size_t>(y) * k_src + x) * 4;
                h[i] = h[i + 1] = h[i + 2] = v;
            }
        }
        write_png(dir / "src/height.png", h);
    }
    void TearDown() override { fs::remove_all(dir); }

    [[nodiscard]] a::TextureData decode(const char* file, a::TextureRole role,
                                        a::TextureColorSpace space) const {
        a::Ktx2DecodeOptions o; // no BC / ASTC caps: RGBA8
        o.role = role;
        o.color_space = space;
        auto t = a::load_ktx2_file(dir / "out" / file, o);
        EXPECT_TRUE(t.has_value()) << (t ? "" : t.error().message);
        return t ? std::move(*t) : a::TextureData{};
    }
};

TEST_F(TerrainLayerCook, WritesThreeMippedSetsOfOneSize) {
    engine::cook::TerrainLayerSources src;
    src.albedo = dir / "src/albedo.png";
    src.normal = dir / "src/normal.png";
    src.arm = dir / "src/arm.png";
    src.height = dir / "src/height.png";
    engine::cook::TerrainLayerCookOptions o;
    o.size = 32;
    o.textures.uastc_rdo = 0.0F; // exact-ish values for the checks below
    ASSERT_OK(engine::cook::cook_terrain_layer(src, dir / "out", o));

    const a::TextureData albedo = decode("albedo.ktx2", a::TextureRole::color, a::TextureColorSpace::srgb);
    const a::TextureData normal = decode("normal.ktx2", a::TextureRole::normal, a::TextureColorSpace::linear);
    const a::TextureData packed = decode("packed.ktx2", a::TextureRole::color, a::TextureColorSpace::linear);
    for (const a::TextureData* t : {&albedo, &normal, &packed}) {
        EXPECT_EQ(t->width, 32U);
        EXPECT_EQ(t->height, 32U);
        EXPECT_EQ(t->levels.size(), 6U); // 32 .. 1
        EXPECT_EQ(t->format, a::TexelFormat::rgba8);
    }
    ASSERT_FALSE(packed.levels.empty());
    const auto texel = [](const a::TextureData& t, std::uint32_t x, std::uint32_t y) {
        const std::byte* p = t.pixels.data() + t.levels[0].offset + (y * t.width + x) * 4;
        return glm::ivec4(std::to_integer<int>(p[0]), std::to_integer<int>(p[1]),
                          std::to_integer<int>(p[2]), std::to_integer<int>(p[3]));
    };
    // Albedo stays the authored sRGB colour.
    EXPECT_NEAR(texel(albedo, 5, 5).r, 200, 6);
    EXPECT_NEAR(texel(albedo, 5, 5).g, 120, 6);
    // Packed: R = ARM roughness (G), G = ARM occlusion (R), B = height ramp
    // normalised: left edge ~0, right edge ~255.
    EXPECT_NEAR(texel(packed, 10, 10).r, 180, 8);
    EXPECT_NEAR(texel(packed, 10, 10).g, 90, 8);
    EXPECT_LT(texel(packed, 0, 16).b, 30);
    EXPECT_GT(texel(packed, 31, 16).b, 220);
    // Normal: the X/Y layout decodes with Y in alpha (RA); the OpenGL +Y
    // tilt became -Y (+Y now points along +v, down the image).
    const glm::ivec4 n = texel(normal, 16, 16);
    EXPECT_LT(n.a, 110) << "Y not flipped (G " << n.g << ", A " << n.a << ")";
}

// Albedo calibration (issue #156): an orange-cast, dark photo becomes a
// neutral albedo of the measured mean luminance, keeping its detail.
TEST_F(TerrainLayerCook, CalibratesAlbedoLuminanceAndSaturation) {
    std::vector<std::uint8_t> px = solid(0, 0, 0);
    for (int y = 0; y < k_src; ++y) {
        for (int x = 0; x < k_src; ++x) {
            const std::size_t i = (static_cast<std::size_t>(y) * k_src + x) * 4;
            const int v = (x + y) % 2 == 0 ? 0 : 40; // checker detail
            px[i] = static_cast<std::uint8_t>(130 + v);
            px[i + 1] = static_cast<std::uint8_t>(90 + v);
            px[i + 2] = static_cast<std::uint8_t>(60 + v);
        }
    }
    write_png(dir / "src/albedo.png", px);
    engine::cook::TerrainLayerSources src;
    src.albedo = dir / "src/albedo.png";
    src.normal = dir / "src/normal.png";
    engine::cook::TerrainLayerCookOptions o;
    o.size = 64; // the source size: no resampling of the checker
    o.textures.uastc_rdo = 0.0F;
    o.albedo = {.luminance = 0.22F, .max_saturation = 0.15F};
    ASSERT_OK(engine::cook::cook_terrain_layer(src, dir / "out", o));
    const a::TextureData albedo = decode("albedo.ktx2", a::TextureRole::color, a::TextureColorSpace::srgb);
    ASSERT_FALSE(albedo.levels.empty());
    const std::span<const std::byte> top(albedo.pixels.data() + albedo.levels[0].offset,
                                         static_cast<std::size_t>(albedo.width) * albedo.height * 4);
    const auto stats = engine::cook::albedo_stats(top);
    EXPECT_NEAR(stats.luminance, 0.22F, 0.01F);
    EXPECT_LE(stats.saturation, 0.17F);
    EXPECT_GE(stats.saturation, 0.10F) << "the cast is reduced, not removed";
    const auto texel_sum = [&](std::uint32_t x) {
        const std::byte* p = top.data() + x * 4;
        return std::to_integer<int>(p[0]) + std::to_integer<int>(p[1]) + std::to_integer<int>(p[2]);
    };
    EXPECT_GT(std::abs(texel_sum(0) - texel_sum(1)), 30) << "detail lost";

    // Out-of-range calibration is rejected.
    o.albedo.luminance = 1.5F;
    EXPECT_FALSE(engine::cook::cook_terrain_layer(src, dir / "out", o));
}

TEST_F(TerrainLayerCook, RejectsBadInput) {
    engine::cook::TerrainLayerSources src;
    src.albedo = dir / "src/albedo.png";
    EXPECT_FALSE(engine::cook::cook_terrain_layer(src, dir / "out")); // no normal map
    src.normal = dir / "src/normal.png";
    engine::cook::TerrainLayerCookOptions o;
    o.size = 100; // not a power of two
    EXPECT_FALSE(engine::cook::cook_terrain_layer(src, dir / "out", o));
    src.height = dir / "src/missing.png";
    EXPECT_FALSE(engine::cook::cook_terrain_layer(src, dir / "out"));
}

// quat-cook --terrain-set (#295): a project folder laid out as ambientCG
// ships a texture (Color / NormalGL / Roughness / AmbientOcclusion /
// Displacement) cooks in place, at terrain_set.json's size, with the
// calibration it names; a folder without a normal map names the set and
// the map.
TEST_F(TerrainLayerCook, CooksAProjectTextureSetFolder) {
    const fs::path set = dir / "assets/imported/ambientcg/rock023";
    fs::create_directories(set);
    write_png(set / "Rock023_1K-JPG_Color.png", solid(200, 120, 60));
    write_png(set / "Rock023_1K-JPG_NormalGL.png", solid(128, 200, 220));
    write_png(set / "Rock023_1K-JPG_Roughness.png", solid(180, 180, 180));
    write_png(set / "Rock023_1K-JPG_AmbientOcclusion.png", solid(90, 90, 90));
    std::ofstream(set / "terrain_set.json") << R"({"size": 64, "albedo_luminance": 0.22})";
    EXPECT_EQ(engine::terrain::texture_set_state(set), engine::terrain::TextureSetState::uncooked);

    engine::cook::TerrainSetCookOptions o;
    o.threads = 1;
    ASSERT_OK(engine::cook::cook_terrain_set(set, "assets/imported/ambientcg/rock023", o));
    EXPECT_EQ(engine::terrain::texture_set_state(set), engine::terrain::TextureSetState::cooked);

    a::Ktx2DecodeOptions d;
    d.role = a::TextureRole::color;
    d.color_space = a::TextureColorSpace::linear;
    auto packed = a::load_ktx2_file(set / "packed.ktx2", d);
    ASSERT_TRUE(packed) << packed.error().message;
    EXPECT_EQ(packed->width, 64U);
    const std::byte* p = packed->pixels.data() + packed->levels[0].offset;
    EXPECT_NEAR(std::to_integer<int>(p[0]), 180, 10); // roughness map
    EXPECT_NEAR(std::to_integer<int>(p[1]), 90, 10);  // occlusion map
    d.color_space = a::TextureColorSpace::srgb;
    auto albedo = a::load_ktx2_file(set / "albedo.ktx2", d);
    ASSERT_TRUE(albedo) << albedo.error().message;
    const std::span<const std::byte> top(albedo->pixels.data() + albedo->levels[0].offset,
                                         static_cast<std::size_t>(albedo->width) * albedo->height * 4);
    EXPECT_NEAR(engine::cook::albedo_stats(top).luminance, 0.22F, 0.02F); // calibrated
    EXPECT_TRUE(fs::is_regular_file(set / "cook-stamp"));

    // Cooked elsewhere (quat-pack's --out): no stamp is written there.
    o.out_dir = dir / "packaged";
    fs::create_directories(o.out_dir);
    ASSERT_OK(engine::cook::cook_terrain_set(set, "assets/imported/ambientcg/rock023", o));
    EXPECT_TRUE(fs::is_regular_file(o.out_dir / "albedo.ktx2"));
    EXPECT_FALSE(fs::exists(o.out_dir / "cook-stamp"));
    o.out_dir.clear();

    // A cooked file that is a link out of the folder is replaced, never
    // written through.
    std::ofstream(dir / "victim.ktx2") << "keep";
    fs::remove(set / "normal.ktx2");
    std::error_code ec;
    fs::create_symlink(dir / "victim.ktx2", set / "normal.ktx2", ec);
    if (!ec) {
        ASSERT_OK(engine::cook::cook_terrain_set(set, "assets/imported/ambientcg/rock023", o));
        EXPECT_FALSE(fs::is_symlink(set / "normal.ktx2"));
        std::ifstream victim(dir / "victim.ktx2");
        std::string kept;
        victim >> kept;
        EXPECT_EQ(kept, "keep");
    }

    fs::remove(set / "Rock023_1K-JPG_NormalGL.png");
    auto bad = engine::cook::cook_terrain_set(set, "assets/imported/ambientcg/rock023", o);
    ASSERT_FALSE(bad);
    EXPECT_NE(bad.error().message.find("terrain set 'assets/imported/ambientcg/rock023'"),
              std::string::npos) << bad.error().message;
    EXPECT_NE(bad.error().message.find("no normal map"), std::string::npos) << bad.error().message;
}

} // namespace
