// glTF morph targets (glTF 2.0 3.7.2.2, #302): a primitive's target deltas,
// kept sparse and grouped by vertex for the morph compute pass.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <fastgltf/tools.hpp>
#include <glm/glm.hpp>

#include "scene/gltf/internal.hpp"

namespace engine::scene::gltf_detail {

namespace {

[[nodiscard]] bool finite(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

// Reads one target attribute's deltas (validate_asset: VEC3, POSITION's
// count) into `out`; fastgltf applies normalization, sparse overrides and
// zero-fills an accessor without a buffer view. False on a non-finite delta.
[[nodiscard]] bool read_deltas(const fastgltf::Asset& asset, const fastgltf::Primitive& prim,
                               std::size_t target, std::string_view name,
                               std::vector<glm::vec3>& out) {
    std::fill(out.begin(), out.end(), glm::vec3(0.0F));
    const auto* attr = prim.findTargetAttribute(target, name);
    if (attr == prim.targets[target].cend()) return true;
    bool ok = true;
    fastgltf::iterateAccessorWithIndex<fastgltf::math::fvec3>(
        asset, asset.accessors[attr->accessorIndex], [&](fastgltf::math::fvec3 v, std::size_t i) {
            if (i >= out.size()) return;
            out[i] = to_glm(v);
            ok = ok && finite(out[i]);
        });
    return ok;
}

} // namespace

std::expected<void, core::Error> extract_morph_targets(const fastgltf::Asset& asset,
                                                       const fastgltf::Primitive& prim,
                                                       MeshData& out) {
    const std::size_t targets = prim.targets.size();
    const std::size_t vertices = out.vertices.size();
    if (targets == 0 || vertices == 0) return {};

    // Each target's non-zero deltas, target by target, then grouped by
    // vertex (a counting sort, stable: a vertex's deltas stay in target
    // order).
    std::vector<std::pair<std::uint32_t, asset::MorphDelta>> moved;
    std::vector<glm::vec3> pos(vertices);
    std::vector<glm::vec3> nrm(vertices);
    std::vector<glm::vec3> tan(vertices);
    out.morph_target_bounds.assign(targets, asset::Aabb{});
    for (std::size_t t = 0; t < targets; ++t) {
        if (!read_deltas(asset, prim, t, "POSITION", pos) ||
            !read_deltas(asset, prim, t, "NORMAL", nrm) ||
            !read_deltas(asset, prim, t, "TANGENT", tan)) {
            return fail("glTF: morph target " + std::to_string(t) + " has a non-finite delta");
        }
        asset::Aabb& box = out.morph_target_bounds[t]; // holds 0: unmoved vertices
        for (std::size_t v = 0; v < vertices; ++v) {
            box.min = glm::min(box.min, pos[v]);
            box.max = glm::max(box.max, pos[v]);
            if (pos[v] == glm::vec3(0.0F) && nrm[v] == glm::vec3(0.0F) &&
                tan[v] == glm::vec3(0.0F)) {
                continue;
            }
            moved.emplace_back(static_cast<std::uint32_t>(v),
                               asset::MorphDelta{static_cast<std::uint32_t>(t), pos[v], nrm[v], tan[v]});
        }
    }

    out.morph_target_count = static_cast<std::uint32_t>(targets);
    out.morph_offsets.assign(vertices + 1, 0U);
    for (const auto& m : moved) ++out.morph_offsets[m.first + 1];
    for (std::size_t v = 0; v < vertices; ++v) out.morph_offsets[v + 1] += out.morph_offsets[v];
    out.morph_deltas.resize(moved.size());
    std::vector<std::uint32_t> next(out.morph_offsets.begin(), out.morph_offsets.end() - 1);
    for (const auto& m : moved) out.morph_deltas[next[m.first]++] = m.second;
    return {};
}

} // namespace engine::scene::gltf_detail
