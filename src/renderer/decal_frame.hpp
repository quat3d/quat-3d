#pragma once

// The decal passes' per-frame constants (renderer-internal; R24.1 / R24.2).

#include <glm/glm.hpp>

namespace engine::renderer::detail {

// Mirrors DecalFrame in lib/decal.slang (std140).
struct DecalFrameConstants {
    glm::mat4 view_proj{1.0F};
    glm::mat4 inv_view_proj{1.0F};
    glm::vec4 camera{0.0F};
    glm::vec4 extent{0.0F}; // xy render extent, z decal count, w mask words
};
static_assert(sizeof(DecalFrameConstants) == 160, "must match lib/decal.slang DecalFrame");

} // namespace engine::renderer::detail
