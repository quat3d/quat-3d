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

} // namespace engine::renderer::mesh_pass_detail
