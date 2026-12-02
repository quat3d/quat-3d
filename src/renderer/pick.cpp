// GPU entity picking: the crop projection and the readback decode — see
// engine/renderer/pick.hpp.

#include "engine/renderer/pick.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_set>

namespace engine::renderer {

PickRegion pick_pixel(float u, float v, std::uint32_t view_width, std::uint32_t view_height) {
    const auto pixel = [](float t, std::uint32_t size) {
        const float p = std::floor(std::clamp(t, 0.0F, 1.0F) * static_cast<float>(size));
        return std::min(static_cast<std::uint32_t>(std::max(p, 0.0F)), std::max(size, 1U) - 1U);
    };
    return PickRegion{pixel(u, view_width), pixel(v, view_height), 1, 1};
}

glm::mat4 pick_view_proj(const glm::mat4& view_proj, std::uint32_t view_width,
                         std::uint32_t view_height, const PickRegion& region) {
    const float w = static_cast<float>(std::max(view_width, 1U));
    const float h = static_cast<float>(std::max(view_height, 1U));
    // The region's NDC rectangle in the view (Vulkan: y = -1 at the top row).
    const float x0 = -1.0F + 2.0F * static_cast<float>(region.x) / w;
    const float x1 = -1.0F + 2.0F * static_cast<float>(region.x + region.width) / w;
    const float y0 = -1.0F + 2.0F * static_cast<float>(region.y) / h;
    const float y1 = -1.0F + 2.0F * static_cast<float>(region.y + region.height) / h;
    const float sx = 2.0F / (x1 - x0);
    const float sy = 2.0F / (y1 - y0);
    const float cx = 0.5F * (x0 + x1);
    const float cy = 0.5F * (y0 + y1);
    // Clip space: x' = sx * (x - cx * w), y' likewise; z and w unchanged.
    glm::mat4 crop(1.0F);
    crop[0][0] = sx;
    crop[1][1] = sy;
    crop[3][0] = -sx * cx;
    crop[3][1] = -sy * cy;
    return crop * view_proj;
}

std::optional<PickHit> decode_pick_texel(const PickTexel& texel, std::uint32_t tx,
                                         std::uint32_t ty, std::uint32_t width,
                                         std::uint32_t height, const glm::mat4& pick_vp,
                                         const glm::vec3& eye) {
    if (texel.id == pick_id_none || !(texel.depth < 1.0F) || width == 0 || height == 0) {
        return std::nullopt;
    }
    const glm::vec2 ndc{-1.0F + 2.0F * (static_cast<float>(tx) + 0.5F) / static_cast<float>(width),
                        -1.0F + 2.0F * (static_cast<float>(ty) + 0.5F) / static_cast<float>(height)};
    const glm::vec4 world = glm::inverse(pick_vp) * glm::vec4(ndc, texel.depth, 1.0F);
    if (!(std::abs(world.w) > 0.0F)) return std::nullopt;
    PickHit hit;
    hit.id = texel.id;
    hit.point = glm::vec3(world) / world.w;
    const glm::vec3 n(texel.normal);
    const float len = glm::length(n);
    hit.normal = std::isfinite(len) && len > 1e-6F ? n / len : glm::vec3(0.0F, 1.0F, 0.0F);
    hit.distance = glm::length(hit.point - eye);
    return hit;
}

std::vector<std::uint32_t> distinct_pick_ids(std::span<const std::uint32_t> ids,
                                             std::size_t max_count, bool& truncated) {
    std::vector<std::uint32_t> out;
    std::unordered_set<std::uint32_t> seen;
    truncated = false;
    for (const std::uint32_t id : ids) {
        if (id == pick_id_none || !seen.insert(id).second) continue;
        if (out.size() == max_count) {
            truncated = true;
            break;
        }
        out.push_back(id);
    }
    return out;
}

} // namespace engine::renderer
