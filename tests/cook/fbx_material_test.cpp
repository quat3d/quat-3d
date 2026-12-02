// FBX import (#338): materials map to glTF metallic-roughness. A 3ds Max
// Physical prop with separate embedded metalness / roughness maps gets one
// packed metallic-roughness texture (G roughness, B metalness), its base
// colour and normal maps; a Phong material gets the reported approximation
// (roughness from the specular exponent, Walter et al. 2007); external TGA
// textures are found by file name and stored as PNG; textures outside the
// texture root are never read.

#include <algorithm>
#include <cmath>
#include <cstring>

#include <gtest/gtest.h>

#include "cook/fbx_fixtures.hpp"
#include "engine/cook/fbx_import.hpp"
#include "engine/scene/gltf_loader.hpp"
#include "support/expect_ok.hpp"
#include "support/temp_dir.hpp"

namespace {

namespace fs = std::filesystem;
using engine::scene::GltfLoader;
using engine::scene::no_texture;

// 3ds Max Physical material class ids (ufbx detects the model from them).
constexpr double k_physical_a = 1030429932.0;   // 0x3d6b1cec
constexpr double k_physical_b = -559038463.0;   // 0xdeadc001 as int32

// A quad with one material.
std::int64_t quad(test_fbx::Writer& w, std::int64_t material) {
    test_fbx::Geometry g;
    g.positions = {{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}};
    g.polygons = {{0, 1, 2, 3}};
    g.normals = {{0, 0, 1}, {0, 0, 1}, {0, 0, 1}, {0, 0, 1}};
    g.uv_sets.push_back({"UVChannel_1", {{0, 0}, {1, 0}, {1, 1}, {0, 1}}});
    g.uv_sets.push_back({"UVChannel_2", {{0, 0}, {0.5, 0}, {0.5, 0.5}, {0, 0.5}}});
    const auto geo = w.geometry("Crate", g);
    const auto mesh = w.model("Crate", "Mesh");
    w.connect(mesh, 0);
    w.connect(geo, mesh);
    w.connect(material, mesh);
    return mesh;
}

std::string physical_prop() {
    test_fbx::Writer w;
    const auto mat = w.material("CrateMetal", "unknown",
                                {{"3dsMax|ClassIDa", "int", {k_physical_a}, {}},
                                 {"3dsMax|ClassIDb", "int", {k_physical_b}, {}},
                                 {"3dsMax|Parameters|base_weight", "Float", {1.0}, {}},
                                 {"3dsMax|Parameters|base_color", "RGBA", {0.5, 0.5, 0.5, 1.0}, {}},
                                 {"3dsMax|Parameters|metalness", "Float", {0.0}, {}},
                                 {"3dsMax|Parameters|roughness", "Float", {0.5}, {}},
                                 {"3dsMax|Parameters|base_color_map_on", "Bool", {1}, {}},
                                 {"3dsMax|Parameters|metalness_map_on", "Bool", {1}, {}},
                                 {"3dsMax|Parameters|roughness_map_on", "Bool", {1}, {}},
                                 {"3dsMax|Parameters|bump_map_on", "Bool", {1}, {}}});
    quad(w, mat);
    const auto base = w.texture("base", "C:/art/crate_base.png", "crate_base.png",
                                fbx_fixture::png(4, 4, {200, 40, 20, 255}));
    const auto metal = w.texture("metal", "C:/art/crate_metal.png", "crate_metal.png",
                                 fbx_fixture::png(4, 4, {210, 210, 210, 255}));
    const auto rough = w.texture("rough", "C:/art/crate_rough.png", "crate_rough.png",
                                 fbx_fixture::png(8, 8, {60, 60, 60, 255}));
    const auto normal = w.texture("normal", "C:/art/crate_normal.png", "crate_normal.png",
                                  fbx_fixture::png(4, 4, {128, 128, 255, 255}));
    w.connect_property(base, mat, "3dsMax|Parameters|base_color_map");
    w.connect_property(metal, mat, "3dsMax|Parameters|metalness_map");
    w.connect_property(rough, mat, "3dsMax|Parameters|roughness_map");
    w.connect_property(normal, mat, "3dsMax|Parameters|bump_map");
    return w.text();
}

// RGBA8 texel (0, 0) of decoded texture `image`.
std::array<std::uint8_t, 4> texel(const std::vector<engine::scene::TextureData>& images, std::size_t image) {
    std::array<std::uint8_t, 4> out{};
    EXPECT_LT(image, images.size());
    if (image >= images.size()) return out;
    std::memcpy(out.data(), images[image].pixels.span().data(), 4);
    return out;
}

bool has_note(const engine::cook::FbxReport& r, std::string_view text) {
    return std::any_of(r.notes.begin(), r.notes.end(),
                       [&](const std::string& n) { return n.find(text) != std::string::npos; });
}

TEST(FbxImport, PhysicalMaterialMapsToMetallicRoughness) {
    quat::test::TempDir dir("fbx-pbr");
    const fs::path fbx = dir.path() / "crate.fbx";
    fbx_fixture::write_text(fbx, physical_prop());
    const fs::path glb = dir.path() / "crate.glb";
    auto report = engine::cook::convert_fbx(fbx, glb);
    ASSERT_OK(report);
    ASSERT_EQ(report->materials.size(), 1U);
    EXPECT_EQ(report->materials[0].model, "3ds Max Physical");
    EXPECT_FALSE(report->materials[0].approximated);
    EXPECT_EQ(report->textures_embedded, 4U);
    EXPECT_EQ(report->meshes[0].uv_sets, 2U);
    EXPECT_TRUE(has_note(*report, "packed into one metallic-roughness texture"));

    auto materials = GltfLoader::load_material_data(glb);
    ASSERT_OK(materials);
    ASSERT_EQ(materials->size(), 1U);
    const auto& m = materials->front();
    // Maps carry the values; factors are 1 so they pass through.
    EXPECT_FLOAT_EQ(m.params.metallic_factor, 1.0F);
    EXPECT_FLOAT_EQ(m.params.roughness_factor, 1.0F);
    ASSERT_NE(m.base_color_image, no_texture);
    ASSERT_NE(m.metallic_roughness_image, no_texture);
    ASSERT_NE(m.normal_image, no_texture);

    auto images = GltfLoader::load_texture_data(glb);
    ASSERT_OK(images);
    const auto base = texel(*images, m.base_color_image);
    EXPECT_EQ(base[0], 200);
    EXPECT_EQ(base[1], 40);
    EXPECT_EQ(base[2], 20);
    // The reference: roughness map 60 in G, metalness map 210 in B, at the
    // larger map's size (8 x 8).
    const auto mr = texel(*images, m.metallic_roughness_image);
    EXPECT_EQ(mr[1], 60);
    EXPECT_EQ(mr[2], 210);
    EXPECT_EQ((*images)[m.metallic_roughness_image].width, 8U);
    const auto n = texel(*images, m.normal_image);
    EXPECT_EQ(n[2], 255);
}

TEST(FbxImport, PhongIsApproximatedAndReported) {
    quat::test::TempDir dir("fbx-phong");
    test_fbx::Writer w;
    const auto mat = w.material("Painted", "phong",
                                {{"DiffuseColor", "Color", {0.2, 0.4, 0.6}, {}},
                                 {"DiffuseFactor", "Number", {1.0}, {}},
                                 {"SpecularColor", "Color", {1, 1, 1}, {}},
                                 {"ShininessExponent", "Number", {20.0}, {}},
                                 {"EmissiveColor", "Color", {0, 0, 0}, {}}});
    quad(w, mat);
    // An external TGA, referenced by a path that does not exist here; found
    // by file name in a sibling folder.
    fs::create_directories(dir.path() / "Textures");
    {
        // 2 x 2 uncompressed 24-bit TGA, BGR (10, 20, 30) = RGB (30, 20, 10).
        std::vector<std::uint8_t> tga{0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 2, 0, 24, 0};
        for (int i = 0; i < 4; ++i) tga.insert(tga.end(), {10, 20, 30});
        std::ofstream(dir.path() / "Textures" / "paint_d.tga", std::ios::binary)
            .write(reinterpret_cast<const char*>(tga.data()), static_cast<std::streamsize>(tga.size()));
    }
    const auto diffuse = w.texture("diffuse", "D:\\Artist\\Project\\paint_d.tga", "..\\Project\\paint_d.tga");
    w.connect_property(diffuse, mat, "DiffuseColor");
    const fs::path fbx = dir.path() / "Models" / "painted.fbx";
    fs::create_directories(fbx.parent_path());
    fbx_fixture::write_text(fbx, w.text());

    engine::cook::FbxConvertOptions o;
    o.texture_root = dir.path();
    const fs::path glb = fbx.parent_path() / "painted.glb";
    auto report = engine::cook::convert_fbx(fbx, glb, o);
    ASSERT_OK(report);
    EXPECT_TRUE(report->materials[0].approximated);
    EXPECT_TRUE(has_note(*report, "Phong approximated"));
    EXPECT_TRUE(has_note(*report, "converted from tga to PNG"));
    EXPECT_EQ(report->textures_external, 1U);

    auto materials = GltfLoader::load_material_data(glb);
    ASSERT_OK(materials);
    const auto& m = materials->front();
    // Exponent 20: alpha = sqrt(2 / 22), roughness = sqrt(alpha).
    EXPECT_NEAR(m.params.roughness_factor, std::sqrt(std::sqrt(2.0F / 22.0F)), 1e-4F);
    EXPECT_FLOAT_EQ(m.params.metallic_factor, 0.0F);
    // With a diffuse map the colour comes from the map (factor 1).
    EXPECT_FLOAT_EQ(m.params.base_color_factor.r, 1.0F);
    auto images = GltfLoader::load_texture_data(glb);
    ASSERT_OK(images);
    const auto base = texel(*images, m.base_color_image);
    EXPECT_EQ(base[0], 30);
    EXPECT_EQ(base[1], 20);
    EXPECT_EQ(base[2], 10);
}

TEST(FbxImport, TexturesOutsideTheRootAreNotRead) {
    quat::test::TempDir dir("fbx-confined");
    const fs::path outside = dir.path() / "secret.png";
    {
        const auto bytes = fbx_fixture::png(2, 2, {1, 2, 3, 255});
        std::ofstream(outside, std::ios::binary)
            .write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }
    test_fbx::Writer w;
    const auto mat = w.material("M", "lambert", {{"DiffuseColor", "Color", {1, 1, 1}, {}}});
    quad(w, mat);
    const auto t = w.texture("t", outside.generic_string(), "../secret.png");
    w.connect_property(t, mat, "DiffuseColor");
    const fs::path pack = dir.path() / "pack";
    fs::create_directories(pack);
    fbx_fixture::write_text(pack / "m.fbx", w.text());
    auto report = engine::cook::convert_fbx(pack / "m.fbx", pack / "m.glb");
    ASSERT_OK(report);
    EXPECT_EQ(report->textures_missing, 1U);
    EXPECT_TRUE(has_note(*report, "was not found"));
    auto materials = GltfLoader::load_material_data(pack / "m.glb");
    ASSERT_OK(materials);
    EXPECT_EQ(materials->front().base_color_image, no_texture);
}

#if !defined(_WIN32) // creating symbolic links needs privileges on Windows
// A link below the texture root that leads out of it is not followed, by the
// relative path or by file name: what counts is where the file really is.
TEST(FbxImport, TextureLinksOutOfTheRootAreNotFollowed) {
    quat::test::TempDir dir("fbx-symlink");
    const fs::path secret_dir = dir.path() / "home" / ".ssh";
    fs::create_directories(secret_dir);
    {
        const auto bytes = fbx_fixture::png(2, 2, {1, 2, 3, 255});
        std::ofstream(secret_dir / "id.png", std::ios::binary)
            .write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }
    const fs::path pack = dir.path() / "pack";
    fs::create_directories(pack);
    std::error_code ec;
    fs::create_directory_symlink(secret_dir, pack / "Textures", ec);
    if (ec) GTEST_SKIP() << "cannot create a symbolic link: " << ec.message();
    fs::create_symlink(secret_dir / "id.png", pack / "linked.png", ec);
    ASSERT_FALSE(ec) << ec.message();

    for (const char* relative : {"Textures/id.png", "linked.png"}) {
        test_fbx::Writer w;
        const auto mat = w.material("M", "lambert", {{"DiffuseColor", "Color", {1, 1, 1}, {}}});
        quad(w, mat);
        const auto t = w.texture("t", std::string("C:\\Art\\") + relative, relative);
        w.connect_property(t, mat, "DiffuseColor");
        fbx_fixture::write_text(pack / "m.fbx", w.text());
        auto report = engine::cook::convert_fbx(pack / "m.fbx", pack / "m.glb");
        ASSERT_OK(report);
        EXPECT_EQ(report->textures_missing, 1U) << relative;
        EXPECT_EQ(report->textures_external, 0U) << relative;
        auto materials = GltfLoader::load_material_data(pack / "m.glb");
        ASSERT_OK(materials);
        EXPECT_EQ(materials->front().base_color_image, no_texture) << relative;
    }

    // A link that stays inside the root is fine.
    fs::create_directories(pack / "real");
    {
        const auto bytes = fbx_fixture::png(2, 2, {9, 8, 7, 255});
        std::ofstream(pack / "real" / "ok.png", std::ios::binary)
            .write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }
    fs::create_directory_symlink(pack / "real", pack / "alias", ec);
    ASSERT_FALSE(ec) << ec.message();
    test_fbx::Writer w;
    const auto mat = w.material("M", "lambert", {{"DiffuseColor", "Color", {1, 1, 1}, {}}});
    quad(w, mat);
    const auto t = w.texture("t", "C:\\Art\\ok.png", "alias/ok.png");
    w.connect_property(t, mat, "DiffuseColor");
    fbx_fixture::write_text(pack / "m.fbx", w.text());
    auto report = engine::cook::convert_fbx(pack / "m.fbx", pack / "m.glb");
    ASSERT_OK(report);
    EXPECT_EQ(report->textures_external, 1U);
    EXPECT_EQ(report->textures_missing, 0U);
}
#endif

} // namespace
