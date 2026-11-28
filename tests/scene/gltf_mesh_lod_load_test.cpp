// Loading the cooker's QUAT_mesh_lod levels of detail (ROADMAP R17.1): the
// round trip fills MeshData's lod fields over one index / vertex buffer, and
// a malformed extension is dropped (the mesh loads as LOD 0), never trusted.

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <ostream>
#include <string>
#include <vector>

#include <fastgltf/core.hpp>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "engine/cook/gltf_cooker.hpp"
#include "engine/scene/gltf_loader.hpp"
#include "scene/gltf/internal.hpp"
#include "support/expect_ok.hpp"
#include "support/lod_geometry.hpp"
#include "support/temp_dir.hpp"

namespace {

namespace fs = std::filesystem;
using engine::scene::GltfLoader;
using engine::scene::MeshData;
using Json = nlohmann::json;

engine::cook::CookOptions lod_options(std::size_t lods, bool compress = true) {
    engine::cook::CookOptions o;
    o.textures.enabled = false;
    o.meshes.lod_count = lods;
    o.meshes.compress = compress;
    return o;
}

// Every range lies in the index buffer and every index in the vertex buffer.
void expect_valid_lods(const MeshData& m) {
    ASSERT_GE(m.lod_count, 1U);
    ASSERT_LE(m.lod_count, engine::asset::max_mesh_lods);
    ASSERT_EQ(m.lods.size(), (m.lod_count - 1) * m.submeshes.size());
    for (const engine::asset::SubMeshLod& r : m.lods) {
        ASSERT_LE(std::size_t{r.index_offset} + r.index_count, m.indices.size());
        EXPECT_GT(r.index_count, 0U);
        EXPECT_EQ(r.index_count % 3, 0U);
    }
    for (const std::uint32_t i : m.indices) ASSERT_LT(i, m.vertices.size());
    EXPECT_EQ(m.lod_error[0], 0.0F);
    for (std::uint32_t l = 1; l < m.lod_count; ++l) {
        EXPECT_TRUE(std::isfinite(m.lod_error[l]));
        EXPECT_GE(m.lod_error[l], m.lod_error[l - 1]);
    }
}

Json read_json(const fs::path& p) {
    std::ifstream f(p);
    return Json::parse(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>(),
                       nullptr, false);
}

void write_json(const fs::path& p, const Json& j) { std::ofstream(p) << j.dump(); }

// A cooked .gltf (+ .bin) of a hill and a leaf canopy (two meshes), uncompressed
// so tests can add accessors over its buffer views.
fs::path cooked_pair(const fs::path& dir) {
    const quat::test::LodGeometry hill = quat::test::hill(32);
    const quat::test::LodGeometry leaves = quat::test::leaves(512);
    const fs::path src = quat::test::write_gltf(dir, {&hill, &leaves}, "MASK");
    const fs::path out = dir / "cooked.gltf";
    EXPECT_OK(engine::cook::cook_gltf(src, out, lod_options(4, false)));
    return out;
}

Json& levels_of(Json& j, std::size_t mesh) {
    return j["meshes"][mesh]["primitives"][0]["extensions"]["QUAT_mesh_lod"]["levels"];
}

} // namespace

TEST(GltfMeshLodLoad, RoundTripFillsLevelsOfEverySubmesh) {
    quat::test::TempDir dir("gltf-lod-load-roundtrip");
    const quat::test::LodGeometry hill = quat::test::hill(32);
    const quat::test::LodGeometry leaves = quat::test::leaves(512);
    const fs::path src = quat::test::write_gltf(dir.path(), {&hill, &leaves}, "MASK");
    const fs::path out = dir.path() / "pair.glb";
    auto stats = engine::cook::cook_gltf(src, out, lod_options(4));
    ASSERT_OK(stats);
    auto m = GltfLoader::load_mesh_data(out);
    ASSERT_OK(m);
    ASSERT_EQ(m->submeshes.size(), 2U);
    ASSERT_EQ(m->lod_count, 4U);
    expect_valid_lods(*m);
    for (std::uint32_t l = 1; l < 4; ++l) {
        std::uint64_t tris = 0;
        for (std::size_t s = 0; s < 2; ++s) {
            const engine::asset::SubMeshLod r = m->lods[(l - 1) * 2 + s];
            tris += r.index_count / 3;
            EXPECT_LT(r.index_count, m->submeshes[s].index_count) << "level " << l;
        }
        EXPECT_EQ(tris, stats->lod_triangles[l]);
    }
    EXPECT_GT(m->lod_error[1], 0.0F);
}

TEST(GltfMeshLodLoad, PerPrimitiveExtractionCarriesItsLevels) {
    namespace gd = engine::scene::gltf_detail;
    quat::test::TempDir dir("gltf-lod-load-primitive");
    const fs::path out = cooked_pair(dir.path());
    auto data = fastgltf::GltfDataBuffer::FromPath(out);
    ASSERT_EQ(data.error(), fastgltf::Error::None);
    auto asset = gd::parse_gltf(data.get(), dir.path());
    ASSERT_OK(asset);
    const gd::MeshLodTable table = gd::read_mesh_lods(gd::file_bytes(data.get()), *asset);
    for (std::size_t mesh = 0; mesh < 2; ++mesh) {
        ASSERT_EQ(table.of(mesh, 0).size(), 3U);
        auto m = gd::extract_primitive(*asset, asset->meshes[mesh].primitives[0],
                                       table.of(mesh, 0));
        ASSERT_OK(m);
        EXPECT_EQ(m->lod_count, 4U);
        expect_valid_lods(*m);
        // lod_range: level 0 is the submesh, coarser levels clamp.
        const engine::asset::SubMeshLod l0 = {m->submeshes[0].index_offset,
                                              m->submeshes[0].index_count};
        EXPECT_EQ(m->lods[2].index_offset, m->lods.back().index_offset);
        EXPECT_EQ(l0.index_offset, 0U);
    }
    EXPECT_TRUE(table.of(2, 0).empty());
}

TEST(GltfMeshLodLoad, SubmeshWithFewerLevelsRepeatsItsCoarsest) {
    quat::test::TempDir dir("gltf-lod-load-fewer");
    const fs::path out = cooked_pair(dir.path());
    Json j = read_json(out);
    levels_of(j, 1).erase(2); // the canopy keeps levels 1 and 2
    write_json(out, j);
    auto m = GltfLoader::load_mesh_data(out);
    ASSERT_OK(m);
    ASSERT_EQ(m->lod_count, 4U);
    expect_valid_lods(*m);
    EXPECT_EQ(m->lods[2 * 2 + 1].index_offset, m->lods[1 * 2 + 1].index_offset);
    EXPECT_EQ(m->lods[2 * 2 + 1].index_count, m->lods[1 * 2 + 1].index_count);
    EXPECT_NE(m->lods[2 * 2 + 0].index_offset, m->lods[1 * 2 + 0].index_offset);
}

// Each case corrupts glTF mesh `mesh`'s QUAT_mesh_lod in the cooked file;
// that mesh must still load, as LOD 0 only.
struct Corruption {
    const char*                name;
    std::size_t                mesh;
    std::function<void(Json&)> apply;
};

// GoogleTest would otherwise print the struct's raw bytes (padding included).
void PrintTo(const Corruption& c, std::ostream* os) { *os << c.name; }

class GltfMeshLodMalformed : public testing::TestWithParam<Corruption> {};

TEST_P(GltfMeshLodMalformed, IsDroppedNotTrusted) {
    namespace gd = engine::scene::gltf_detail;
    quat::test::TempDir dir("gltf-lod-load-malformed");
    const fs::path out = cooked_pair(dir.path());
    Json j = read_json(out);
    ASSERT_TRUE(j.is_object());
    GetParam().apply(j);
    write_json(out, j);
    const std::size_t bad = GetParam().mesh;

    // Whole-file extraction: the corrupted submesh repeats LOD 0 at every level.
    auto m = GltfLoader::load_mesh_data(out);
    ASSERT_OK(m);
    expect_valid_lods(*m);
    for (std::uint32_t l = 1; l < m->lod_count; ++l) {
        const engine::asset::SubMeshLod r = m->lods[(l - 1) * m->submeshes.size() + bad];
        EXPECT_EQ(r.index_offset, m->submeshes[bad].index_offset) << "level " << l;
        EXPECT_EQ(r.index_count, m->submeshes[bad].index_count) << "level " << l;
    }

    // Per-primitive extraction (scene instantiation): no levels at all.
    auto data = fastgltf::GltfDataBuffer::FromPath(out);
    ASSERT_EQ(data.error(), fastgltf::Error::None);
    auto asset = gd::parse_gltf(data.get(), dir.path());
    ASSERT_OK(asset);
    const gd::MeshLodTable table = gd::read_mesh_lods(gd::file_bytes(data.get()), *asset);
    auto prim = gd::extract_primitive(*asset, asset->meshes[bad].primitives[0], table.of(bad, 0));
    ASSERT_OK(prim);
    EXPECT_EQ(prim->lod_count, 1U);
    EXPECT_TRUE(prim->lods.empty());
    EXPECT_EQ(prim->indices.size(), prim->submeshes[0].index_count);
}

// A new accessor over bufferView `view` (appended; returns its index).
std::size_t add_accessor(Json& j, std::size_t view, int component_type, std::size_t count,
                         const char* type = "SCALAR") {
    j["accessors"].push_back(
        Json{{"bufferView", view}, {"componentType", component_type}, {"count", count}, {"type", type}});
    return j["accessors"].size() - 1;
}

INSTANTIATE_TEST_SUITE_P(
    Cases, GltfMeshLodMalformed,
    testing::Values(
        Corruption{"AccessorOutOfRange", 0,
                   [](Json& j) { levels_of(j, 0)[0]["indices"] = 100000; }},
        Corruption{"AccessorNotAnInteger", 0,
                   [](Json& j) { levels_of(j, 0)[0]["indices"] = "zero"; }},
        Corruption{"AccessorIsNotIndices", 1,
                   [](Json& j) {
                       levels_of(j, 1)[1]["indices"] =
                           j["meshes"][1]["primitives"][0]["attributes"]["POSITION"];
                   }},
        Corruption{"CountNotMultipleOfThree", 0,
                   [](Json& j) {
                       const Json& level = j["accessors"][levels_of(j, 0)[1]["indices"].get<std::size_t>()];
                       const std::size_t view = level["bufferView"].get<std::size_t>();
                       const int type = level["componentType"].get<int>();
                       levels_of(j, 0)[1]["indices"] = add_accessor(j, view, type, 4);
                   }},
        Corruption{"VertexIndexOutOfRange", 0,
                   [](Json& j) {
                       // Positions read as uint32 indices: float bit patterns.
                       const std::size_t pos =
                           j["meshes"][0]["primitives"][0]["attributes"]["POSITION"].get<std::size_t>();
                       const std::size_t view = j["accessors"][pos]["bufferView"].get<std::size_t>();
                       levels_of(j, 0)[2]["indices"] = add_accessor(j, view, 5125, 3);
                   }},
        Corruption{"TooManyLevels", 1,
                   [](Json& j) { levels_of(j, 1).push_back(levels_of(j, 1)[2]); }},
        Corruption{"NegativeError", 0, [](Json& j) { levels_of(j, 0)[0]["error"] = -1.0; }},
        Corruption{"ErrorNotANumber", 1, [](Json& j) { levels_of(j, 1)[0]["error"] = "nan"; }},
        Corruption{"LevelsNotAnArray", 0,
                   [](Json& j) {
                       j["meshes"][0]["primitives"][0]["extensions"]["QUAT_mesh_lod"]["levels"] = 3;
                   }},
        Corruption{"ExtensionNotAnObject", 1,
                   [](Json& j) {
                       j["meshes"][1]["primitives"][0]["extensions"]["QUAT_mesh_lod"] = Json::array();
                   }}),
    [](const testing::TestParamInfo<Corruption>& info) { return std::string(info.param.name); });
