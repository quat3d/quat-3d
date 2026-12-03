#pragma once

// The world-space radiance cache of ROADMAP R15 ("global illumination
// tiers"): one cache, pluggable tracers.
//
// The cache is a camera-centred volume of irradiance probes (ProbeVolume,
// probe_volume.hpp) stored as DDGI does — octahedral irradiance and distance
// moments per probe, scrolled with the camera, relocated and classified
// (Majercik et al. 2019, 2021). What fills it is a RadianceTracer: each
// frame it traces every probe's rays and writes the radiance each ray brings
// back and its hit distance into the ray-results image; the cache's own
// passes turn those into the atlases. Tier 0 (R15.1, VoxelTracer in
// voxel_tracer.hpp) marches a voxel scene in compute and runs everywhere,
// MoltenVK included; tier 1 (an SDF tracer) and tier 2 (VK_KHR_ray_query)
// implement the same interface, so neither the cache nor its readers change
// with the tier.
//
// Readers (the lighting pass) get a RadianceCacheView and sample it through
// lib/probe_volume.slang's IRadianceCache: indirect diffuse light, E / pi,
// with a coverage weight that fades to the IBL / flat ambient outside the
// volume. Specular GI is not part of tier 0.

#include <cstdint>
#include <expected>

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"
#include "engine/renderer/ibl_pass.hpp"
#include "engine/renderer/light_cull_pass.hpp"
#include "engine/renderer/probe_grid.hpp"
#include "engine/rhi/render_graph.hpp"

namespace engine::renderer {

inline constexpr VkFormat gi_irradiance_format = VK_FORMAT_R16G16B16A16_SFLOAT; // rgb E / pi
inline constexpr VkFormat gi_visibility_format = VK_FORMAT_R16G16_SFLOAT; // mean, mean^2 distance
inline constexpr VkFormat gi_probe_data_format = VK_FORMAT_R16G16B16A16_SFLOAT; // offset, state
inline constexpr VkFormat gi_ray_format = VK_FORMAT_R32G32B32A32_SFLOAT; // radiance, distance
// One texel per probe (the probe-data layout): rgb its mean incident radiance
// over the sphere (L0), a the share of its rays that did not start inside
// geometry. Participating media read it (lib/gi_lookup.slang, R15.2).
inline constexpr VkFormat gi_ambient_format = VK_FORMAT_R16G16B16A16_SFLOAT;

// Rays per probe traced in fixed directions ahead of the rotated ones
// (relocation and classification read them; lib/probe_volume.slang).
inline constexpr std::uint32_t gi_fixed_rays = 32;
// Probes per row of the ray-results image (PROBE_RAY_PROBES_PER_ROW).
inline constexpr std::uint32_t gi_ray_probes_per_row = 16;

// What the lighting pass reads this frame. Invalid (default): no GI.
struct RadianceCacheView {
    rhi::ResourceHandle irradiance{};
    rhi::ResourceHandle visibility{};
    rhi::ResourceHandle probe_data{};
    rhi::ResourceHandle ambient{}; // gi_ambient_format
    VkDeviceAddress     constants = 0; // ProbeVolumeConstants (GpuProbeVolume)
    float               intensity = 1.0F;

    [[nodiscard]] bool valid() const {
        return irradiance.valid() && visibility.valid() && probe_data.valid() &&
               ambient.valid() && constants != 0;
    }
};

// The light a tracer shades its hits with: the lighting pass's own inputs.
struct GiLighting {
    glm::vec3   sun_to{0.0F, 1.0F, 0.0F};
    glm::vec3   sun_radiance{0.0F}; // colour x intensity (irradiance at normal incidence)
    glm::vec3   ambient{0.0F};      // flat ambient: the sky's radiance without IBL
    float       ibl_intensity = 1.0F;
    // lighting.slang's sky mode: 0 off, 1 procedural, 2 atmosphere LUTs, 3 HDRI.
    int         sky_mode = 0;
    IblViewSet  ibl{};              // invalid: misses return the flat ambient
    VkImageView transmittance = VK_NULL_HANDLE; // atmosphere LUT (sky mode 2)
    ClusteredLights lights{};
};

// One frame's tracing job. The tracer writes `rays` (gi_ray_format): ray
// `r` of the probe with index `i` (probe_linear_index of its storage slot
// and level) at texel (r + ray_columns * (i % gi_ray_probes_per_row),
// i / gi_ray_probes_per_row) — lib/probe_volume.slang probe_ray_texel — and
// may read last frame's cache (infinite bounce).
struct ProbeTraceFrame {
    std::uint32_t       slot = 0; // frame in flight
    rhi::ResourceHandle rays{};
    rhi::ResourceHandle irradiance{};
    rhi::ResourceHandle visibility{};
    rhi::ResourceHandle probe_data{};
    VkDeviceAddress     volume_constants = 0;
    ProbeCascade        cascade{};
    std::uint32_t       ray_columns = 0;
    const GiLighting*   lighting = nullptr;
};

class RadianceTracer {
public:
    RadianceTracer() = default;
    virtual ~RadianceTracer();
    RadianceTracer(const RadianceTracer&) = delete;
    RadianceTracer& operator=(const RadianceTracer&) = delete;
    RadianceTracer(RadianceTracer&&) = delete;
    RadianceTracer& operator=(RadianceTracer&&) = delete;

    // Declares the passes that fill `frame.rays` into `graph`.
    [[nodiscard]] virtual std::expected<void, core::Error>
    trace(rhi::RenderGraph& graph, const ProbeTraceFrame& frame) = 0;

    // How far a traced hit distance may be off, in probe spacings (the
    // same at every cascade level). The volume's visibility test tolerates
    // it: an exact tracer (ray query) reports 0.
    [[nodiscard]] virtual float hit_distance_error() const { return 0.0F; }

    // True when the tracer fills `ProbeTraceFrame::rays` by copy (a transfer
    // write) instead of storing to it from a shader: the volume then
    // creates the ray image with transfer-destination usage. Tests that
    // upload known ray results do; production tracers (compute stores) do
    // not, so the usage is not paid on every frame's transient (#495).
    [[nodiscard]] virtual bool fills_rays_by_copy() const { return false; }
};

} // namespace engine::renderer
