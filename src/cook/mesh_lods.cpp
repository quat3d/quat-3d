// Levels of detail 1.. of a cooked primitive (quat-cook --lods, ROADMAP
// R17.1), on the reduction of mesh_simplify.cpp.
//
// Every level is made from LOD 0, not from the previous level, so a solid
// level's error is measured against the full mesh rather than accumulated
// along the chain (meshoptimizer's simplifier, Garland & Heckbert 1997
// quadrics). Aggregate foliage is thinned (Cook et al. 2007): each level keeps
// the elements whose fixed hash falls below its share, so a coarser level's
// cards are a subset of the finer one's and crossfades between levels stay
// coherent. The survivors grow about their centre by 1/sqrt(kept share);
// LOD 0 must stay as it is, so the grown cards are copies appended to the
// vertex streams, which the level's indices point at.
//
// A thinned level has no surface-distance bound; its error is the radius of
// its grown cards (mean element radius x growth): beyond the distance where
// that is sub-pixel the thinned aggregate covers the same area as the full
// one, which is the regime the paper's pruning targets.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

#include <meshoptimizer.h>

#include "cook/internal.hpp"

namespace engine::cook::detail {

namespace {

[[nodiscard]] const Stream* find_stream(const std::vector<Stream>& streams,
                                        std::string_view name) {
    const auto it = std::find_if(streams.begin(), streams.end(),
                                 [&](const Stream& s) { return s.name == name; });
    return it == streams.end() ? nullptr : &*it;
}

// Appends a copy of vertex `v` to every stream; returns its index.
[[nodiscard]] std::uint32_t append_vertex(std::vector<Stream>& streams, std::size_t v) {
    std::size_t index = 0;
    for (Stream& s : streams) {
        index = s.values.size() / s.components;
        float copy[4] = {};
        std::copy_n(s.values.begin() + static_cast<std::ptrdiff_t>(v * s.components),
                    s.components, copy);
        s.values.insert(s.values.end(), copy, copy + s.components);
    }
    return static_cast<std::uint32_t>(index);
}

// Thinned foliage levels of one primitive.
[[nodiscard]] LodChain thin_levels(std::span<const std::uint32_t> lod0, const Elements& elements,
                                   std::vector<Stream>& streams, std::size_t positions,
                                   std::size_t base_vertices, const MeshCookOptions& o) {
    LodChain chain;
    const ElementShape shape = element_shapes(elements, streams[positions]);
    double radius_sum = 0.0;
    for (const float r : shape.radius) radius_sum += r;
    const float mean_radius =
        elements.count > 0 ? static_cast<float>(radius_sum / static_cast<double>(elements.count))
                           : 0.0F;
    for (std::size_t l = 1; l < o.lod_count; ++l) {
        const std::size_t target = target_index_count(lod0.size(), o.lod_ratio[l]);
        const std::vector<std::uint8_t> keep = choose_elements(elements, lod0.size(), target);
        std::vector<std::uint32_t> level = kept_triangles(lod0, elements, keep);
        const float growth = element_growth(lod0.size(), level.size());
        if (growth > 1.0F) {
            std::vector<std::uint32_t> copy_of(base_vertices, ~0U);
            for (std::uint32_t& v : level) {
                if (copy_of[v] == ~0U) {
                    copy_of[v] = append_vertex(streams, v);
                    const std::uint32_t id = elements.element_of[v];
                    float* p = &streams[positions].values[std::size_t{copy_of[v]} * 3];
                    for (std::size_t k = 0; k < 3; ++k) {
                        const float c = shape.centre[std::size_t{id} * 3 + k];
                        p[k] = c + (p[k] - c) * growth;
                    }
                }
                v = copy_of[v];
            }
        }
        const float error = std::max(mean_radius * growth,
                                     chain.error.empty() ? 0.0F : chain.error.back());
        chain.indices.push_back(std::move(level));
        chain.error.push_back(error);
    }
    return chain;
}

// Edge-collapsed solid levels of one primitive, each from LOD 0 within its
// level's bound; a level that would not be smaller than the previous one
// repeats it.
[[nodiscard]] LodChain solid_levels(std::span<const std::uint32_t> lod0,
                                    const std::vector<Stream>& streams, std::size_t positions,
                                    std::size_t base_vertices, float scale,
                                    const MeshCookOptions& o) {
    LodChain chain;
    const Stream* normals = find_stream(streams, "NORMAL");
    const Stream* uvs = find_stream(streams, "TEXCOORD_0");
    for (std::size_t l = 1; l < o.lod_count; ++l) {
        const std::size_t target = target_index_count(lod0.size(), o.lod_ratio[l]);
        Simplified s = simplify_solid(lod0, streams[positions], normals, uvs, base_vertices,
                                      target, o.lod_error[l] * scale, true);
        const std::size_t previous = chain.indices.empty() ? lod0.size()
                                                           : chain.indices.back().size();
        if (s.indices.size() >= previous && !chain.indices.empty()) {
            chain.indices.push_back(chain.indices.back());
            chain.error.push_back(chain.error.back());
            continue;
        }
        const float error = std::max(s.error, chain.error.empty() ? 0.0F : chain.error.back());
        chain.indices.push_back(std::move(s.indices));
        chain.error.push_back(error);
    }
    return chain;
}

} // namespace

std::vector<LodChain> build_lods(std::span<const std::vector<std::uint32_t>> lod0,
                                 std::vector<Stream>& streams, const MeshCookOptions& o) {
    std::vector<LodChain> out(lod0.size());
    if (o.lod_count < 2) return out;
    const auto pos_it = std::find_if(streams.begin(), streams.end(),
                                     [](const Stream& s) { return s.name == "POSITION"; });
    if (pos_it == streams.end()) return out;
    const auto positions = static_cast<std::size_t>(pos_it - streams.begin());
    // Every level is measured against LOD 0's vertex set (the copies thinned
    // levels append are never simplified).
    const std::size_t base_vertices = streams[positions].values.size() / 3;
    const float scale = meshopt_simplifyScale(streams[positions].values.data(), base_vertices,
                                              sizeof(float) * 3);
    for (std::size_t k = 0; k < lod0.size(); ++k) {
        const std::vector<std::uint32_t>& idx = lod0[k];
        if (idx.size() < 6) continue; // nothing to reduce: no levels (LOD 0 serves them all)
        const Elements elements = find_elements(idx, streams[positions], base_vertices);
        out[k] = is_aggregate(elements, idx.size())
                     ? thin_levels(idx, elements, streams, positions, base_vertices, o)
                     : solid_levels(idx, streams, positions, base_vertices, scale, o);
    }
    return out;
}

} // namespace engine::cook::detail
