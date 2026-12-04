#pragma once

// ProbeVolume — the R15 radiance cache (radiance_cache.hpp): a camera-
// centred, infinitely scrolling volume of DDGI irradiance probes (Majercik
// et al., JCGT 2019 and 2021). Each frame:
//
//   place()  — the cascade's levels follow the camera (probe_cascade_around);
//              probes keep their storage slot while they stay inside them.
//   update() — the tracer fills the ray results; gi_probe_relocate moves
//              probes out of geometry and switches off those with nothing
//              to light; gi_probe_blend folds the rays into the irradiance
//              and distance-moment atlases with hysteresis. Returns the view
//              the lighting pass samples.
//
// The atlases persist across frames (one set, imported each frame); the
// constants and descriptors are per frame in flight. Changing the grid's
// counts reallocates the atlases after a device wait (a rare, user-driven
// event, as for SSR's history on a render-scale change). The levels share
// the atlases (stacked rows) and the ray-results image.

#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <string>

#include <glm/glm.hpp>

#include "engine/core/error.hpp"
#include "engine/renderer/gi_settings.hpp"
#include "engine/renderer/probe_grid.hpp"
#include "engine/renderer/radiance_cache.hpp"
#include "engine/rhi/render_graph.hpp"

namespace engine::rhi {
class Device;
class GpuAllocator;
class GpuImage;
class PipelineCache;
} // namespace engine::rhi

namespace engine::renderer {

// A world box of something the frame shades from the cache that the GI voxel
// scene does not hold (a blended or transmissive draw, #572). Probes within
// one spacing of it stay active (gi_probe_relocate.slang), so a surface in
// open air, away from every voxelised one, lights from real directional
// irradiance instead of reading black.
struct GiLitBox {
    glm::vec3 min{0.0F};
    glm::vec3 max{0.0F};
};
// What one update() takes; boxes past this are ignored.
inline constexpr std::size_t gi_max_lit_boxes = 128;

class ProbeVolume {
public:
    [[nodiscard]] static std::expected<ProbeVolume, core::Error>
    create(const rhi::Device& device, rhi::GpuAllocator& allocator, rhi::PipelineCache& cache,
           const std::string& cooked_shader_dir, std::uint32_t frames_in_flight);

    ProbeVolume();
    ~ProbeVolume();
    ProbeVolume(ProbeVolume&&) noexcept;
    ProbeVolume& operator=(ProbeVolume&&) noexcept;
    ProbeVolume(const ProbeVolume&) = delete;
    ProbeVolume& operator=(const ProbeVolume&) = delete;

    // This frame's cascade around `camera` (call once per frame, before the
    // tracer prepares its scene and before update()).
    const ProbeCascade& place(const GiSettings& settings, const glm::vec3& camera);

    // Traces the grid place() chose with `tracer` and updates the cache.
    // Disabled settings return an invalid view and drop the history; so does
    // `reset` (a camera cut) for one frame's worth of history. `lit_boxes`:
    // see GiLitBox.
    [[nodiscard]] std::expected<RadianceCacheView, core::Error>
    update(rhi::RenderGraph& graph, std::uint32_t slot, const GiSettings& settings,
           RadianceTracer& tracer, const GiLighting& lighting, std::uint32_t frame,
           bool reset = false, std::span<const GiLitBox> lit_boxes = {});

    [[nodiscard]] const ProbeCascade& cascade() const;

    // The cache's atlases (gi_irradiance_format, gi_visibility_format,
    // gi_probe_data_format, gi_ambient_format), idle in
    // SHADER_READ_ONLY_OPTIMAL between frames; for tests and debug views.
    // Null before the first update().
    [[nodiscard]] const rhi::GpuImage* irradiance_atlas() const;
    [[nodiscard]] const rhi::GpuImage* visibility_atlas() const;
    [[nodiscard]] const rhi::GpuImage* probe_data_atlas() const;
    [[nodiscard]] const rhi::GpuImage* ambient_atlas() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace engine::renderer
