#pragma once

// GPU entity picking (render.pick, ROADMAP A14.1, #333): which surface the
// user sees at a pixel, where, and facing which way.
//
// The pick pass (MeshPass::add_pick_to_graph, TerrainPass::add_pick_to_graph)
// redraws the frame's opaque geometry into a small target covering only the
// picked region of the view, through pick_view_proj(): a clip-space crop of
// the camera's (unjittered) view-projection, so the region's pixels sample
// exactly the scene points the view's pixels do. It reuses the GBuffer's
// programs, culled instances, levels of detail and alpha tests, so coverage
// matches the frame. Each texel holds an id (pick ids below), the surface's
// world normal, its eye-space depth (clip w) and its depth; the readback
// (PickTexel) is decoded here. The point is placed on the pixel's ray at the
// eye-space depth in double precision, so it stays exact far from the origin.
//
// The region is a pixel for a point pick, or a rectangle (G21.1's
// occlusion-aware box selection: distinct_pick_ids). It runs only on frames
// with a pending request.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

namespace engine::renderer {

// Ids the pick targets hold (lib/pick.slang): 0 nothing; 1.. the instance
// (InstancedDrawList::instances index + 1) of the frame's opaque list; the
// reserved values below for surfaces that are not instances.
inline constexpr std::uint32_t pick_id_none = 0;
inline constexpr std::uint32_t pick_id_terrain = 0xFFFFFFFEU;

inline constexpr VkFormat pick_id_format = VK_FORMAT_R32_UINT;
inline constexpr VkFormat pick_normal_format = VK_FORMAT_R32G32B32A32_SFLOAT;
inline constexpr VkFormat pick_depth_format = VK_FORMAT_D32_SFLOAT;
// Largest pick region side, pixels (a rectangle pick is clamped to it).
inline constexpr std::uint32_t pick_max_extent = 256;

// A region of the view, in its render-target pixels (origin top-left, as the
// viewport), non-empty and inside the view.
struct PickRegion {
    std::uint32_t x = 0;
    std::uint32_t y = 0;
    std::uint32_t width = 1;
    std::uint32_t height = 1;
};

// The pixel of a `view_width` x `view_height` view under the normalised
// viewport point (u, v) in [0, 1] (origin top-left), as a 1x1 region.
[[nodiscard]] PickRegion pick_pixel(float u, float v, std::uint32_t view_width,
                                    std::uint32_t view_height);

// `view_proj` (the camera's, unjittered) cropped so that `region` of the
// `view_width` x `view_height` view fills the whole pick target. Depth is
// unchanged: the pick depth equals the view's at the same point.
[[nodiscard]] glm::mat4 pick_view_proj(const glm::mat4& view_proj, std::uint32_t view_width,
                                       std::uint32_t view_height, const PickRegion& region);

// One texel of the readback, as the copies lay it out (three tightly packed
// planes; see PickReadback).
struct PickTexel {
    std::uint32_t id = pick_id_none;
    glm::vec4     normal{0.0F}; // xyz world normal, w eye-space depth (clip w)
    float         depth = 1.0F; // [0, 1], 1 = far plane (nothing)
};

// What a texel shows.
struct PickHit {
    std::uint32_t id = pick_id_none;
    glm::vec3     point{0.0F};  // world space
    glm::vec3     normal{0.0F, 1.0F, 0.0F};
    float         distance = 0.0F; // from `eye`
};

// Decodes texel (tx, ty) of a region of `width` x `height`, rendered through
// `pick_vp` (pick_view_proj): nullopt when nothing covers it. A perspective
// view places the point at the texel's eye-space depth along the pixel's ray
// (double precision); an orthographic one unprojects the depth.
[[nodiscard]] std::optional<PickHit> decode_pick_texel(const PickTexel& texel, std::uint32_t tx,
                                                       std::uint32_t ty, std::uint32_t width,
                                                       std::uint32_t height,
                                                       const glm::mat4& pick_vp,
                                                       const glm::vec3& eye);

// The distinct ids (pick_id_none excluded) among `ids`, in first-seen order,
// at most `max_count`; `truncated` says whether more were dropped.
[[nodiscard]] std::vector<std::uint32_t> distinct_pick_ids(std::span<const std::uint32_t> ids,
                                                           std::size_t max_count,
                                                           bool& truncated);

} // namespace engine::renderer
