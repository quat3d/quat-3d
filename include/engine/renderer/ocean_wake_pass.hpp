#pragma once

// OceanWakePass — the interaction foam map on the GPU (ROADMAP R16.3): the
// world-space foam floating hulls leave, which the ocean surface adds to
// its cascade foam. engine/water/wake_foam.hpp defines the map (window,
// stamps, update rule) and its CPU reference; assets/shaders/ocean_wake.slang
// evaluates the same rule, one compute dispatch per frame into one of two
// R32F images (ping-pong: the other holds last frame's map).
//
// The pass knows when its map is empty: after the last stamp it multiplies
// the decay factors, and once they bound every texel under 1/1024 it stops
// dispatching (add_to_graph returns nullopt; the surface skips the map).
// The next stamp restarts it from a cleared map (last frame's window is
// treated as out of reach); reset() drops the map at once (the ocean went
// away, or its clock jumped). Each frame the CPU bins the hulls into tiles
// of water::k_wake_tile texels (water::bin_wake_bodies), so a texel tests
// only the few hulls near it. Descriptor sets and upload buffers rotate
// through k_ocean_descriptor_slots like OceanSimPass's.

#include <array>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"
#include "engine/renderer/ocean_sim_pass.hpp"
#include "engine/rhi/descriptor_buffer.hpp"
#include "engine/rhi/render_graph.hpp"
#include "engine/water/wake_foam.hpp"

namespace engine::rhi {
class Device;
class GpuAllocator;
class PipelineCache;
} // namespace engine::rhi

namespace engine::renderer {

inline constexpr VkFormat ocean_wake_format = VK_FORMAT_R32_SFLOAT;

// Mirrors assets/shaders/ocean_wake.slang OceanWake (push constants).
struct OceanWakeGpu {
    glm::ivec4 window{0}; // xy origin texel, zw origin - previous origin
    glm::uvec4 info{0U};  // x N, y tiles per side, z tile texels, w 1 when stamping
    glm::vec4  params{0.0F}; // x texel m, y decay
};
static_assert(sizeof(OceanWakeGpu) == 48, "must match ocean_wake.slang");

struct OceanWakeInputs {
    const water::WakeStamps* stamps = nullptr; // this frame's (may be null or empty)
    glm::vec2 camera_xz{0.0F};                 // the window centres here
    float     decay = 1.0F;                    // e^{-dt / tau} since the last frame
};

struct OceanWakeOutput {
    rhi::ResourceHandle foam;               // R32F, SHADER_READ_ONLY after the pass
    VkImageView         view = VK_NULL_HANDLE;
    glm::ivec2          origin{0};          // the window's lower-left texel
    std::uint32_t       resolution = 0;     // texels per side
    [[nodiscard]] bool valid() const { return foam.valid(); }
};

class OceanWakePass {
public:
    [[nodiscard]] static std::expected<OceanWakePass, core::Error>
    create(const rhi::Device& device, rhi::GpuAllocator& allocator, rhi::PipelineCache& cache,
           const std::string& cooked_shader_dir, std::uint32_t resolution = water::k_wake_foam_resolution);

    OceanWakePass();
    OceanWakePass(OceanWakePass&&) noexcept;
    OceanWakePass& operator=(OceanWakePass&&) noexcept;
    OceanWakePass(const OceanWakePass&) = delete;
    OceanWakePass& operator=(const OceanWakePass&) = delete;
    ~OceanWakePass();

    [[nodiscard]] bool valid() const { return device_ != nullptr; }
    [[nodiscard]] std::uint32_t resolution() const { return resolution_; }

    // Declares this frame's update when there is anything to keep (stamps
    // now, or foam that has not decayed away); nullopt when the map is
    // empty (the surface then skips it).
    [[nodiscard]] std::expected<std::optional<OceanWakeOutput>, core::Error>
    add_to_graph(rhi::RenderGraph& graph, const OceanWakeInputs& inputs);

    // Drops the map: the next update starts from a cleared one, and without
    // stamps there is none (nullopt).
    void reset();

    // The image the last update wrote (tests read it back).
    [[nodiscard]] VkImage current_image() const;

private:
    struct Resources;
    struct Slot;

    const rhi::Device* device_ = nullptr;    // non-owning
    rhi::GpuAllocator* allocator_ = nullptr; // non-owning
    std::uint32_t      resolution_ = 0;
    std::unique_ptr<rhi::DescriptorBufferFunctions> db_fns_;
    std::unique_ptr<detail::ComputeKernel> kernel_;
    std::unique_ptr<Resources> resources_;
    std::array<std::unique_ptr<Slot>, k_ocean_descriptor_slots> slots_;
    std::uint32_t slot_index_ = 0;
    water::WakeTiles tiles_;  // this frame's bins (reused)
    // The map's state between frames.
    glm::ivec2 origin_{0};
    bool       has_map_ = false; // `current` holds a map (else start cleared)
    float      bound_ = 0.0F;    // an upper bound on every texel
    std::uint32_t current_ = 0;  // which image holds the last map
};

} // namespace engine::renderer
