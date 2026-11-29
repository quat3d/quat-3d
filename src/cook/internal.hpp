#pragma once

// Private to the cooker (src/cook/*.cpp).
//
//   texture_encode.cpp  RGBA8 -> mip chain -> KTX2 / Basis Universal
//   mesh_cook.cpp       primitive grouping, meshoptimizer passes
//   mesh_simplify.cpp   triangle reduction shared by --simplify and the LOD
//                       chain: attribute-aware simplification, foliage thinning
//   mesh_lods.cpp       levels of detail 1.. of a primitive (--lods)
//   lod_extension.cpp   QUAT_mesh_lod written into the exported glTF
//   mesh_streams.cpp    attribute quantisation into new buffer views
//   gltf_access.cpp     buffer view bytes
//   gltf_cooker.cpp     parse (runtime parse_gltf), textures, buffer compaction,
//                       export

#include <array>
#include <cstddef>
#include <filesystem>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <fastgltf/types.hpp>

#include "engine/cook/gltf_cooker.hpp"
#include "engine/core/error.hpp"
#include "scene/gltf/gltf_io.hpp"

namespace engine::cook::detail {

[[nodiscard]] inline std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{"quat-cook: " + std::move(what)});
}

// A buffer view the cook creates: `raw` holds count * stride bytes in the
// layout the loader sees after decoding; when compressed, the meshopt codec
// (and filter) are applied at buffer assembly.
struct PendingView {
    std::vector<std::byte>             raw;
    std::size_t                        count  = 0;
    std::size_t                        stride = 0;
    bool                               vertex = true; // byteStride written; else indices
    fastgltf::MeshoptCompressionMode   mode   = fastgltf::MeshoptCompressionMode::Attributes;
    fastgltf::MeshoptCompressionFilter filter = fastgltf::MeshoptCompressionFilter::None;
    // Filter-encoded payload when `filter` is set (raw keeps the decoded form).
    std::vector<std::byte>             filtered;
};

struct GeometryResult {
    std::vector<PendingView> views;
    // Per accessor (asset.accessors, including appended index accessors):
    // the pending view it now reads from.
    std::vector<std::optional<std::size_t>> accessor_view;
    bool          quantized = false; // any attribute needs KHR_mesh_quantization
    std::uint32_t cooked = 0;
    std::uint32_t skipped = 0;
    std::uint64_t bytes_before = 0;
    std::uint64_t bytes_after = 0; // raw (pre-codec) bytes of the new views
    std::uint64_t triangles_before = 0; // of the cooked primitives
    std::uint64_t triangles_after = 0;
    std::array<std::uint64_t, max_lod_levels> lod_triangles{};
    // Levels of detail 1.. of each cooked primitive that has them.
    struct LodLevel {
        std::size_t accessor = 0; // index accessor (asset.accessors)
        float       error = 0.0F; // absolute, in POSITION units
    };
    struct PrimitiveLods {
        std::size_t           mesh = 0;
        std::size_t           primitive = 0;
        std::vector<LodLevel> levels;
    };
    std::vector<PrimitiveLods> lods;
};

// gltf_access.cpp: bytes of a buffer view, range-checked.
[[nodiscard]] std::expected<std::span<const std::byte>, core::Error>
view_bytes(const fastgltf::Asset& asset, std::size_t view);

// mesh_cook.cpp: rewrites the accessors of every cookable triangle primitive
// group in place (they now point at GeometryResult::views).
[[nodiscard]] std::expected<GeometryResult, core::Error>
cook_meshes(fastgltf::Asset& asset, const MeshCookOptions& options);

// mesh_streams.cpp: one de-interleaved vertex attribute after optimisation.
struct Stream {
    std::string        name;       // glTF semantic, e.g. "TEXCOORD_0"
    std::size_t        accessor;   // accessor rewritten to read the new view
    std::size_t        components; // 1..4
    std::vector<float> values;     // vertex_count * components
};

// Writes `stream` as a new pending view and points its accessor at it.
void emit_stream(fastgltf::Asset& asset, const Stream& stream, std::size_t vertex_count,
                 const MeshCookOptions& options, GeometryResult& out);

// Writes `indices` as a new pending view read by accessor `accessor`.
void emit_indices(fastgltf::Asset& asset, std::size_t accessor,
                  std::span<const std::uint32_t> indices, std::size_t vertex_count,
                  const MeshCookOptions& options, GeometryResult& out);

// mesh_simplify.cpp — the reduction both --simplify and the LOD chain use.

// Connected components of one primitive over position-welded vertices.
struct Elements {
    std::vector<std::uint32_t> element_of;    // per vertex: element id, or ~0 (unused)
    std::vector<std::uint32_t> lowest_vertex; // per element: smallest vertex index in it
    std::size_t                count = 0;
};

// Elements of `indices` over the first `vertex_count` vertices of `positions`.
[[nodiscard]] Elements find_elements(std::span<const std::uint32_t> indices,
                                     const Stream& positions, std::size_t vertex_count);

// Aggregate detail (foliage of many small cards / needle clusters), which is
// thinned instead of simplified.
[[nodiscard]] bool is_aggregate(const Elements& elements, std::size_t index_count);

// About `ratio` of `index_count`, a whole number of triangles (at least one).
[[nodiscard]] std::size_t target_index_count(std::size_t index_count, float ratio);

// Stochastic thinning: the elements kept to reach about `target` indices of
// `indices` (one flag per element). Elements are ranked by a fixed hash and
// kept in rank order until their triangles reach the target, so a smaller
// target keeps a subset of a larger one's elements, and each level gets its
// share of whatever elements are present — also after an earlier thinning
// with the same hash (`--simplify` before `--lods`), whose survivors all
// hash low and would all pass an absolute threshold.
[[nodiscard]] std::vector<std::uint8_t> choose_elements(const Elements& elements,
                                                        std::span<const std::uint32_t> indices,
                                                        std::size_t target);
// The triangles of `indices` whose element is kept.
[[nodiscard]] std::vector<std::uint32_t> kept_triangles(std::span<const std::uint32_t> indices,
                                                        const Elements& elements,
                                                        std::span<const std::uint8_t> keep);
// Scale of each kept element about its centre: 1 / sqrt(kept share), capped.
[[nodiscard]] float element_growth(std::size_t index_count, std::size_t kept_index_count);

// Per element: centre (mean of its vertices) and radius about it.
struct ElementShape {
    std::vector<float> centre; // 3 per element
    std::vector<float> radius;
};
[[nodiscard]] ElementShape element_shapes(const Elements& elements, const Stream& positions);

// Attribute-aware edge-collapse simplification of solid geometry over the
// first `vertex_count` vertices, to about `target` indices within
// `max_error` (absolute). With `sloppy_fallback`, a result stalled far above
// the target is replaced by meshopt_simplifySloppy's when that stays within
// the bound. Never returns an empty list for non-empty input (the input is
// kept instead).
struct Simplified {
    std::vector<std::uint32_t> indices;
    float                      error = 0.0F; // absolute
};
[[nodiscard]] Simplified simplify_solid(std::span<const std::uint32_t> indices,
                                        const Stream& positions, const Stream* normals,
                                        const Stream* uvs, std::size_t vertex_count,
                                        std::size_t target, float max_error,
                                        bool sloppy_fallback);

// --simplify: reduces `indices` (one primitive over the vertices of
// `positions`) to about options.simplify_ratio of its triangles; returns the
// new index count (unchanged when simplification is off or would remove
// every triangle). Thinning disconnected foliage grows the kept cards, which
// moves their vertices in `positions` — except vertices flagged in `shared`
// (used by another primitive too). `normals` / `uvs` may be null.
std::size_t simplify_triangles(std::vector<std::uint32_t>& indices, Stream& positions,
                               const Stream* normals, const Stream* uvs,
                               std::span<const std::uint8_t> shared,
                               const MeshCookOptions& options);

// mesh_lods.cpp: levels 1..options.lod_count-1 of each primitive of one
// stream set (`lod0[k]` = primitive k's LOD 0 indices). Thinned foliage
// levels append grown copies of their cards to every stream in `streams`.
struct LodChain {
    std::vector<std::vector<std::uint32_t>> indices; // per level 1..
    std::vector<float>                      error;   // absolute, per level 1..
};
[[nodiscard]] std::vector<LodChain> build_lods(std::span<const std::vector<std::uint32_t>> lod0,
                                               std::vector<Stream>& streams,
                                               const MeshCookOptions& options);

// lod_extension.cpp: adds each primitive's QUAT_mesh_lod extension to the
// glTF / GLB fastgltf exported at `path` (fastgltf writes no unknown
// extensions).
[[nodiscard]] std::expected<void, core::Error>
write_lod_extension(const std::filesystem::path& path, bool binary,
                    std::span<const GeometryResult::PrimitiveLods> lods);

// texture_encode.cpp: an RGBA8 image's mip chain encoded to KTX2. With an
// `alpha_test_cutoff` (glTF MASK base colour) the chain preserves alpha-test
// coverage (engine/asset/alpha_coverage.hpp).
[[nodiscard]] std::expected<std::vector<std::byte>, core::Error>
encode_image_ktx2(std::span<const std::byte> rgba, std::uint32_t width, std::uint32_t height,
                  asset::TextureRole role, asset::TextureColorSpace color_space,
                  const TextureCookOptions& options,
                  std::optional<float> alpha_test_cutoff = std::nullopt);

} // namespace engine::cook::detail
