// Project terrain texture sets (#295): names, map discovery by the names
// asset sites give them, terrain_set.json, links out of the folder, the
// cook-stamp state and precise errors that name the set and the map.

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

#include <gtest/gtest.h>

#include "engine/core/confined_file.hpp"
#include "engine/terrain/texture_set.hpp"

namespace {

namespace fs = std::filesystem;
namespace t = engine::terrain;
namespace core = engine::core;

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

// Poly Haven texture downloads as asset_import writes them: the role is the
// word at the end of the stem, so the asset's own name ("rough_concrete")
// does not count, and the combined _rough_ao_ map and the separate rough /
// ao maps beside an ARM map are not used (they would be ambiguous).
TEST_F(TerrainTextureSet, RoleIsTheLastWordOfTheName) {
    for (const char* f : {"rough_concrete_diff_1k.jpg", "rough_concrete_nor_gl_1k.png",
                          "rough_concrete_nor_dx_1k.png", "rough_concrete_arm_1k.jpg",
                          "rough_concrete_ao_1k.jpg", "rough_concrete_rough_ao_1k.jpg",
                          "rough_concrete_rough_1k.jpg", "rough_concrete_disp_1k.png",
                          "rough_concrete.png"}) {
        touch(f);
    }
    auto s = t::find_texture_set_sources(set(), "assets/sets/rock");
    ASSERT_TRUE(s) << s.error().message;
    EXPECT_EQ(s->albedo.filename(), "rough_concrete_diff_1k.jpg");
    EXPECT_EQ(s->normal.filename(), "rough_concrete_nor_gl_1k.png");
    EXPECT_EQ(s->arm.filename(), "rough_concrete_arm_1k.jpg");
    EXPECT_EQ(s->height.filename(), "rough_concrete_disp_1k.png");
    EXPECT_TRUE(s->roughness.empty());
    EXPECT_TRUE(s->occlusion.empty());

    // Without the ARM map, the separate maps are used; _rough_ao_ never is.
    fs::remove(set() / "rough_concrete_arm_1k.jpg");
    s = t::find_texture_set_sources(set(), "assets/sets/rock");
    ASSERT_TRUE(s) << s.error().message;
    EXPECT_EQ(s->roughness.filename(), "rough_concrete_rough_1k.jpg");
    EXPECT_EQ(s->occlusion.filename(), "rough_concrete_ao_1k.jpg");

    // Resolution, format and number words after the role word are skipped.
    fs::remove_all(set());
    fs::create_directories(set());
    for (const char* f : {"Ground054_2K-PNG_Color.png", "Ground054_2K-PNG_NormalGL.png",
                          "Ground054_2K-PNG_Roughness.png", "basecolor_texture_albedo_4096.png"}) {
        touch(f);
    }
    s = t::find_texture_set_sources(set(), "assets/sets/rock");
    ASSERT_FALSE(s);
    EXPECT_TRUE(contains(s.error().message, "several images look like the albedo map"))
        << s.error().message;
    fs::remove(set() / "basecolor_texture_albedo_4096.png");
    s = t::find_texture_set_sources(set(), "assets/sets/rock");
    ASSERT_TRUE(s) << s.error().message;
    EXPECT_EQ(s->albedo.filename(), "Ground054_2K-PNG_Color.png");
    EXPECT_EQ(s->roughness.filename(), "Ground054_2K-PNG_Roughness.png");
}

// Map files and terrain_set.json may not be links out of the set's folder
// (the folder itself is confined by its callers); a link to a sibling is fine.
TEST_F(TerrainTextureSet, LinksOutOfTheFolderAreRefused) {
    std::ofstream(root / "secret.png") << "s";
    touch("rock_nor_gl.png");
    std::error_code ec;
    fs::create_symlink(root / "secret.png", set() / "rock_diff.png", ec);
    if (ec) GTEST_SKIP() << "symlinks are not available here: " << ec.message();
    auto s = t::find_texture_set_sources(set(), "assets/sets/rock");
    ASSERT_FALSE(s);
    EXPECT_TRUE(contains(s.error().message, "albedo map 'rock_diff.png' is a link outside the set's folder"))
        << s.error().message;

    fs::remove(set() / "rock_diff.png");
    touch("rock_albedo_source.png");
    fs::create_symlink(set() / "rock_albedo_source.png", set() / "rock_diff.png");
    std::ofstream(root / "terrain_set.json") << R"({"maps": {"albedo": "rock_diff.png"}})";
    s = t::find_texture_set_sources(set(), "assets/sets/rock");
    ASSERT_TRUE(s) << s.error().message;

    fs::create_symlink(root / "terrain_set.json", set() / "terrain_set.json");
    s = t::find_texture_set_sources(set(), "assets/sets/rock");
    ASSERT_FALSE(s);
    EXPECT_TRUE(contains(s.error().message, "terrain_set.json is a link outside")) << s.error().message;
}

// #479: when the set's folder (or one above it) is the link, the error says
// so. It used to blame terrain_set.json, even when there is none.
TEST_F(TerrainTextureSet, LinkedFolderIsNamedNotTheConfig) {
    fs::create_directories(root / "assets/real");
    std::ofstream(root / "assets/real/rock_diff.png") << "x";
    std::error_code ec;
    fs::create_directory_symlink(root / "assets/real", root / "assets/linked", ec);
    if (ec) GTEST_SKIP() << "symlinks are not available here: " << ec.message();

    for (const char* folder : {"assets/linked", "assets/linked/inner"}) {
        const core::ConfinedRoot at{root, folder};
        auto s = t::find_texture_set_sources(at, folder);
        ASSERT_FALSE(s) << folder;
        EXPECT_TRUE(contains(s.error().message, "folder")) << s.error().message;
        EXPECT_TRUE(contains(s.error().message, "link")) << s.error().message;
        EXPECT_FALSE(contains(s.error().message, "terrain_set.json")) << s.error().message;
    }
}

// The cooked state is the cook-stamp against the current sources: any change
// to a map (even one with an older time), the settings or the cook version
// makes the set stale.
TEST_F(TerrainTextureSet, CookStampDecidesTheState) {
    EXPECT_EQ(t::texture_set_state(root / "assets/nope"), t::TextureSetState::missing);
    touch("rock_diff.png", "a");
    touch("rock_nor_gl.png", "n");
    touch("terrain_set.json", R"({"size": 512})");
    EXPECT_EQ(t::texture_set_state(set()), t::TextureSetState::uncooked);
    for (const std::string_view f : t::texture_set_cooked_files) touch(std::string(f), "k");
    EXPECT_EQ(t::texture_set_state(set()), t::TextureSetState::stale) << "no stamp yet";

    const auto stamp = [&] {
        auto s = t::find_texture_set_sources(set(), "assets/sets/rock");
        ASSERT_TRUE(s) << s.error().message;
        ASSERT_TRUE(t::write_texture_set_stamp(set(), *s));
    };
    stamp();
    EXPECT_EQ(t::texture_set_state(set()), t::TextureSetState::cooked);
    EXPECT_TRUE(contains(t::texture_set_stamp(*t::find_texture_set_sources(set(), "x")),
                         "cook_version " + std::to_string(t::terrain_layer_cook_version)));

    // A replaced map with an older time (unzipped, cp -p) is still a change.
    const auto before = fs::last_write_time(set() / "rock_diff.png");
    touch("rock_diff.png", "a different albedo");
    fs::last_write_time(set() / "rock_diff.png", before - std::chrono::hours(24));
    EXPECT_EQ(t::texture_set_state(set()), t::TextureSetState::stale);
    stamp();
    EXPECT_EQ(t::texture_set_state(set()), t::TextureSetState::cooked);

    // Deleting terrain_set.json changes the settings.
    fs::remove(set() / "terrain_set.json");
    EXPECT_EQ(t::texture_set_state(set()), t::TextureSetState::stale);
    stamp();
    // A better-named normal map beside the old one changes the pick.
    touch("rock_normal.png", "n2");
    fs::last_write_time(set() / "rock_normal.png", before - std::chrono::hours(24));
    EXPECT_EQ(t::texture_set_state(set()), t::TextureSetState::cooked) << "nor_gl still wins";
    fs::remove(set() / "rock_nor_gl.png");
    EXPECT_EQ(t::texture_set_state(set()), t::TextureSetState::stale);
    stamp();
    // Sources that no longer make a set are stale (a re-cook names the error).
    fs::remove(set() / "rock_normal.png");
    EXPECT_EQ(t::texture_set_state(set()), t::TextureSetState::stale);
    EXPECT_EQ(t::to_string(t::TextureSetState::stale), "stale");

    // Cooked files without sources (a built-in or packaged set): cooked.
    fs::create_directories(root / "assets/packaged");
    for (const std::string_view f : t::texture_set_cooked_files) {
        std::ofstream(root / "assets/packaged" / std::string(f)) << "k";
    }
    EXPECT_EQ(t::texture_set_state(root / "assets/packaged"), t::TextureSetState::cooked);
    EXPECT_TRUE(t::has_cooked_texture_set(root / "assets/packaged"));
    // ... also with its terrain_set.json but no source images (sources
    // gitignored, a downloaded release): nothing to re-cook it from.
    std::ofstream(root / "assets/packaged/terrain_set.json") << R"({"size": 512})";
    std::ofstream(root / "assets/packaged/LICENSE.md") << "CC0";
    EXPECT_EQ(t::texture_set_state(root / "assets/packaged"), t::TextureSetState::cooked);
    fs::remove(root / "assets/packaged/normal.ktx2");
    EXPECT_FALSE(t::has_cooked_texture_set(root / "assets/packaged"));
    EXPECT_EQ(t::texture_set_state(root / "assets/packaged"), t::TextureSetState::uncooked);
}

// #434: the cook-stamp and terrain_set.json are read through the confined
// walk. A stamp linked to a matching one outside the folder does not make
// the set "cooked", and through a ConfinedRoot the set's folder itself is
// reached without following links.
TEST_F(TerrainTextureSet, StateFilesAreReadInsideTheFolder) {
    touch("rock_diff.png", "a");
    touch("rock_nor_gl.png", "n");
    for (const std::string_view f : t::texture_set_cooked_files) touch(std::string(f), "k");
    auto sources = t::find_texture_set_sources(set(), "assets/sets/rock");
    ASSERT_TRUE(sources) << sources.error().message;
    std::ofstream(root / "outside-stamp", std::ios::binary) << t::texture_set_stamp(*sources);
    std::error_code ec;
    fs::create_symlink(root / "outside-stamp", set() / std::string(t::texture_set_stamp_file), ec);
    if (ec) GTEST_SKIP() << "symlinks are not available here: " << ec.message();
    EXPECT_EQ(t::texture_set_state(set()), t::TextureSetState::stale) << "a stamp outside the set";

    const engine::core::ConfinedRoot confined{root, "assets/sets/rock"};
    fs::remove(set() / std::string(t::texture_set_stamp_file));
    ASSERT_TRUE(t::write_texture_set_stamp(set(), *sources));
    EXPECT_EQ(t::texture_set_state(confined), t::TextureSetState::cooked);
    EXPECT_TRUE(t::find_texture_set_sources(confined, "assets/sets/rock"));

    // assets/sets swapped for a link to a copy elsewhere: the folder is
    // reached without following it, so nothing reads as cooked or valid.
    fs::rename(root / "assets/sets", root / "elsewhere");
    fs::create_symlink(root / "elsewhere", root / "assets/sets");
    EXPECT_EQ(t::texture_set_state(confined), t::TextureSetState::stale);
    const auto found = t::find_texture_set_sources(confined, "assets/sets/rock");
    ASSERT_FALSE(found);
    // The folder is what is wrong, so the message names it (#479), not
    // terrain_set.json.
    EXPECT_TRUE(contains(found.error().message, "folder")) << found.error().message;
    EXPECT_TRUE(contains(found.error().message, "link")) << found.error().message;
    EXPECT_FALSE(contains(found.error().message, "terrain_set.json")) << found.error().message;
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
    // A fresh asset_import: images named like an albedo and a normal map.
    fs::create_directories(root / "assets/imported/ambientcg/rock023");
    std::ofstream(root / "assets/imported/ambientcg/rock023/Rock023_1K-JPG_Color.jpg") << "i";
    std::ofstream(root / "assets/imported/ambientcg/rock023/Rock023_1K-JPG_NormalGL.jpg") << "i";
    fs::create_directories(root / "assets/textures/albedo_only"); // no normal map: not listed
    std::ofstream(root / "assets/textures/albedo_only/wood_diff_1k.jpg") << "i";
    const auto sets = t::find_project_texture_sets(root);
    ASSERT_EQ(sets.size(), 3U);
    EXPECT_EQ(sets[0], "assets/imported/ambientcg/rock023");
    EXPECT_EQ(sets[1], "assets/sets/rock");
    EXPECT_EQ(sets[2], "assets/textures/cooked");
}

} // namespace
