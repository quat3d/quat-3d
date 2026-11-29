// QUAT_mesh_lod: the cooker's levels of detail, written into the glTF that
// fastgltf exported (its exporter writes no unknown extensions). Each cooked
// primitive with levels gets
//
//     "extensions": {"QUAT_mesh_lod": {"levels": [
//         {"indices": <index accessor>, "error": <absolute error>}, ...]}}
//
// (levels 1.., coarser in order; the error in POSITION units), and the name
// goes into extensionsUsed only: other viewers ignore it and draw LOD 0.
// For a .glb the JSON chunk is replaced and the rest of the file kept.

#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "cook/internal.hpp"
#include "engine/core/utf8_path.hpp"

namespace engine::cook::detail {

namespace {

constexpr std::uint32_t k_glb_magic = 0x46546C67U; // "glTF"
constexpr std::uint32_t k_chunk_json = 0x4E4F534AU; // "JSON"
constexpr const char*   k_extension = "QUAT_mesh_lod";

using Json = nlohmann::ordered_json;

[[nodiscard]] std::uint32_t read_u32(const std::vector<char>& b, std::size_t at) {
    std::uint32_t v = 0;
    std::memcpy(&v, b.data() + at, 4);
    return v;
}

void put_u32(std::string& out, std::uint32_t v) {
    char bytes[4];
    std::memcpy(bytes, &v, 4);
    out.append(bytes, 4);
}

[[nodiscard]] bool add_levels(Json& doc, std::span<const GeometryResult::PrimitiveLods> lods) {
    Json* meshes = doc.contains("meshes") ? &doc["meshes"] : nullptr;
    if (meshes == nullptr || !meshes->is_array()) return false;
    for (const GeometryResult::PrimitiveLods& p : lods) {
        if (p.mesh >= meshes->size()) return false;
        Json& mesh = (*meshes)[p.mesh];
        if (!mesh.is_object() || !mesh.contains("primitives")) return false;
        Json& prims = mesh["primitives"];
        if (!prims.is_array() || p.primitive >= prims.size() || !prims[p.primitive].is_object()) {
            return false;
        }
        Json levels = Json::array();
        for (const GeometryResult::LodLevel& l : p.levels) {
            levels.push_back(Json{{"indices", l.accessor}, {"error", static_cast<double>(l.error)}});
        }
        Json& prim = prims[p.primitive];
        if (!prim.contains("extensions")) prim["extensions"] = Json::object();
        if (!prim["extensions"].is_object()) return false;
        prim["extensions"][k_extension] = Json{{"levels", std::move(levels)}};
    }
    if (!doc.contains("extensionsUsed")) doc["extensionsUsed"] = Json::array();
    Json& used = doc["extensionsUsed"];
    if (!used.is_array()) return false;
    bool listed = false;
    for (const Json& e : used) listed = listed || (e.is_string() && e == k_extension);
    if (!listed) used.push_back(k_extension);
    return true;
}

} // namespace

std::expected<void, core::Error>
write_lod_extension(const std::filesystem::path& path, bool binary,
                    std::span<const GeometryResult::PrimitiveLods> lods) {
    if (lods.empty()) return {};
    const std::string where = core::path_to_utf8(path);
    std::vector<char> bytes;
    {
        std::ifstream f(path, std::ios::binary);
        if (!f) return fail("cannot reopen '" + where + "' to add " + k_extension);
        bytes.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    }

    std::size_t json_begin = 0;
    std::size_t json_end = bytes.size();
    if (binary) {
        if (bytes.size() < 20 || read_u32(bytes, 0) != k_glb_magic ||
            read_u32(bytes, 16) != k_chunk_json || read_u32(bytes, 12) > bytes.size() - 20) {
            return fail("'" + where + "' is not the binary glTF just written");
        }
        json_begin = 20;
        json_end = 20 + std::size_t{read_u32(bytes, 12)};
    }
    Json doc = Json::parse(bytes.begin() + static_cast<std::ptrdiff_t>(json_begin),
                           bytes.begin() + static_cast<std::ptrdiff_t>(json_end), nullptr, false);
    if (doc.is_discarded() || !doc.is_object() || !add_levels(doc, lods)) {
        return fail("cannot add " + std::string(k_extension) + " to '" + where + "'");
    }

    std::string json = doc.dump();
    std::string out;
    if (binary) {
        json.resize((json.size() + 3) / 4 * 4, ' '); // chunks are 4-byte aligned
        const std::size_t rest = bytes.size() - json_end; // BIN chunk (and any others)
        out.reserve(20 + json.size() + rest);
        put_u32(out, k_glb_magic);
        put_u32(out, read_u32(bytes, 4)); // version
        put_u32(out, static_cast<std::uint32_t>(20 + json.size() + rest));
        put_u32(out, static_cast<std::uint32_t>(json.size()));
        put_u32(out, k_chunk_json);
        out += json;
        out.append(bytes.data() + json_end, rest);
    } else {
        out = std::move(json);
    }
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    f.write(out.data(), static_cast<std::streamsize>(out.size()));
    if (!f) return fail("cannot rewrite '" + where + "'");
    return {};
}

} // namespace engine::cook::detail
