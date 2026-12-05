#include "engine/renderer/gi_lit_boxes.hpp"

#include <algorithm>
#include <numeric>

#include "engine/renderer/precipitation_pass.hpp"

namespace engine::renderer {

float lit_box_distance(const GiLitBox& box, const glm::vec3& point) {
    const glm::vec3 gap = glm::max(glm::max(box.min - point, point - box.max), glm::vec3(0.0F));
    return glm::length(gap);
}

std::vector<GiLitBox> nearest_lit_boxes(std::span<const GiLitBox> candidates, const glm::vec3& point,
                                        std::size_t cap, bool* truncated) {
    if (truncated != nullptr) *truncated = candidates.size() > cap;
    if (candidates.size() <= cap) return {candidates.begin(), candidates.end()};
    std::vector<std::size_t> order(candidates.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::vector<float> distance(candidates.size());
    for (std::size_t i = 0; i < candidates.size(); ++i) {
        distance[i] = lit_box_distance(candidates[i], point);
    }
    // The cap nearest, the input order breaking ties (a stable sort).
    std::stable_sort(order.begin(), order.end(),
                     [&](std::size_t a, std::size_t b) { return distance[a] < distance[b]; });
    order.resize(cap);
    std::sort(order.begin(), order.end());
    std::vector<GiLitBox> out;
    out.reserve(cap);
    for (const std::size_t i : order) out.push_back(candidates[i]);
    return out;
}

GiLitBox ocean_lit_box(float sea_level, float wave_extent_m, const glm::vec3& volume_min,
                       const glm::vec3& volume_max) {
    const float extent = std::max(wave_extent_m, 0.0F);
    return {{volume_min.x, sea_level - extent, volume_min.z},
            {volume_max.x, sea_level + extent, volume_max.z}};
}

std::vector<GiLitBox> precipitation_lit_boxes(const PrecipitationFrame& frame) {
    std::vector<GiLitBox> out;
    if (!(frame.intensity > 0.0F)) return out;
    for (std::uint32_t layer = 0; layer < 2; ++layer) {
        const auto p = precipitation_step_params(frame, layer);
        out.push_back({p.centre - p.half_extents, p.centre + p.half_extents});
    }
    return out;
}

} // namespace engine::renderer
