// Cook-time triangle reduction, shared by quat-cook --simplify (one primitive
// reduced in place before the usual optimisation passes) and the level-of-
// detail chain (--lods, mesh_lods.cpp).
//
// Solid primitives (rocks, logs, trunks) go through meshoptimizer's
// attribute-aware simplifier (Kapoulkine, meshoptimizer, "Simplification"):
// quadric-error edge collapse (Garland & Heckbert, "Surface Simplification
// Using Quadric Error Metrics", SIGGRAPH 1997) with normals and the first UV
// set in the metric, within the error bound. If the bound stops it above the
// target, its result is kept: a LOD misses its triangle budget rather than
// change shape.
//
// Aggregate detail — foliage made of many small disconnected cards or needle
// clusters — must not go through edge collapse: clusters smaller than the
// error bound vanish whole, which reaches the triangle target by emptying
// the canopy (issue #99). Such a primitive is thinned instead, after Cook,
// Halstead, Planck & Ryu, "Stochastic Simplification of Aggregate Detail"
// (SIGGRAPH 2007): a deterministic pseudo-random subset of the elements
// (connected components) is kept, and each survivor is scaled about its
// centre by 1/sqrt(kept share), so the aggregate keeps its total area and
// with it its coverage from afar. The paper also adjusts the survivors'
// contrast / colour to keep the variance of the whole and prunes by
// distance at run time; these cook-time levels are its static form (the
// colour adjustment is not done here).
//
// Elements are found by position-welded connectivity, so a card whose
// vertices are split at UV seams or hard normals is still one element.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <span>
#include <vector>

#include <meshoptimizer.h>

#include "cook/internal.hpp"

namespace engine::cook::detail {

namespace {

// Weights of the attribute error relative to position error (meshoptimizer
// recommends values well below 1 for unit vectors / [0, 1] UVs).
constexpr float k_normal_weight = 0.5F;
constexpr float k_uv_weight = 0.5F;
// Aggregate detail: at least this many elements, averaging fewer triangles
// than k_element_triangles each. A rock set of a few disconnected boulders is
// solid; a canopy of thousands of needle clusters is aggregate.
constexpr std::size_t k_min_elements = 64;
constexpr double k_element_triangles = 24.0;
// A kept element never grows by more than this (very low ratios would
// otherwise turn needles into planks).
constexpr float k_max_element_growth = 8.0F;
// Edge collapse "stalls" when it ends above this multiple of its target.
constexpr std::size_t k_stall_factor = 2;

[[nodiscard]] std::uint32_t find_root(std::vector<std::uint32_t>& parent, std::uint32_t v) {
    std::uint32_t r = v;
    while (parent[r] != r) r = parent[r];
    while (parent[v] != r) {
        const std::uint32_t next = parent[v];
        parent[v] = r;
        v = next;
    }
    return r;
}

// A stable value in [0, 1) per element: a hash of its lowest vertex index,
// so the choice does not depend on triangle order.
[[nodiscard]] float element_hash(std::uint32_t lowest_vertex) {
    std::uint64_t x = lowest_vertex + 0x9E3779B97F4A7C15ULL;
    x = (x ^ (x >> 30U)) * 0xBF58476D1CE4E5B9ULL;
    x = (x ^ (x >> 27U)) * 0x94D049BB133111EBULL;
    x ^= x >> 31U;
    return static_cast<float>(x >> 40U) * (1.0F / 16777216.0F);
}

// Interleaved attribute metric for the simplifier: normal xyz, then uv.
struct AttributeMetric {
    std::vector<float> values;
    std::vector<float> weights;
    std::size_t        stride = 0;
};

[[nodiscard]] AttributeMetric attribute_metric(const Stream* normals, const Stream* uvs,
                                               std::size_t vertex_count) {
    AttributeMetric m;
    const bool use_n = normals != nullptr && normals->components == 3;
    const bool use_uv = uvs != nullptr && uvs->components == 2;
    if (use_n) {
        m.stride += 3;
        m.weights.insert(m.weights.end(), 3, k_normal_weight);
    }
    if (use_uv) {
        m.stride += 2;
        m.weights.insert(m.weights.end(), 2, k_uv_weight);
    }
    if (m.stride == 0) return m;
    m.values.resize(vertex_count * m.stride);
    for (std::size_t v = 0; v < vertex_count; ++v) {
        float* dst = &m.values[v * m.stride];
        if (use_n) {
            std::copy_n(&normals->values[v * 3], 3, dst);
            dst += 3;
        }
        if (use_uv) std::copy_n(&uvs->values[v * 2], 2, dst);
    }
    return m;
}

} // namespace

std::size_t target_index_count(std::size_t index_count, float ratio) {
    const auto target = static_cast<std::size_t>(static_cast<double>(index_count) * ratio);
    return std::max<std::size_t>(3, target / 3 * 3);
}

Elements find_elements(std::span<const std::uint32_t> indices, const Stream& positions,
                       std::size_t vertex_count) {
    std::vector<std::uint32_t> weld(vertex_count);
    meshopt_generatePositionRemap(weld.data(), positions.values.data(), vertex_count,
                                  sizeof(float) * 3);
    std::vector<std::uint32_t> parent(vertex_count);
    std::iota(parent.begin(), parent.end(), 0U);
    for (std::size_t t = 0; t + 2 < indices.size(); t += 3) {
        const std::uint32_t a = find_root(parent, weld[indices[t]]);
        for (std::size_t k = 1; k < 3; ++k) {
            const std::uint32_t b = find_root(parent, weld[indices[t + k]]);
            if (a != b) parent[b] = a;
        }
    }
    Elements e;
    e.element_of.assign(vertex_count, ~0U);
    std::vector<std::uint32_t> id_of_root(vertex_count, ~0U);
    std::vector<std::uint8_t> used(vertex_count, 0);
    for (const std::uint32_t v : indices) used[v] = 1;
    for (std::uint32_t v = 0; v < vertex_count; ++v) { // ascending: lowest vertex first
        if (used[v] == 0) continue;
        const std::uint32_t root = find_root(parent, weld[v]);
        if (id_of_root[root] == ~0U) {
            id_of_root[root] = static_cast<std::uint32_t>(e.count++);
            e.lowest_vertex.push_back(v);
        }
        e.element_of[v] = id_of_root[root];
    }
    return e;
}

bool is_aggregate(const Elements& e, std::size_t index_count) {
    return e.count >= k_min_elements &&
           static_cast<double>(index_count / 3) / static_cast<double>(e.count) <
               k_element_triangles;
}

std::vector<std::uint8_t> choose_elements(const Elements& e,
                                          std::span<const std::uint32_t> indices,
                                          std::size_t target) {
    std::vector<std::uint8_t> keep(e.count, 0);
    if (e.count == 0) return keep;
    std::vector<std::size_t> triangles(e.count, 0);
    for (std::size_t t = 0; t + 2 < indices.size(); t += 3) ++triangles[e.element_of[indices[t]]];
    std::vector<std::uint32_t> order(e.count);
    std::iota(order.begin(), order.end(), 0U);
    std::vector<float> hash(e.count);
    for (std::size_t i = 0; i < e.count; ++i) hash[i] = element_hash(e.lowest_vertex[i]);
    std::sort(order.begin(), order.end(), [&hash](std::uint32_t a, std::uint32_t b) {
        return hash[a] != hash[b] ? hash[a] < hash[b] : a < b;
    });
    // At least one element survives (the draw never goes empty).
    std::size_t kept = 0;
    for (const std::uint32_t i : order) {
        if (kept > 0 && kept * 3 >= target) break;
        keep[i] = 1;
        kept += triangles[i];
    }
    return keep;
}

std::vector<std::uint32_t> kept_triangles(std::span<const std::uint32_t> indices,
                                          const Elements& e, std::span<const std::uint8_t> keep) {
    std::vector<std::uint32_t> out;
    for (std::size_t t = 0; t + 2 < indices.size(); t += 3) {
        if (keep[e.element_of[indices[t]]] != 0) {
            out.insert(out.end(), indices.begin() + static_cast<std::ptrdiff_t>(t),
                       indices.begin() + static_cast<std::ptrdiff_t>(t + 3));
        }
    }
    return out;
}

float element_growth(std::size_t index_count, std::size_t kept_index_count) {
    if (kept_index_count == 0) return 1.0F;
    return std::min(k_max_element_growth, std::sqrt(static_cast<float>(index_count) /
                                                    static_cast<float>(kept_index_count)));
}

ElementShape element_shapes(const Elements& e, const Stream& positions) {
    ElementShape s;
    s.centre.assign(e.count * 3, 0.0F);
    s.radius.assign(e.count, 0.0F);
    std::vector<double> sum(e.count * 3, 0.0);
    std::vector<std::uint32_t> n(e.count, 0);
    const float* p = positions.values.data();
    for (std::size_t v = 0; v < e.element_of.size(); ++v) {
        const std::uint32_t id = e.element_of[v];
        if (id == ~0U) continue;
        for (std::size_t k = 0; k < 3; ++k) sum[id * 3 + k] += p[v * 3 + k];
        ++n[id];
    }
    for (std::size_t id = 0; id < e.count; ++id) {
        for (std::size_t k = 0; k < 3; ++k) {
            s.centre[id * 3 + k] = n[id] > 0 ? static_cast<float>(sum[id * 3 + k] / n[id]) : 0.0F;
        }
    }
    for (std::size_t v = 0; v < e.element_of.size(); ++v) {
        const std::uint32_t id = e.element_of[v];
        if (id == ~0U) continue;
        float d2 = 0.0F;
        for (std::size_t k = 0; k < 3; ++k) {
            const float d = p[v * 3 + k] - s.centre[id * 3 + k];
            d2 += d * d;
        }
        s.radius[id] = std::max(s.radius[id], std::sqrt(d2));
    }
    return s;
}

Simplified simplify_solid(std::span<const std::uint32_t> indices, const Stream& positions,
                          const Stream* normals, const Stream* uvs, std::size_t vertex_count,
                          std::size_t target, float max_error, bool sloppy_fallback) {
    Simplified r;
    r.indices.assign(indices.begin(), indices.end());
    if (indices.size() <= target || indices.empty()) return r;
    const unsigned options = meshopt_SimplifySparse | meshopt_SimplifyErrorAbsolute;
    const AttributeMetric metric = attribute_metric(normals, uvs, vertex_count);

    std::vector<std::uint32_t> out(indices.size());
    float error = 0.0F;
    std::size_t count = 0;
    if (metric.stride > 0) {
        count = meshopt_simplifyWithAttributes(
            out.data(), indices.data(), indices.size(), positions.values.data(), vertex_count,
            sizeof(float) * 3, metric.values.data(), metric.stride * sizeof(float),
            metric.weights.data(), metric.stride, nullptr, target, max_error, options, &error);
    } else {
        count = meshopt_simplify(out.data(), indices.data(), indices.size(),
                                 positions.values.data(), vertex_count, sizeof(float) * 3, target,
                                 max_error, options, &error);
    }
    if (count == 0) return r; // never erase a primitive outright
    out.resize(count);

    // Topology (UV seams, borders, thin parts) can stop edge collapse far
    // above the target. Vertex clustering ignores topology; it is used only
    // when it also stays within the bound, so the shape never changes beyond
    // it. Its error is relative to the extent of all `vertex_count` vertices.
    if (sloppy_fallback && count > target * k_stall_factor) {
        const float scale =
            meshopt_simplifyScale(positions.values.data(), vertex_count, sizeof(float) * 3);
        if (scale > 0.0F) {
            std::vector<std::uint32_t> sloppy(indices.size());
            float sloppy_error = 0.0F;
            const std::size_t n = meshopt_simplifySloppy(
                sloppy.data(), indices.data(), indices.size(), positions.values.data(),
                vertex_count, sizeof(float) * 3, nullptr, target, max_error / scale,
                &sloppy_error);
            sloppy_error *= scale;
            if (n > 0 && n < count && sloppy_error <= max_error) {
                sloppy.resize(n);
                out = std::move(sloppy);
                error = sloppy_error;
            }
        }
    }
    r.indices = std::move(out);
    r.error = error;
    return r;
}

std::size_t simplify_triangles(std::vector<std::uint32_t>& indices, Stream& positions,
                               const Stream* normals, const Stream* uvs,
                               std::span<const std::uint8_t> shared, const MeshCookOptions& o) {
    const std::size_t vertex_count = positions.values.size() / 3;
    if (!(o.simplify_ratio > 0.0F && o.simplify_ratio < 1.0F) || indices.size() < 6) {
        return indices.size();
    }
    const std::size_t target = target_index_count(indices.size(), o.simplify_ratio);

    const Elements elements = find_elements(indices, positions, vertex_count);
    if (is_aggregate(elements, indices.size())) {
        // Thinned in place: kept elements grow about their centre, except
        // those with a vertex another primitive also uses.
        const std::vector<std::uint8_t> keep = choose_elements(elements, indices, target);
        std::vector<std::uint32_t> out = kept_triangles(indices, elements, keep);
        const float growth = element_growth(indices.size(), out.size());
        const ElementShape shape = element_shapes(elements, positions);
        std::vector<std::uint8_t> fixed(elements.count, 0);
        for (std::size_t v = 0; v < vertex_count && v < shared.size(); ++v) {
            const std::uint32_t id = elements.element_of[v];
            if (id != ~0U && shared[v] != 0) fixed[id] = 1;
        }
        float* p = positions.values.data();
        for (std::size_t v = 0; v < vertex_count; ++v) {
            const std::uint32_t id = elements.element_of[v];
            if (id == ~0U || keep[id] == 0 || fixed[id] != 0) continue;
            for (std::size_t k = 0; k < 3; ++k) {
                const float c = shape.centre[id * 3 + k];
                p[v * 3 + k] = c + (p[v * 3 + k] - c) * growth;
            }
        }
        indices = std::move(out);
        return indices.size();
    }

    // The error bound is relative to the whole vertex set's extent (every
    // primitive sharing these streams), so each primitive of a model is
    // simplified to the same absolute tolerance.
    const float scale =
        meshopt_simplifyScale(positions.values.data(), vertex_count, sizeof(float) * 3);
    Simplified s = simplify_solid(indices, positions, normals, uvs, vertex_count, target,
                                  o.simplify_error * scale, false);
    indices = std::move(s.indices);
    return indices.size();
}

} // namespace engine::cook::detail
