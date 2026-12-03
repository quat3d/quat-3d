#pragma once

// Private to MeshPass (mesh_pass.cpp, mesh_pass_pick.cpp).

#include <cstddef>
#include <cstdint>

#include <vulkan/vulkan.h>

#include "engine/renderer/mesh_pass.hpp"

namespace engine::renderer::mesh_pass_detail {

// Push-constant layout shared by every GBuffer program. The per-draw range
// [k_draw_push_begin, k_draw_push_end) (last frame's skinned positions) is
// re-pushed on its own when only it changes between draws. Namespace scope
// rather than locals of the record lambda's enclosing function: MSVC reports
// constexpr locals read only inside a [&] lambda as unreferenced (C4189).
inline constexpr VkShaderStageFlags k_push_stages =
    VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
inline constexpr std::uint32_t k_draw_push_begin =
    offsetof(GBufferPushConstants, has_prev_positions);
inline constexpr std::uint32_t k_draw_push_end = offsetof(GBufferPushConstants, camera);
static_assert(k_draw_push_begin < k_draw_push_end);
// The other per-draw push constant: the draw's foliage wind record (R14.2).
inline constexpr std::uint32_t k_wind_push_offset = offsetof(GBufferPushConstants, wind_draw);

// The pick pipelines of one frame draw (MeshPass::add_pick_to_graph): the
// authored material's own pick program when it is built (`authored`), else
// the built-in program of the draw's alpha mode. A draw the frame shows is
// never left without one while the built-in programs exist, so a pick never
// passes through a visible surface. `fades`: the draw also has a crossfade
// half.
template <typename Pipeline>
struct PickChoice {
    const Pipeline* solid = nullptr;
    const Pipeline* fade = nullptr;
};
template <typename Pipeline>
[[nodiscard]] PickChoice<Pipeline> choose_pick(const Pipeline* authored, const Pipeline* builtin_solid,
                                               const Pipeline* builtin_fade, bool fades) {
    if (authored != nullptr) return {authored, fades ? authored : nullptr};
    return {builtin_solid, fades ? builtin_fade : nullptr};
}

} // namespace engine::renderer::mesh_pass_detail
