// QUAT_mesh_lod: levels of detail the cooker stores per primitive
// (src/cook/lod_extension.cpp), read into MeshData's lod fields.
//
// fastgltf keeps no unknown primitive extensions, so the extension is read
// from the file's JSON (the JSON chunk of a .glb) — only when extensionsUsed
// names it. Everything in it is untrusted: a defect drops that mesh's levels
// (logged once) and the mesh loads as LOD 0 only.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>

#include <fastgltf/tools.hpp>
#include <nlohmann/json.hpp>

#include "engine/core/json_fields.hpp"
#include "engine/core/log.hpp"
#include "scene/gltf/internal.hpp"

namespace engine::scene::gltf_detail {

namespace {

constexpr std::string_view k_extension = "QUAT_mesh_lod";
constexpr std::uint32_t    k_glb_magic = 0x46546C67U;  // "glTF"
constexpr std::uint32_t    k_chunk_json = 0x4E4F534AU; // "JSON"

using Json = nlohmann::json;

[[nodiscard]] std::uint32_t read_u32(std::span<const std::byte> b, std::size_t at) {
    std::uint32_t v = 0;
    std::memcpy(&v, b.data() + at, 4);
    return v;
}

// The JSON text of a .gltf, or of a .glb's JSON chunk; empty when malformed.
[[nodiscard]] std::span<const std::byte> json_text(std::span<const std::byte> file) {
    if (file.size() < 4 || read_u32(file, 0) != k_glb_magic) return file;
    if (file.size() < 20 || read_u32(file, 16) != k_chunk_json) return {};
    const std::uint32_t length = read_u32(file, 12);
    if (length > file.size() - 20) return {};
    return file.subspan(20, length);
}

void warn(std::size_t mesh, const std::string& what) {
    core::log(core::LogLevel::warn, "gltf", "mesh {}: {} dropped: {}", mesh, k_extension, what);
}

// One primitive's extension object -> its levels; an error names the defect.
[[nodiscard]] std::expected<std::vector<LodLevelRef>, std::string>
read_levels(const Json& ext, const fastgltf::Asset& asset, const fastgltf::Primitive& prim) {
    core::JsonFields f(ext, std::string(k_extension), false);
    const Json* levels = f.raw("levels");
    if (!f.ok()) return std::unexpected(f.finish().error().message);
    if (levels == nullptr || !levels->is_array()) return std::unexpected("expected a levels array");
    if (levels->size() + 1 > asset::max_mesh_lods) {
        return std::unexpected("more than " + std::to_string(asset::max_mesh_lods - 1) + " levels");
    }
    if (prim.type != fastgltf::PrimitiveType::Triangles) {
        return std::unexpected("primitive is not a triangle list");
    }
    std::vector<LodLevelRef> out;
    for (std::size_t l = 0; l < levels->size(); ++l) {
        LodLevelRef ref;
        std::size_t accessor = asset.accessors.size();
        core::JsonFields lf((*levels)[l], "levels[" + std::to_string(l) + "]", false);
        lf.integer("indices", accessor, 0, static_cast<std::int64_t>(asset.accessors.size()) - 1)
            .number("error", ref.error, 0.0F);
        if (auto ok = lf.finish(); !ok) return std::unexpected(ok.error().message);
        if (accessor >= asset.accessors.size()) {
            return std::unexpected("levels[" + std::to_string(l) + "]: missing indices");
        }
        const fastgltf::Accessor& acc = asset.accessors[accessor];
        const bool index_type = acc.componentType == fastgltf::ComponentType::UnsignedByte ||
                                acc.componentType == fastgltf::ComponentType::UnsignedShort ||
                                acc.componentType == fastgltf::ComponentType::UnsignedInt;
        if (acc.type != fastgltf::AccessorType::Scalar || !index_type || acc.normalized) {
            return std::unexpected("levels[" + std::to_string(l) +
                                   "]: accessor is not an unsigned integer index list");
        }
        if (acc.count == 0 || acc.count % 3 != 0) {
            return std::unexpected("levels[" + std::to_string(l) +
                                   "]: index count is not a positive multiple of 3");
        }
        ref.accessor = accessor;
        out.push_back(ref);
    }
    return out;
}

} // namespace

std::span<const std::byte> file_bytes(const fastgltf::GltfDataBuffer& data) {
    const auto bytes = static_cast<fastgltf::span<std::byte>>(data);
    return {bytes.data(), bytes.size()};
}

std::span<const LodLevelRef> MeshLodTable::of(std::size_t mesh, std::size_t primitive) const {
    if (mesh >= levels.size() || primitive >= levels[mesh].size()) return {};
    return levels[mesh][primitive];
}

MeshLodTable read_mesh_lods(std::span<const std::byte> file, const fastgltf::Asset& asset) {
    MeshLodTable table;
    if (std::none_of(asset.extensionsUsed.begin(), asset.extensionsUsed.end(),
                     [](const auto& e) { return std::string_view(e) == k_extension; })) {
        return table;
    }
    const std::span<const std::byte> text = json_text(file);
    const auto* chars = reinterpret_cast<const char*>(text.data());
    const Json doc = Json::parse(chars, chars + text.size(), nullptr, false);
    const Json* meshes = doc.is_object() && doc.contains("meshes") ? &doc["meshes"] : nullptr;
    if (meshes == nullptr || !meshes->is_array() || meshes->size() != asset.meshes.size()) {
        core::log(core::LogLevel::warn, "gltf", "{}: cannot read the glTF JSON; ignored",
                  k_extension);
        return table;
    }
    table.levels.resize(asset.meshes.size());
    for (std::size_t m = 0; m < asset.meshes.size(); ++m) {
        const Json& mesh = (*meshes)[m];
        const Json* prims = mesh.is_object() && mesh.contains("primitives") ? &mesh["primitives"]
                                                                            : nullptr;
        const std::size_t n = asset.meshes[m].primitives.size();
        if (prims == nullptr || !prims->is_array() || prims->size() != n) continue;
        std::vector<std::vector<LodLevelRef>> mesh_levels(n);
        bool any = false;
        for (std::size_t p = 0; p < n; ++p) {
            const Json& prim = (*prims)[p];
            if (!prim.is_object() || !prim.contains("extensions")) continue;
            const Json& exts = prim["extensions"];
            if (!exts.is_object() || !exts.contains(k_extension)) continue;
            auto levels = read_levels(exts[std::string(k_extension)], asset,
                                      asset.meshes[m].primitives[p]);
            if (!levels) {
                warn(m, "primitive " + std::to_string(p) + ": " + levels.error());
                any = false;
                break;
            }
            any = any || !levels->empty();
            mesh_levels[p] = std::move(*levels);
        }
        if (any) table.levels[m] = std::move(mesh_levels);
    }
    return table;
}

void attach_lods(const fastgltf::Asset& asset, std::span<const SubmeshLodSource> sources,
                 MeshData& out) {
    std::size_t levels = 0;
    for (const SubmeshLodSource& s : sources) levels = std::max(levels, s.levels.size());
    if (levels == 0 || sources.size() != out.submeshes.size()) return;
    const std::size_t lod0_indices = out.indices.size();
    std::vector<asset::SubMeshLod> lods;
    std::array<float, asset::max_mesh_lods> error{};
    // Per submesh: its coarsest range so far (a submesh with fewer levels
    // repeats it).
    std::vector<asset::SubMeshLod> coarsest(sources.size());
    for (std::size_t s = 0; s < sources.size(); ++s) {
        coarsest[s] = {out.submeshes[s].index_offset, out.submeshes[s].index_count};
    }
    std::vector<float> coarsest_error(sources.size(), 0.0F);
    const auto reject = [&](std::size_t s, const std::string& what) {
        warn(sources[s].mesh, what);
        out.indices.resize(lod0_indices);
    };
    for (std::size_t l = 0; l < levels; ++l) {
        for (std::size_t s = 0; s < sources.size(); ++s) {
            const SubmeshLodSource& src = sources[s];
            if (l < src.levels.size()) {
                const fastgltf::Accessor& acc = asset.accessors[src.levels[l].accessor];
                const std::size_t offset = out.indices.size();
                // k_max_indices (< 2^32) bounds the whole index buffer,
                // levels included, before anything is reserved.
                if (offset > k_max_indices || acc.count > k_max_indices - offset) {
                    return reject(s, "level " + std::to_string(l + 1) + ": index buffer exceeds " +
                                         std::to_string(k_max_indices) + " indices");
                }
                bool in_range = true;
                out.indices.reserve(offset + acc.count);
                fastgltf::iterateAccessor<std::uint32_t>(asset, acc, [&](std::uint32_t i) {
                    in_range = in_range && i < src.vertex_count;
                    out.indices.push_back(src.base_vertex + i);
                });
                if (!in_range || out.indices.size() != offset + acc.count) {
                    return reject(s, "level " + std::to_string(l + 1) +
                                         ": vertex index out of range");
                }
                coarsest[s] = {static_cast<std::uint32_t>(offset),
                               static_cast<std::uint32_t>(acc.count)};
                coarsest_error[s] = std::max(coarsest_error[s], src.levels[l].error);
            }
            lods.push_back(coarsest[s]);
            error[l + 1] = std::max(error[l + 1], coarsest_error[s]);
        }
    }
    // Absolute errors -> relative to the mesh's extent (its largest
    // bounding-box side, the measure meshoptimizer's errors use).
    const glm::vec3 size = out.bounds.max - out.bounds.min;
    const float extent = std::max({size.x, size.y, size.z});
    for (std::size_t l = 1; l <= levels; ++l) {
        error[l] = extent > 0.0F ? std::max(error[l] / extent, error[l - 1]) : 0.0F;
    }
    out.lod_count = static_cast<std::uint32_t>(levels + 1);
    out.lods = std::move(lods);
    out.lod_error = error;
}

} // namespace engine::scene::gltf_detail
