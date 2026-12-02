// The common pack layout `models/x.gltf` -> `../buffers/x.bin` (and
// `../Textures/x.png`) inside a game project goes through the engine's
// root-less entry points as the runtime takes it (#363): the path-only
// GltfLoader loaders and quat-cook's default root are the game project
// holding the file (its game.json). Outside a project the same file is
// refused, with an error naming the root and how to widen it, and quat-cook's
// asset_root widens it.

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>

#include <gtest/gtest.h>

#include "engine/cook/gltf_cooker.hpp"
#include "engine/scene/gltf_loader.hpp"
#include "support/expect_ok.hpp"
#include "support/temp_dir.hpp"

namespace {

namespace fs = std::filesystem;
using engine::scene::GltfLoader;

bool contains(const std::string& haystack, const std::string& needle) {
    return haystack.find(needle) != std::string::npos;
}

// One triangle: three float3 positions then three uint16 indices (42 bytes).
void write_triangle_bin(const fs::path& file) {
    const std::array<float, 9> positions{0, 0, 0, 1, 0, 0, 0, 1, 0};
    const std::array<std::uint16_t, 3> indices{0, 1, 2};
    fs::create_directories(file.parent_path());
    std::ofstream out(file, std::ios::binary);
    out.write(reinterpret_cast<const char*>(positions.data()), sizeof(positions));
    out.write(reinterpret_cast<const char*>(indices.data()), sizeof(indices));
}

// <root>/models/tri.gltf naming ../buffers/tri.bin.
fs::path write_pack(const fs::path& root) {
    write_triangle_bin(root / "buffers" / "tri.bin");
    fs::create_directories(root / "models");
    const fs::path gltf = root / "models" / "tri.gltf";
    std::ofstream(gltf) << R"({"asset":{"version":"2.0"},
 "buffers":[{"byteLength":42,"uri":"../buffers/tri.bin"}],
 "bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":6}],
 "accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]},
              {"bufferView":1,"componentType":5123,"count":3,"type":"SCALAR"}],
 "meshes":[{"primitives":[{"attributes":{"POSITION":0},"indices":1}]}],
 "nodes":[{"mesh":0}],"scenes":[{"nodes":[0]}],"scene":0})";
    return gltf;
}

TEST(GltfSiblingLayout, LoadsInsideAGameProject) {
    quat::test::TempDir project("gltf-sibling");
    std::ofstream(project.path() / "game.json") << "{}";
    const fs::path gltf = write_pack(project.path());

    auto mesh = GltfLoader::load_mesh_data(gltf);
    ASSERT_OK(mesh);
    EXPECT_EQ(mesh->indices.size(), 3U);

    engine::cook::CookOptions options; // asset_root left at its default
    options.textures.threads = 1;
    ASSERT_OK(engine::cook::cook_gltf(gltf, project.path() / "models" / "tri.glb", options));
}

TEST(GltfSiblingLayout, OutsideAProjectTheErrorSaysHowToWiden) {
    quat::test::TempDir pack("gltf-sibling-pack");
    const fs::path gltf = write_pack(pack.path());

    auto mesh = GltfLoader::load_mesh_data(gltf);
    ASSERT_ERR(mesh);
    EXPECT_TRUE(contains(mesh.error().message, "glTF buffers[0] uri '../buffers/tri.bin'"))
        << mesh.error().message;
    EXPECT_TRUE(contains(mesh.error().message, "--asset-root")) << mesh.error().message;

    engine::cook::CookOptions options;
    options.textures.threads = 1;
    const fs::path out = pack.path() / "models" / "tri.glb";
    EXPECT_ERR(engine::cook::cook_gltf(gltf, out, options));
    options.asset_root = pack.path();
    EXPECT_OK(engine::cook::cook_gltf(gltf, out, options));
}

} // namespace
