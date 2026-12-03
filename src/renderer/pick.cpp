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
    // Everything below runs in double: far from the origin (a kilometres-wide
    // world) float unprojection is off by decimetres.
    const glm::dmat4 vp(pick_vp);
    const glm::dmat4 inv = glm::inverse(vp);
    const glm::dvec2 ndc{-1.0 + 2.0 * (static_cast<double>(tx) + 0.5) / static_cast<double>(width),
                         -1.0 + 2.0 * (static_cast<double>(ty) + 0.5) / static_cast<double>(height)};
    const auto unproject = [&](double z) -> std::optional<glm::dvec3> {
        const glm::dvec4 h = inv * glm::dvec4(ndc, z, 1.0);
        if (!(std::abs(h.w) > 0.0)) return std::nullopt;
        return glm::dvec3(h) / h.w;
    };
    // The pixel's ray: its points on the near and far planes.
    const auto near_pt = unproject(0.0);
    const auto far_pt = unproject(1.0);
    if (!near_pt || !far_pt) return std::nullopt;
    // Clip w along the ray (the projection's last row).
    const auto clip_w = [&](const glm::dvec3& p) {
        return vp[0][3] * p.x + vp[1][3] * p.y + vp[2][3] * p.z + vp[3][3];
    };
    const double w_near = clip_w(*near_pt);
    const double w_far = clip_w(*far_pt);
    const double eye_depth = static_cast<double>(texel.normal.w);
    glm::dvec3 point;
    if (std::abs(w_far - w_near) > 1e-9 * std::max(1.0, std::abs(w_far)) && std::isfinite(eye_depth) &&
        eye_depth > 0.0) {
        // Perspective: clip w is the eye-space depth the pick pass wrote
        // (lib/pick.slang); it is affine along the ray.
        const double s = (eye_depth - w_near) / (w_far - w_near);
        point = *near_pt + s * (*far_pt - *near_pt);
    } else {
        // Orthographic (w constant): the depth target is linear and exact.
        const auto p = unproject(static_cast<double>(texel.depth));
        if (!p) return std::nullopt;
        point = *p;
    }
    if (!std::isfinite(point.x) || !std::isfinite(point.y) || !std::isfinite(point.z)) return std::nullopt;
    PickHit hit;
    hit.id = texel.id;
    hit.point = glm::vec3(point);
    const glm::vec3 n(texel.normal);
    const float len = glm::length(n);
    hit.normal = std::isfinite(len) && len > 1e-6F ? n / len : glm::vec3(0.0F, 1.0F, 0.0F);
    hit.distance = static_cast<float>(glm::length(point - glm::dvec3(eye)));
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
