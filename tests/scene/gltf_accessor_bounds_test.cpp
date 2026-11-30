// glTF accessors are untrusted (issue #243): an accessor's count is a number
// in the JSON, and an accessor with no bufferView has no bytes to bound it.
// Every loader path (mesh, merged mesh, QUAT_mesh_lod, EXT_meshopt_compression,
// skins, animations, and the cooker, which shares parse_gltf) must reject a
// hostile count, offset or sparse block with an error naming the accessor,
// before it allocates from it. Under -fno-exceptions an impossible allocation
// aborts the process.

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <vector>

#include <fastgltf/core.hpp>
#include <glm/glm.hpp>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "engine/scene/gltf_loader.hpp"
#include "scene/gltf/internal.hpp"
#include "support/alloc_probe.hpp"
#include "support/expect_ok.hpp"

namespace {

namespace g = engine::scene::gltf_detail;
using engine::scene::GltfLoader;
using Json = nlohmann::json;

// Nothing here may allocate more than this (the largest legitimate array is
// the 48 MiB of vertices a zero-filled accessor at its limit makes).
constexpr std::size_t k_alloc_bound = std::size_t{64} << 20;

std::string base64(std::span<const std::byte> data) {
    static constexpr char tbl[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const auto at = [&](std::size_t k) {
        return k < data.size() ? static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(data[k]))
                               : 0U;
    };
    std::string out;
    for (std::size_t i = 0; i < data.size(); i += 3) {
        const std::uint32_t n = (at(i) << 16) | (at(i + 1) << 8) | at(i + 2);
        out += tbl[(n >> 18) & 63];
        out += tbl[(n >> 12) & 63];
        out += i + 1 < data.size() ? tbl[(n >> 6) & 63] : '=';
        out += i + 2 < data.size() ? tbl[n & 63] : '=';
    }
    return out;
}

// The buffer of the valid base document:
//   [0, 36)  POSITION: three VEC3 floats          (bufferView 0)
//   [36, 42) indices 0, 1, 2 as u16 (+2 pad)       (bufferView 1)
//   [44, 48) sparse indices: two u16, {1, 2}       (bufferView 2)
//   [48, 72) sparse values: two VEC3 floats        (bufferView 3)
struct Buffer {
    std::array<std::byte, 72> bytes{};
    Buffer() {
        const std::array<float, 9> pos{0, 0, 0, 1, 0, 0, 0, 1, 0};
        std::memcpy(bytes.data(), pos.data(), 36);
        const std::array<std::uint16_t, 3> idx{0, 1, 2};
        std::memcpy(bytes.data() + 36, idx.data(), 6);
        set_sparse_indices(1, 2);
        const std::array<float, 6> values{5, 5, 5, 6, 6, 6};
        std::memcpy(bytes.data() + 48, values.data(), 24);
    }
    void set_sparse_indices(std::uint16_t a, std::uint16_t b) {
        std::memcpy(bytes.data() + 44, &a, 2);
        std::memcpy(bytes.data() + 46, &b, 2);
    }
};

// One indexed triangle; valid as is. Tests corrupt it.
Json base_doc(const Buffer& buffer = Buffer{}) {
    Json d;
    d["asset"] = {{"version", "2.0"}};
    d["buffers"] = Json::array({{{"byteLength", buffer.bytes.size()},
                                 {"uri", "data:application/octet-stream;base64," +
                                             base64(buffer.bytes)}}});
    d["bufferViews"] = Json::array({{{"buffer", 0}, {"byteOffset", 0}, {"byteLength", 36}},
                                    {{"buffer", 0}, {"byteOffset", 36}, {"byteLength", 8}},
                                    {{"buffer", 0}, {"byteOffset", 44}, {"byteLength", 4}},
                                    {{"buffer", 0}, {"byteOffset", 48}, {"byteLength", 24}}});
    d["accessors"] = Json::array(
        {{{"bufferView", 0}, {"componentType", 5126}, {"count", 3}, {"type", "VEC3"}},
         {{"bufferView", 1}, {"componentType", 5123}, {"count", 3}, {"type", "SCALAR"}}});
    d["meshes"] =
        Json::array({{{"primitives", Json::array({{{"attributes", {{"POSITION", 0}}},
                                                   {"indices", 1}}})}}});
    return d;
}

// A sparse block on accessor `a`: `count` overrides from bufferViews 2 and 3.
void add_sparse(Json& d, std::size_t a, std::size_t count, int index_type = 5123) {
    d["accessors"][a]["sparse"] = {
        {"count", count},
        {"indices", {{"bufferView", 2}, {"componentType", index_type}}},
        {"values", {{"bufferView", 3}}}};
}

std::vector<std::byte> bytes_of(const std::string& s) {
    std::vector<std::byte> out(s.size());
    std::memcpy(out.data(), s.data(), s.size());
    return out;
}

// A .glb holding `json` (no BIN chunk).
std::vector<std::byte> glb(std::string json) {
    while (json.size() % 4 != 0) json += ' ';
    const auto u32 = [](std::vector<std::byte>& out, std::uint32_t v) {
        const std::size_t at = out.size();
        out.resize(at + 4);
        std::memcpy(out.data() + at, &v, 4);
    };
    std::vector<std::byte> out;
    u32(out, 0x46546C67U); // "glTF"
    u32(out, 2);
    u32(out, static_cast<std::uint32_t>(12 + 8 + json.size()));
    u32(out, static_cast<std::uint32_t>(json.size()));
    u32(out, 0x4E4F534AU); // "JSON"
    const std::vector<std::byte> text = bytes_of(json);
    out.insert(out.end(), text.begin(), text.end());
    return out;
}

// parse_gltf (fastgltf parse, meshopt decode, validate_asset): the one entry
// every loader and the cooker go through.
std::expected<fastgltf::Asset, engine::core::Error> parse_file(std::span<const std::byte> file) {
    auto data = fastgltf::GltfDataBuffer::FromBytes(file.data(), file.size());
    if (data.error() != fastgltf::Error::None) {
        return g::fail("wrap failed");
    }
    return g::parse_gltf(data.get(), ".");
}

std::expected<fastgltf::Asset, engine::core::Error> parse(const Json& doc) {
    return parse_file(bytes_of(doc.dump()));
}

std::expected<engine::scene::MeshData, engine::core::Error> load_mesh(const Json& doc) {
    return GltfLoader::load_mesh_data_from_memory(bytes_of(doc.dump()), ".");
}

// The load fails, its error contains `needle`, and nothing large was
// allocated on the way.
void expect_rejected(const Json& doc, const std::string& needle) {
    quat::test::AllocProbe probe;
    const auto parsed = parse(doc);
    ASSERT_FALSE(parsed.has_value()) << "accepted: " << doc.dump();
    EXPECT_NE(parsed.error().message.find(needle), std::string::npos)
        << "error: " << parsed.error().message;
    const auto mesh = load_mesh(doc);
    ASSERT_FALSE(mesh.has_value());
    EXPECT_LT(probe.largest(), k_alloc_bound);
}

TEST(GltfAccessorBounds, BaseDocumentLoads) {
    const auto mesh = load_mesh(base_doc());
    ASSERT_OK(mesh);
    EXPECT_EQ(mesh->vertices.size(), 3U);
    EXPECT_EQ(mesh->indices.size(), 3U);
}

// The file from issue #243, verbatim: on the old code resize(1e11) aborted.
TEST(GltfAccessorBounds, IssueReproNoBufferViewHugeCount) {
    const std::string text =
        R"({"asset":{"version":"2.0"},)"
        R"("accessors":[{"componentType":5126,"type":"VEC3","count":100000000000}],)"
        R"("meshes":[{"primitives":[{"attributes":{"POSITION":0}}]}]})";
    quat::test::AllocProbe probe;
    const auto parsed = parse_file(bytes_of(text));
    ASSERT_ERR(parsed);
    EXPECT_NE(parsed.error().message.find("accessor 0"), std::string::npos)
        << parsed.error().message;
    ASSERT_ERR(GltfLoader::load_mesh_data_from_memory(bytes_of(text), "."));
    // The same document in a .glb container.
    ASSERT_ERR(parse_file(glb(text)));
    ASSERT_ERR(GltfLoader::load_mesh_data_from_memory(glb(text), "."));
    EXPECT_LT(probe.largest(), k_alloc_bound);
}

// A zero-filled accessor under the global cap but past the zero-filled one:
// the old code allocated 48 MiB of vertices per reference from a few bytes.
TEST(GltfAccessorBounds, ZeroFilledAccessorPastItsLimit) {
    Json d = base_doc();
    d["accessors"][0].erase("bufferView");
    d["accessors"][0]["count"] = g::k_max_unbacked_accessor_elements + 2; // a multiple of 3
    d["meshes"][0]["primitives"][0].erase("indices");
    expect_rejected(d, "accessor 0 has no bufferView");

    // At the limit it is a (degenerate, all-zero) mesh, and loads.
    d["accessors"][0]["count"] = g::k_max_unbacked_accessor_elements - 1;
    ASSERT_OK(parse(d));
}

TEST(GltfAccessorBounds, CountBeyondTheGlobalLimit) {
    Json d = base_doc();
    d["accessors"][1].erase("bufferView");
    d["accessors"][1]["count"] = std::numeric_limits<std::uint64_t>::max();
    expect_rejected(d, "accessor 1 count");
}

TEST(GltfAccessorBounds, CountPastTheView) {
    Json d = base_doc();
    d["accessors"][0]["count"] = 4; // 48 bytes from a 36-byte view
    expect_rejected(d, "accessor 0 (count 4, byteOffset 0) exceeds bufferView 0");
}

TEST(GltfAccessorBounds, StrideRunsPastTheView) {
    Json d = base_doc();
    d["bufferViews"][0]["byteStride"] = 16; // 2 * 16 + 12 = 44 > 36
    expect_rejected(d, "exceeds bufferView 0");
}

// Offsets whose sum with the length wraps around 2^64.
TEST(GltfAccessorBounds, OffsetOverflow) {
    constexpr std::uint64_t k_huge = std::numeric_limits<std::uint64_t>::max() - 7;
    Json d = base_doc();
    d["accessors"][0]["byteOffset"] = k_huge;
    expect_rejected(d, "exceeds bufferView 0");

    Json v = base_doc();
    v["bufferViews"][0]["byteOffset"] = k_huge;
    expect_rejected(v, "bufferView 0 exceeds its buffer");

    Json s = base_doc();
    add_sparse(s, 0, 2);
    s["accessors"][0]["sparse"]["indices"]["byteOffset"] = k_huge;
    expect_rejected(s, "accessor 0 sparse indices exceed bufferView 2");
}

TEST(GltfAccessorBounds, ValidSparseOverridesApply) {
    Json d = base_doc();
    add_sparse(d, 0, 2);
    const auto mesh = load_mesh(d);
    ASSERT_OK(mesh);
    EXPECT_EQ(mesh->vertices[0].position, glm::vec3(0.0F));
    EXPECT_EQ(mesh->vertices[1].position, glm::vec3(5.0F));
    EXPECT_EQ(mesh->vertices[2].position, glm::vec3(6.0F));
}

TEST(GltfAccessorBounds, SparseIndexPastTheCount) {
    Buffer b;
    b.set_sparse_indices(1, 3); // the accessor holds 3 elements
    Json d = base_doc(b);
    add_sparse(d, 0, 2);
    expect_rejected(d, "accessor 0 sparse index 3 at 1");
}

TEST(GltfAccessorBounds, SparseIndicesNotIncreasing) {
    Buffer b;
    b.set_sparse_indices(2, 1);
    Json d = base_doc(b);
    add_sparse(d, 0, 2);
    expect_rejected(d, "not strictly increasing");
}

TEST(GltfAccessorBounds, SparseCountAndStorage) {
    Json more = base_doc();
    add_sparse(more, 0, 4); // more overrides than elements
    expect_rejected(more, "accessor 0 sparse count 4");

    Json values = base_doc();
    add_sparse(values, 0, 3, 5121); // 3 u8 indices fit their view; 3 VEC3 values (36 B) do not
    expect_rejected(values, "accessor 0 sparse values exceed bufferView 3");

    Json float_indices = base_doc();
    add_sparse(float_indices, 0, 1, 5126);
    expect_rejected(float_indices, "accessor 0 sparse indices are not an unsigned integer type");
}

// Sparse storage on a zero-filled accessor still has the accessor's count:
// on the old code this was 1e11 iterations after a 4.8 TB resize.
TEST(GltfAccessorBounds, SparseOnAZeroFilledAccessorWithHugeCount) {
    Json d = base_doc();
    d["accessors"][0].erase("bufferView");
    d["accessors"][0]["count"] = 99999999999ULL;
    add_sparse(d, 0, 2);
    d["meshes"][0]["primitives"][0].erase("indices");
    expect_rejected(d, "accessor 0 count 99999999999");
}

// fastgltf reads an element of the type the loader asks for: a SCALAR
// POSITION read as VEC3 runs 8 bytes past its view's end.
TEST(GltfAccessorBounds, AttributeTypeMustMatchItsUse) {
    Json d = base_doc();
    d["accessors"][0]["type"] = "SCALAR";
    d["accessors"][0]["count"] = 3;
    expect_rejected(d, "mesh 0 primitive 0: POSITION accessor 0 is SCALAR, expected VEC3");

    Json n = base_doc();
    n["accessors"].push_back(
        {{"bufferView", 0}, {"componentType", 5126}, {"count", 3}, {"type", "VEC2"}});
    n["meshes"][0]["primitives"][0]["attributes"]["NORMAL"] = 2;
    expect_rejected(n, "NORMAL accessor 2 is VEC2, expected VEC3");

    Json i = base_doc();
    i["accessors"][1]["componentType"] = 5126; // two floats in the 8-byte view
    i["accessors"][1]["count"] = 2;
    expect_rejected(i, "index accessor 1 is not unsigned integer scalars");
}

// One accessor referenced by many primitives: each is extracted, so the
// per-file vertex limit bounds the total (the old code merged 17 Mi zero
// vertices, 800 MB, from a file of a few hundred bytes).
TEST(GltfAccessorBounds, ManyPrimitivesSharingOneAccessor) {
    Json d = base_doc();
    d["accessors"][0].erase("bufferView");
    d["accessors"][0]["count"] = g::k_max_unbacked_accessor_elements - 1;
    Json prims = Json::array();
    const std::size_t n = g::k_max_vertices / (g::k_max_unbacked_accessor_elements - 1) + 1;
    for (std::size_t p = 0; p < n; ++p) prims.push_back({{"attributes", {{"POSITION", 0}}}});
    d["meshes"][0]["primitives"] = prims;
    expect_rejected(d, "the file's meshes exceed the limit of " +
                           std::to_string(g::k_max_vertices) + " vertices");
}

// QUAT_mesh_lod: a level's index accessor is an ordinary accessor, bounded
// before attach_lods reserves for it (the old code reserved 12 GiB here).
TEST(GltfAccessorBounds, MeshLodLevelWithHugeCount) {
    Json d = base_doc();
    d["extensionsUsed"] = Json::array({"QUAT_mesh_lod"});
    d["accessors"].push_back({{"componentType", 5125}, {"count", 3221225472ULL}, {"type", "SCALAR"}});
    d["meshes"][0]["primitives"][0]["extensions"]["QUAT_mesh_lod"] = {
        {"levels", Json::array({{{"indices", 2}, {"error", 0.1}}})}};
    expect_rejected(d, "accessor 2 count 3221225472");
}

TEST(GltfAccessorBounds, MeshoptViewClaimingHugeCount) {
    Json d = base_doc();
    d["extensionsUsed"] = Json::array({"EXT_meshopt_compression"});
    d["bufferViews"][0]["byteLength"] = std::uint64_t{1} << 42;
    d["bufferViews"][0]["extensions"]["EXT_meshopt_compression"] = {
        {"buffer", 0}, {"byteOffset", 0}, {"byteLength", 36}, {"byteStride", 4},
        {"mode", "ATTRIBUTES"}, {"count", std::uint64_t{1} << 40}};
    expect_rejected(d, "EXT_meshopt_compression bufferView 0");
}

TEST(GltfAccessorBounds, SkinInverseBindMatricesMustBeMat4) {
    Json d = base_doc();
    d["nodes"] = Json::array({{{"mesh", 0}, {"skin", 0}}, {{"name", "bone"}}});
    d["skins"] = Json::array({{{"joints", Json::array({1})}, {"inverseBindMatrices", 0}}});
    expect_rejected(d, "skin 0: inverse bind matrix accessor 0 is not float MAT4");
}

TEST(GltfAccessorBounds, AnimationAccessorTypes) {
    Json d = base_doc();
    d["nodes"] = Json::array({{{"mesh", 0}}});
    d["animations"] = Json::array({{{"samplers", Json::array({{{"input", 0}, {"output", 0}}})},
                                    {"channels", Json::array({{{"sampler", 0},
                                                               {"target", {{"node", 0},
                                                                           {"path", "translation"}}}}})}}});
    expect_rejected(d, "animation 0 sampler 0: input accessor 0 is not float SCALAR");
}

// A SCALAR sampler output (morph-target weights) is read as scalars; the old
// code read it as VEC3, past the end of its view.
TEST(GltfAccessorBounds, ScalarAnimationOutputIsReadAsScalars) {
    Buffer b;
    const std::array<float, 3> keys{0.0F, 1.0F, 2.0F};
    const std::array<float, 3> weights{0.25F, 0.5F, 0.75F};
    std::memcpy(b.bytes.data() + 48, keys.data(), 12);
    std::memcpy(b.bytes.data() + 60, weights.data(), 12);
    Json d = base_doc(b);
    d["bufferViews"].push_back({{"buffer", 0}, {"byteOffset", 48}, {"byteLength", 12}});
    d["bufferViews"].push_back({{"buffer", 0}, {"byteOffset", 60}, {"byteLength", 12}});
    d["accessors"].push_back(
        {{"bufferView", 4}, {"componentType", 5126}, {"count", 3}, {"type", "SCALAR"}});
    d["accessors"].push_back(
        {{"bufferView", 5}, {"componentType", 5126}, {"count", 3}, {"type", "SCALAR"}});
    d["nodes"] = Json::array({{{"mesh", 0}}});
    d["animations"] = Json::array(
        {{{"samplers", Json::array({{{"input", 2}, {"output", 3}}})},
          {"channels",
           Json::array({{{"sampler", 0}, {"target", {{"node", 0}, {"path", "weights"}}}}})}}});
    const auto asset = parse(d);
    ASSERT_OK(asset);
    const auto clips = g::extract_animations(*asset);
    ASSERT_EQ(clips.size(), 1U);
    ASSERT_EQ(clips[0].samplers.size(), 1U);
    const auto& out = clips[0].samplers[0].output;
    ASSERT_EQ(out.size(), 3U);
    for (std::size_t k = 0; k < 3; ++k) {
        EXPECT_EQ(out[k], glm::vec4(weights[k], 0.0F, 0.0F, 0.0F)) << "key " << k;
    }
}

// A triangle primitive must have POSITION: its count bounds the other
// attributes and enters the per-file totals. Without it a 1 Mi-element
// zero-filled JOINTS_0 went unchecked into max_weighted_joint.
TEST(GltfAccessorBounds, TrianglePrimitiveWithoutPosition) {
    Json d = base_doc();
    d["accessors"].push_back(
        {{"componentType", 5121}, {"count", 3}, {"type", "VEC4"}}); // zero-filled joints
    d["accessors"].push_back({{"componentType", 5126}, {"count", 3}, {"type", "VEC4"}});
    d["meshes"][0]["primitives"][0]["attributes"] = {{"JOINTS_0", 2}, {"WEIGHTS_0", 3}};
    expect_rejected(d, "mesh 0 primitive 0: triangle primitive has no POSITION attribute");
}

// A skin: node 0 instances the mesh, joints are nodes 1 and 2.
Json skinned_doc(std::size_t ibm_count) {
    Json d = base_doc();
    d["nodes"] = Json::array({{{"mesh", 0}, {"skin", 0}}, {{"children", {2}}}, Json::object()});
    d["accessors"].push_back({{"componentType", 5126}, {"count", ibm_count}, {"type", "MAT4"}});
    d["skins"] = Json::array({{{"joints", Json::array({1, 2})}, {"inverseBindMatrices", 2}}});
    return d;
}

TEST(GltfAccessorBounds, InverseBindMatricesCoverEveryJoint) {
    expect_rejected(skinned_doc(1), "skin 0: inverse bind matrix accessor 2 has 1 matrices for 2 joints");

    // As many matrices as joints, or more (the extras are never read),
    // load.
    for (const std::size_t count : {std::size_t{2}, std::size_t{5}}) {
        const auto asset = parse(skinned_doc(count));
        ASSERT_OK(asset);
        const auto skeletons = g::extract_skeletons(*asset);
        ASSERT_EQ(skeletons.size(), 1U);
        ASSERT_EQ(skeletons[0].joints.size(), 2U);
    }
}

// JOINTS_0 / WEIGHTS_0 component types: a float joint index would be
// converted float -> uint from an arbitrary value.
TEST(GltfAccessorBounds, SkinAttributeComponentTypes) {
    const auto with_skin_attributes = [](int joints_type, int weights_type, bool normalized) {
        Json d = base_doc();
        d["bufferViews"].push_back({{"buffer", 0}, {"byteOffset", 0}, {"byteLength", 72}});
        d["accessors"].push_back(
            {{"bufferView", 4}, {"componentType", joints_type}, {"count", 3}, {"type", "VEC4"}});
        d["accessors"].push_back({{"bufferView", 4},
                                  {"componentType", weights_type},
                                  {"normalized", normalized},
                                  {"count", 3},
                                  {"type", "VEC4"}});
        d["meshes"][0]["primitives"][0]["attributes"]["JOINTS_0"] = 2;
        d["meshes"][0]["primitives"][0]["attributes"]["WEIGHTS_0"] = 3;
        return d;
    };
    ASSERT_OK(parse(with_skin_attributes(5121, 5126, false)));
    ASSERT_OK(parse(with_skin_attributes(5123, 5121, true)));
    expect_rejected(with_skin_attributes(5126, 5126, false),
                    "JOINTS_0 accessor 2 is not unsigned byte or short");
    expect_rejected(with_skin_attributes(5125, 5126, false),
                    "JOINTS_0 accessor 2 is not unsigned byte or short");
    expect_rejected(with_skin_attributes(5121, 5121, false),
                    "WEIGHTS_0 accessor 3 is not float or normalized unsigned byte or short");
}

TEST(GltfAccessorBounds, ByteStrideAndAlignment) {
    Json stride = base_doc();
    stride["bufferViews"][1]["byteStride"] = 2; // u16 indices, but below the minimum of 4
    expect_rejected(stride, "bufferView 1 byteStride 2 is not a multiple of 4 in 4..252");

    Json odd = base_doc();
    odd["bufferViews"][0]["byteStride"] = 14;
    expect_rejected(odd, "bufferView 0 byteStride 14");

    Json offset = base_doc();
    offset["accessors"][1]["byteOffset"] = 1; // u16 at an odd offset (still inside the view)
    offset["accessors"][1]["count"] = 3;
    expect_rejected(offset, "accessor 1 byteOffset 1 is not aligned to its 2-byte components");

    Json view_offset = base_doc();
    view_offset["bufferViews"][1]["byteOffset"] = 37; // view at an odd buffer offset
    view_offset["bufferViews"][1]["byteLength"] = 7;
    expect_rejected(view_offset, "accessor 1 byteOffset 0 is not aligned");
}

// Random accessor fields over the base document: every load returns (an
// error or a mesh), never allocates past the bound, and a loaded mesh is
// self-consistent. Fixed seed, so a failure reproduces.
TEST(GltfAccessorBounds, FuzzAccessorFields) {
    std::mt19937_64 rng(0x243243243ULL);
    const auto pick = [&](const auto& options) {
        return options[std::uniform_int_distribution<std::size_t>(0, options.size() - 1)(rng)];
    };
    const std::array<std::uint64_t, 12> counts{0, 1, 2, 3, 4, 6, 9, 255,
                                               g::k_max_unbacked_accessor_elements + 1,
                                               g::k_max_accessor_elements + 1,
                                               std::uint64_t{1} << 32,
                                               std::numeric_limits<std::uint64_t>::max()};
    const std::array<std::uint64_t, 8> offsets{0, 1, 4, 12, 35, 36, 1ULL << 32,
                                               std::numeric_limits<std::uint64_t>::max() - 3};
    const std::array<int, 6> views{-1, 0, 1, 2, 3, 9};
    const std::array<const char*, 5> types{"SCALAR", "VEC2", "VEC3", "VEC4", "MAT4"};
    const std::array<int, 6> components{5120, 5121, 5122, 5123, 5125, 5126};
    const std::array<std::uint64_t, 5> strides{4, 6, 12, 16, 252};
    std::size_t loaded = 0;
    for (int iter = 0; iter < 3000; ++iter) {
        Buffer b;
        b.set_sparse_indices(static_cast<std::uint16_t>(pick(counts) & 0xFFFFU),
                             static_cast<std::uint16_t>(pick(counts) & 0xFFFFU));
        Json d = base_doc(b);
        const std::size_t a = rng() % 2;
        Json& acc = d["accessors"][a];
        switch (rng() % 7) {
            case 0: acc["count"] = pick(counts); break;
            case 1: acc["byteOffset"] = pick(offsets); break;
            case 2: {
                const int v = pick(views);
                if (v < 0) acc.erase("bufferView");
                else acc["bufferView"] = v;
                acc["count"] = pick(counts);
                break;
            }
            case 3: acc["type"] = pick(types); break;
            case 4: acc["componentType"] = pick(components); break;
            case 5:
                add_sparse(d, a, rng() % 4, pick(components));
                if (rng() % 2 == 0) acc["count"] = pick(counts);
                break;
            default: d["bufferViews"][rng() % 4]["byteStride"] = pick(strides); break;
        }
        quat::test::AllocProbe probe;
        const auto mesh = load_mesh(d);
        ASSERT_LT(probe.largest(), k_alloc_bound) << "iteration " << iter << ": " << d.dump();
        if (!mesh) continue;
        ++loaded;
        for (const std::uint32_t i : mesh->indices) {
            ASSERT_LT(i, mesh->vertices.size()) << "iteration " << iter << ": " << d.dump();
        }
    }
    EXPECT_GT(loaded, 0U); // the corpus is not all rejections
}

} // namespace
