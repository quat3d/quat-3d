// Project terrain texture sets (#295): names, map discovery by the names
// asset sites give them, terrain_set.json, the cooked state and precise
// errors that name the set and the map.

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>

#include <gtest/gtest.h>

#include "engine/terrain/texture_set.hpp"

namespace {

namespace fs = std::filesystem;
namespace t = engine::terrain;

bool contains(const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; }

class TerrainTextureSet : public ::testing::Test {
protected:
    fs::path root;
    void SetUp() override {
        root = fs::temp_directory_path() /
               ("quat_texture_set_" + std::to_string(::testing::UnitTest::GetInstance()->random_seed()) +
                "_" + ::testing::UnitTest::GetInstance()->current_test_info()->name());
        fs::remove_all(root);
        fs::create_directories(root / "assets/sets/rock");
    }
    void TearDown() override { fs::remove_all(root); }

    [[nodiscard]] fs::path set() const { return root / "assets/sets/rock"; }
    void touch(const std::string& name, const std::string& text = "x") const {
        std::ofstream(set() / name, std::ios::binary) << text;
    }
};

TEST(TerrainTextureSetNames, BuiltInsAndProjectFolders) {
    EXPECT_TRUE(t::validate_texture_set_name("grass"));
    EXPECT_TRUE(t::validate_texture_set_name("assets/imported/ambientcg/rock023"));
    EXPECT_TRUE(t::validate_texture_set_name("assets/textures/My_Rock-2.v1"));
    EXPECT_TRUE(t::is_project_texture_set("assets/x"));
    EXPECT_FALSE(t::is_project_texture_set("rock"));
    EXPECT_EQ(t::texture_set_folder("rock"), fs::path("assets/terrain/sets/rock"));
    EXPECT_EQ(t::texture_set_folder("assets/a/b"), fs::path("assets/a/b"));

    const auto msg = [](std::string_view n) {
        auto r = t::validate_texture_set_name(n);
        EXPECT_FALSE(r) << n;
        return r ? std::string() : r.error().message;
    };
    EXPECT_TRUE(contains(msg("lava"), "not a built-in texture set"));
    EXPECT_TRUE(contains(msg("lava"), "\"grass\""));
    EXPECT_TRUE(contains(msg("textures/rock"), "under assets/"));
    EXPECT_TRUE(contains(msg("assets/../secrets"), "'..'"));
    EXPECT_TRUE(contains(msg("assets//x"), "empty"));
    EXPECT_TRUE(contains(msg("assets/x/"), "empty"));
    EXPECT_TRUE(contains(msg("/assets/x"), "under assets/"));
    EXPECT_TRUE(contains(msg("assets/a b"), "letters, digits"));
    EXPECT_TRUE(contains(msg("assets\\x/y"), "under assets/"));
    EXPECT_TRUE(contains(msg("assets/" + std::string(200, 'a')), "longer than"));
    EXPECT_FALSE(t::validate_texture_set_name(""));
}

TEST_F(TerrainTextureSet, FindsPolyHavenMaps) {
    for (const char* f : {"rock_face_03_diff_1k.jpg", "rock_face_03_nor_gl_1k.jpg",
                          "rock_face_03_nor_dx_1k.jpg", "rock_face_03_arm_1k.jpg",
                          "rock_face_03_disp_1k.png", "rock_face_03.gltf", "LICENSE.md"}) {
        touch(f);
    }
    auto s = t::find_texture_set_sources(set(), "assets/sets/rock");
    ASSERT_TRUE(s) << s.error().message;
    EXPECT_EQ(s->albedo.filename(), "rock_face_03_diff_1k.jpg");
    EXPECT_EQ(s->normal.filename(), "rock_face_03_nor_gl_1k.jpg"); // GL preferred over DX
    EXPECT_TRUE(s->normal_opengl);
    EXPECT_EQ(s->arm.filename(), "rock_face_03_arm_1k.jpg");
    EXPECT_EQ(s->height.filename(), "rock_face_03_disp_1k.png");
    EXPECT_TRUE(s->roughness.empty());
    EXPECT_EQ(s->size, t::default_texture_set_size);
    EXPECT_EQ(s->inputs.size(), 4U);
}

TEST_F(TerrainTextureSet, FindsAmbientCgMapsAndDirectXNormals) {
    for (const char* f : {"Rock023_1K-JPG_Color.jpg", "Rock023_1K-JPG_NormalDX.jpg",
                          "Rock023_1K-JPG_Roughness.jpg", "Rock023_1K-JPG_AmbientOcclusion.jpg",
                          "Rock023_1K-JPG_Displacement.jpg", "Rock023.png", "provenance.json"}) {
        touch(f);
    }
    auto s = t::find_texture_set_sources(set(), "assets/sets/rock");
    ASSERT_TRUE(s) << s.error().message;
    EXPECT_EQ(s->albedo.filename(), "Rock023_1K-JPG_Color.jpg");
    EXPECT_EQ(s->normal.filename(), "Rock023_1K-JPG_NormalDX.jpg");
    EXPECT_FALSE(s->normal_opengl); // only a DirectX normal map
    EXPECT_EQ(s->roughness.filename(), "Rock023_1K-JPG_Roughness.jpg");
    EXPECT_EQ(s->occlusion.filename(), "Rock023_1K-JPG_AmbientOcclusion.jpg");
    EXPECT_EQ(s->height.filename(), "Rock023_1K-JPG_Displacement.jpg");
    EXPECT_TRUE(s->arm.empty());
}

TEST_F(TerrainTextureSet, MissingAndAmbiguousMapsAreNamed) {
    touch("rock_diff_1k.jpg");
    auto s = t::find_texture_set_sources(set(), "assets/sets/rock");
    ASSERT_FALSE(s);
    EXPECT_TRUE(contains(s.error().message, "terrain set 'assets/sets/rock'")) << s.error().message;
    EXPECT_TRUE(contains(s.error().message, "no normal map")) << s.error().message;

    touch("rock_normal.png");
    touch("rock_albedo.png");
    s = t::find_texture_set_sources(set(), "assets/sets/rock");
    ASSERT_FALSE(s);
    EXPECT_TRUE(contains(s.error().message, "several images look like the albedo map"))
        << s.error().message;

    // terrain_set.json picks one.
    touch("terrain_set.json", R"({"maps": {"albedo": "rock_albedo.png"}, "size": 512,
                                 "albedo_luminance": 0.22, "max_saturation": 0.2,
                                 "normal": "directx"})");
    s = t::find_texture_set_sources(set(), "assets/sets/rock");
    ASSERT_TRUE(s) << s.error().message;
    EXPECT_EQ(s->albedo.filename(), "rock_albedo.png");
    EXPECT_EQ(s->size, 512U);
    EXPECT_FLOAT_EQ(s->albedo_luminance, 0.22F);
    EXPECT_FLOAT_EQ(s->max_saturation, 0.2F);
    EXPECT_FALSE(s->normal_opengl);
    EXPECT_EQ(s->inputs.back().filename(), "terrain_set.json");

    EXPECT_FALSE(t::find_texture_set_sources(root / "assets/nope", "assets/nope"));
}

TEST_F(TerrainTextureSet, BadConfigIsPrecise) {
    touch("rock_diff.png");
    touch("rock_nor_gl.png");
    const auto err = [&](const std::string& json) {
        touch("terrain_set.json", json);
        auto s = t::find_texture_set_sources(set(), "assets/sets/rock");
        EXPECT_FALSE(s) << json;
        return s ? std::string() : s.error().message;
    };
    EXPECT_TRUE(contains(err(R"({"size": 1000})"), "not a power of two"));
    EXPECT_TRUE(contains(err(R"({"size": 16384})"), "size"));
    EXPECT_TRUE(contains(err(R"({"albedo_luminance": 2})"), "albedo_luminance"));
    EXPECT_TRUE(contains(err(R"({"sise": 512})"), "sise"));
    EXPECT_TRUE(contains(err(R"({"normal": "vulkan"})"), "normal"));
    EXPECT_TRUE(contains(err(R"({"maps": {"albedo": "../../secret.png"}})"), "maps"));
    EXPECT_TRUE(contains(err(R"({"maps": {"albedo": "gone.png"}})"), "'gone.png' is not a file"));
    EXPECT_TRUE(contains(err(R"({"maps": {"albedo": "terrain_set.json"}})"), "not a .png or .jpg"));
    EXPECT_TRUE(contains(err("{not json"), "not valid JSON"));
    EXPECT_TRUE(contains(err("[]"), "expected an object"));
}

TEST_F(TerrainTextureSet, CookedStateFollowsFileTimes) {
    EXPECT_EQ(t::texture_set_state(root / "assets/nope"), t::TextureSetState::missing);
    touch("rock_diff.png");
    EXPECT_EQ(t::texture_set_state(set()), t::TextureSetState::uncooked);
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    for (const std::string_view f : t::texture_set_cooked_files) touch(std::string(f), "k");
    EXPECT_EQ(t::texture_set_state(set()), t::TextureSetState::cooked);
    // A changed source makes the cook stale (file times are set explicitly:
    // some filesystems keep coarse times).
    fs::last_write_time(set() / "rock_diff.png",
                        fs::last_write_time(set() / "albedo.ktx2") + std::chrono::seconds(5));
    EXPECT_EQ(t::texture_set_state(set()), t::TextureSetState::stale);
    EXPECT_EQ(t::to_string(t::TextureSetState::stale), "stale");
}

TEST_F(TerrainTextureSet, ListsProjectSets) {
    touch("terrain_set.json", "{}");
    fs::create_directories(root / "assets/textures/plain");    // no marker: not listed
    fs::create_directories(root / "assets/textures/cooked");
    std::ofstream(root / "assets/textures/cooked/albedo.ktx2") << "k";
    fs::create_directories(root / "assets/terrain/sets/grass"); // built-in: skipped
    std::ofstream(root / "assets/terrain/sets/grass/albedo.ktx2") << "k";
    fs::create_directories(root / "assets/.hidden/x");
    std::ofstream(root / "assets/.hidden/x/terrain_set.json") << "{}";
    const auto sets = t::find_project_texture_sets(root);
    ASSERT_EQ(sets.size(), 2U);
    EXPECT_EQ(sets[0], "assets/sets/rock");
    EXPECT_EQ(sets[1], "assets/textures/cooked");
}

} // namespace
