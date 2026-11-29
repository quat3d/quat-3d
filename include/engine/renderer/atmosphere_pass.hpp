#pragma once

// AtmospherePass — physically-based sky LUTs (Phase 11, Slice 11.1).
//
// Hillaire 2020: transmittance (256x64) and multiple-scattering (32x32) LUTs
// are computed once at creation (sun-independent); the sky-view LUT (192x108
// lat-long) is recomputed whenever the sun direction changes — blocking at
// startup (ensure_skyview), or as a render-graph pass at runtime
// (add_skyview_update_to_graph) so sun drags never stall the pipeline. The
// lighting pass (and the IBL environment bake) sample the sky-view LUT for the
// background and the transmittance LUT for sun-disc/direct-light tinting.
//
// R26.4: every LUT takes the `atmosphere` settings' medium; the static LUTs
// are rebaked (in the graph, before the sky view) when it changes. The sky
// view is integrated from the camera's altitude and refreshed when it moves.

#include <array>
#include <cstddef>
#include <expected>
#include <string>

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"
#include "engine/renderer/atmosphere_settings.hpp"
#include "engine/rhi/descriptor_buffer.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/managed_pipeline.hpp"
#include "engine/rhi/render_graph.hpp"

namespace engine::rhi {
class Device;
class PipelineCache;
}

namespace engine::renderer {

// What the LUTs are computed for besides the sun (R26.4).
struct AtmosphereView {
    AtmosphereMediumGpu medium = make_atmosphere_medium(AtmosphereSettings{});
    float camera_radius_km = atmosphere_camera_radius_km(AtmosphereSettings{}, 0.0F);
};

class AtmospherePass {
public:
    // LUT resolutions (RGBA16F), for readback in tests and debug tooling.
    static constexpr VkExtent2D transmittance_extent{256, 64};
    static constexpr VkExtent2D skyview_extent{192, 108};

    // Builds pipelines + LUT images and computes the static LUTs (blocking)
    // for `medium`.
    [[nodiscard]] static std::expected<AtmospherePass, core::Error>
    create(const rhi::Device& device, rhi::GpuAllocator& allocator, rhi::PipelineCache& cache,
           const std::string& cooked_shader_dir,
           const AtmosphereMediumGpu& medium = make_atmosphere_medium(AtmosphereSettings{}));

    AtmospherePass() = default;
    AtmospherePass(AtmospherePass&&) noexcept = default;
    AtmospherePass& operator=(AtmospherePass&&) noexcept = default;
    AtmospherePass(const AtmospherePass&) = delete;
    AtmospherePass& operator=(const AtmospherePass&) = delete;

    // Recomputes the sky-view LUT when `sun_to` (unit, toward the sun) or
    // `view` changed since the last call (and the static LUTs first when the
    // medium did). Blocking compute submit on the graphics queue — startup
    // and tests only; the frame loop uses the graph variant below.
    [[nodiscard]] std::expected<void, core::Error> ensure_skyview(const glm::vec3& sun_to,
                                                                  const AtmosphereView& view = {});

    // Graph variant: when the sun moved, records the LUT recompute as a
    // compute pass with its own barriers. Declare it BEFORE any pass that
    // samples skyview_view() this frame (the graph keeps declaration order
    // for independent passes). No-op when nothing changed. A medium change
    // rebakes the static LUTs in the same pass, ahead of the sky view.
    [[nodiscard]] std::expected<void, core::Error>
    add_skyview_update_to_graph(rhi::RenderGraph& graph, const glm::vec3& sun_to,
                                const AtmosphereView& view = {});

    // The medium the LUTs hold (after the last update).
    [[nodiscard]] const AtmosphereMediumGpu& medium() const { return baked_medium_; }

    [[nodiscard]] bool valid() const { return skyview_view_.handle() != VK_NULL_HANDLE; }
    [[nodiscard]] VkImageView skyview_view() const { return skyview_view_.handle(); }
    [[nodiscard]] VkImageView transmittance_view() const { return transmittance_view_.handle(); }
    // The multiple-scattering LUT (R13.3: the aerial perspective volume).
    [[nodiscard]] VkImageView multiscatter_view() const { return multiscatter_view_.handle(); }
    // Raw LUT images (SHADER_READ_ONLY_OPTIMAL between uses), for readback.
    [[nodiscard]] VkImage skyview_image() const { return skyview_.handle(); }
    [[nodiscard]] VkImage transmittance_image() const { return transmittance_.handle(); }
    [[nodiscard]] VkImage multiscatter_image() const { return multiscatter_.handle(); }
    static constexpr VkExtent2D multiscatter_extent{32, 32};

private:
    const rhi::Device* device_    = nullptr; // non-owning
    rhi::GpuAllocator* allocator_ = nullptr; // non-owning

    rhi::DescriptorBufferFunctions db_fns_{};
    rhi::DescriptorSetLayout       transmittance_layout_;
    rhi::ManagedPipeline           transmittance_pipeline_;
    rhi::DescriptorSetLayout       multiscatter_layout_;
    rhi::ManagedPipeline           multiscatter_pipeline_;
    rhi::DescriptorSetLayout       skyview_layout_;
    rhi::ManagedPipeline           skyview_pipeline_;
    // Static-LUT rebake descriptors, created on the first rebake (once the
    // pass has settled in place: descriptor buffers point into db_fns_).
    rhi::DescriptorBuffer          transmittance_db_;
    rhi::DescriptorBuffer          multiscatter_db_;
    bool                           static_descriptors_ = false;

    rhi::GpuImage  transmittance_;
    rhi::ImageView transmittance_view_;
    rhi::GpuImage  multiscatter_;
    rhi::ImageView multiscatter_view_;
    rhi::GpuImage  skyview_;
    rhi::ImageView skyview_view_;
    rhi::Sampler   sampler_;

    glm::vec3           skyview_sun_{0.0F};
    float               skyview_radius_km_ = 0.0F;
    AtmosphereMediumGpu baked_medium_{};
    bool                skyview_valid_ = false;

    [[nodiscard]] bool skyview_current(const glm::vec3& sun, const AtmosphereView& view) const;
    [[nodiscard]] std::expected<void, core::Error> ensure_static_descriptors();
    void record_static_bake(VkCommandBuffer cmd, const rhi::DescriptorBuffer& trans_db,
                            const rhi::DescriptorBuffer& ms_db, const AtmosphereMediumGpu& medium,
                            VkImageLayout from) const;
    void record_skyview(VkCommandBuffer cmd, const rhi::DescriptorBuffer& db, const void* push) const;

    // Per-frame update descriptors, ring-buffered past frames-in-flight (2).
    std::array<rhi::DescriptorBuffer, 3> db_ring_;
    std::size_t                          ring_ = 0;
};

} // namespace engine::renderer
