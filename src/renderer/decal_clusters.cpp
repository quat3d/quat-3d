// Clustered decals for forward-shaded surfaces — see
// include/engine/renderer/decal_clusters.hpp.

#include "engine/renderer/decal_clusters.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace engine::renderer {

namespace {

[[nodiscard]] glm::vec3 box_column(const DecalGpu& d, int c) {
    return {d.box_to_world[0][c], d.box_to_world[1][c], d.box_to_world[2][c]};
}

// The gap between the two boxes' projections on unit axis `l`.
[[nodiscard]] float gap_on(const glm::vec3& l, const glm::vec3& centre_delta,
                           const glm::vec3& half, const glm::vec3 (&edges)[3]) {
    const float aabb_r = glm::dot(half, glm::abs(l));
    const float box_r = 0.5F * (std::abs(glm::dot(edges[0], l)) + std::abs(glm::dot(edges[1], l)) +
                                std::abs(glm::dot(edges[2], l)));
    return std::abs(glm::dot(centre_delta, l)) - aabb_r - box_r;
}

} // namespace

DecalViewBox decal_view_box(const DecalGpu& d, const glm::mat4& view) {
    DecalViewBox b;
    const glm::vec3 centre(d.box_to_world[0].w, d.box_to_world[1].w, d.box_to_world[2].w);
    b.centre = glm::vec3(view * glm::vec4(centre, 1.0F));
    const glm::mat3 linear(view);
    for (int i = 0; i < 3; ++i) b.edges[i] = linear * box_column(d, i);
    return b;
}

float decal_box_separation(const DecalViewBox& box, const ClusterAabb& aabb) {
    const glm::vec3 half = (aabb.max - aabb.min) * 0.5F;
    const glm::vec3 delta = box.centre - (aabb.max + aabb.min) * 0.5F;
    float best = -std::numeric_limits<float>::infinity();
    const auto test = [&](const glm::vec3& axis) {
        const float len2 = glm::dot(axis, axis);
        if (!(len2 > 1e-20F)) return; // parallel edges: the face axes decide
        best = std::max(best, gap_on(axis / std::sqrt(len2), delta, half, box.edges));
    };
    const glm::vec3 world_axes[3] = {{1.0F, 0.0F, 0.0F}, {0.0F, 1.0F, 0.0F}, {0.0F, 0.0F, 1.0F}};
    for (const glm::vec3& a : world_axes) test(a);
    test(glm::cross(box.edges[1], box.edges[2]));
    test(glm::cross(box.edges[2], box.edges[0]));
    test(glm::cross(box.edges[0], box.edges[1]));
    for (const glm::vec3& e : box.edges) {
        // Relative to the edge's length: a cross product shorter than this
        // is a near-parallel pair whose direction is rounding noise.
        const float min_len2 = 1e-10F * glm::dot(e, e);
        for (const glm::vec3& a : world_axes) {
            const glm::vec3 c = glm::cross(e, a);
            if (glm::dot(c, c) > min_len2) test(c);
        }
    }
    return best;
}

std::vector<std::vector<std::uint32_t>>
assign_decals_to_clusters(const ClusterParams& params, std::span<const DecalGpu> decals,
                          std::span<const DecalBoundsGpu> bounds) {
    std::vector<DecalViewBox> boxes;
    std::vector<std::uint32_t> live;
    for (std::uint32_t i = 0; i < decals.size(); ++i) {
        if (i >= bounds.size() || decal_bounds_empty(bounds[i]) || !(bounds[i].depth.z > 0.0F)) {
            continue;
        }
        boxes.push_back(decal_view_box(decals[i], params.view));
        live.push_back(i);
    }
    std::vector<std::vector<std::uint32_t>> out(cluster_count);
    for (std::uint32_t z = 0; z < cluster_grid_z; ++z) {
        for (std::uint32_t y = 0; y < cluster_grid_y; ++y) {
            for (std::uint32_t x = 0; x < cluster_grid_x; ++x) {
                const glm::uvec3 c(x, y, z);
                const ClusterAabb aabb = cluster_aabb(params, c);
                std::vector<std::uint32_t>& list = out[cluster_index(c)];
                for (std::size_t k = 0; k < live.size(); ++k) {
                    if (decal_box_overlaps(boxes[k], aabb)) list.push_back(live[k]);
                }
            }
        }
    }
    return out;
}

PackedClusterDecals pack_cluster_decal_lists(std::span<const std::vector<std::uint32_t>> lists,
                                             std::uint32_t capacity) {
    PackedClusterDecals out;
    out.grid.reserve(lists.size() * 2);
    std::uint32_t offset = 0;
    for (const std::vector<std::uint32_t>& list : lists) {
        const auto count = static_cast<std::uint32_t>(list.size());
        const std::uint32_t stored = offset >= capacity ? 0U : std::min(count, capacity - offset);
        out.grid.push_back(offset);
        out.grid.push_back(stored);
        out.indices.insert(out.indices.end(), list.begin(), list.begin() + stored);
        offset += count;
    }
    out.requested = offset;
    return out;
}

namespace {

// The normal the decal is applied against: a two-sided surface turns the
// face that looks at the projector toward it.
[[nodiscard]] bool flipped_toward(const DecalGpu& d, const glm::vec3& n, bool two_sided) {
    return two_sided && glm::dot(n, decal_axis_n(d)) < 0.0F;
}

} // namespace

float forward_decal_opacity(const DecalGpu& d, float distance_fade, const glm::vec3& p,
                            const glm::vec3& normal, bool two_sided) {
    const glm::vec3 q = decal_local(d, p);
    if (!decal_inside(q)) return 0.0F;
    const glm::vec3 n = flipped_toward(d, normal, two_sided) ? -normal : normal;
    return d.color.a * distance_fade * decal_angle_fade(d, n) * decal_edge_fade(d, q.y);
}

DecalUvGradients forward_decal_uv_gradients(const DecalGpu& d, const glm::vec3& dpdx,
                                            const glm::vec3& dpdy, float max_footprint) {
    const auto duv = [&](const glm::vec3& dp) {
        glm::vec2 g(glm::dot(glm::vec3(d.world_to_box[0]), dp),
                    glm::dot(glm::vec3(d.world_to_box[2]), dp));
        const float len = glm::length(g);
        if (!(len <= max_footprint)) g *= max_footprint / (std::isfinite(len) ? len : 1.0F);
        return std::isfinite(g.x) && std::isfinite(g.y) ? g : glm::vec2(max_footprint, 0.0F);
    };
    return {duv(dpdx), duv(dpdy)};
}

bool apply_forward_decal(ForwardDecalSurface& s, const DecalGpu& d, float opacity,
                         const ForwardDecalSamples& samples, bool two_sided) {
    const float a = opacity * samples.albedo.a;
    if (!(a > 0.0F)) return false;
    const std::uint32_t channels = d.textures.w;
    bool changed = false;
    if ((channels & decal_channel_albedo) != 0U) {
        const glm::vec3 colour = glm::vec3(d.color) * glm::vec3(samples.albedo);
        const float coverage = a + s.alpha * (1.0F - a);
        if (coverage > 0.0F) {
            s.albedo = (colour * a + s.albedo * (s.alpha * (1.0F - a))) / coverage;
        }
        s.alpha = coverage;
        s.transmission *= 1.0F - a;
        changed = true;
    }
    if ((channels & decal_channel_emissive) != 0U) {
        s.emission += glm::vec3(d.emissive) * glm::vec3(samples.albedo) * a;
        changed = true;
    }
    if ((channels & decal_channel_roughness) != 0U) {
        s.roughness = glm::mix(s.roughness, d.surface.x * samples.orm.g, a);
        changed = true;
    }
    if ((channels & decal_channel_metallic) != 0U) {
        s.metallic = glm::mix(s.metallic, d.surface.y * samples.orm.b, a);
        changed = true;
    }
    if ((channels & decal_channel_normal) != 0U && d.textures.y != decal_no_texture) {
        const bool flip = flipped_toward(d, s.normal, two_sided);
        const glm::vec3 n = flip ? -s.normal : s.normal;
        const glm::vec3 decal_n = decal_reorient_normal(d, n, samples.normal_ts);
        const glm::vec3 blended = glm::mix(n, decal_n, a);
        const float len2 = glm::dot(blended, blended);
        const glm::vec3 out = len2 > 1e-12F ? blended / std::sqrt(len2) : decal_n;
        s.normal = flip ? -out : out;
        changed = true;
    }
    return changed;
}

} // namespace engine::renderer
