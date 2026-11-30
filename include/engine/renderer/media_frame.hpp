#pragma once

// The frame's participating media as everything that composites over the lit
// image sees them (ROADMAP R13.3 / R27.4; lib/media.slang): the aerial
// perspective volume, the froxel fog volume and the terms of the analytic
// height fog. AtmosphericsPass builds it for the opaque image; the
// transparent and particle passes apply the same media to what they draw.

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include "engine/rhi/render_graph.hpp"

namespace engine::renderer {

// lib/media.slang MediaFrame (std140, 160 bytes).
struct MediaFrameGpu {
    glm::vec4 camera{0.0F};
    glm::vec4 flags{0.0F}; // x AP, y clouds, z froxel fog, w analytic fog (0 / 1 all / 2 sky)
    glm::vec4 scale{0.0F}; // x unused, y pre-exposure, z fog far, w IBL
    glm::vec4 height_fog{0.0F};
    glm::vec4 fog_albedo{0.0F};
    glm::vec4 sun{0.0F};
    glm::vec4 sun_radiance{0.0F};
    glm::vec4 ambient{0.0F};
    glm::vec4 atmosphere{0.0F};
    glm::vec4 viewport{0.0F}; // xy 1 / the consuming pass's render extent (MediaBinding::prepare)
};
static_assert(sizeof(MediaFrameGpu) == 160, "must match lib/media.slang MediaFrame");

// This frame's media for the passes after the composite. Invalid handles
// mean "none" (flags say so too); the views may be null (no IBL / no LUT sky).
struct FrameMedia {
    rhi::ResourceHandle aerial_perspective;
    rhi::ResourceHandle fog;
    MediaFrameGpu       frame{};
    VkImageView         irradiance = VK_NULL_HANDLE;
    VkImageView         transmittance = VK_NULL_HANDLE;

    [[nodiscard]] bool any() const {
        return frame.flags.x > 0.5F || frame.flags.z > 0.5F || frame.flags.w > 0.5F;
    }
};

} // namespace engine::renderer
