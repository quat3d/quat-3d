#pragma once

// AtmospherePass — physically-based sky LUTs (Phase 11, Slice 11.1).
//
// Hillaire 2020: transmittance (256x64) and multiple-scattering (32x32) LUTs,
// and the sky irradiance LUT (R22.2.1, 128x1: the ground's skylight per unit
// light irradiance, Bruneton & Neyret 2008), are computed once at creation
// (sun-independent); the sky-view LUT (192x108
// lat-long) is recomputed whenever the sun direction changes — blocking at
// startup (ensure_skyview), or as a render-graph pass at runtime
// (add_skyview_update_to_graph) so sun drags never stall the pipeline. The
// lighting pass (and the IBL environment bake) sample the sky-view LUT for the
// background and the transmittance LUT for sun-disc/direct-light tinting.
//
// R27.4: every LUT takes the `atmosphere` settings' medium; the static LUTs
// are rebaked (in the graph, before the sky view) when it changes. The sky
// view is integrated from the camera's altitude and refreshed when it moves.

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <string>

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"
#include "engine/renderer/ambient_illuminance.hpp"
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

class AtmosphereAmbientReadback;

// The lights of the sky-view LUT beyond its unit sun (R22.2.1), as
// irradiances relative to the extra-atmospheric sun (photometry.hpp:
// lux / k_sun_reference_lux). They light the planet surface below the
// horizon; the Moon's own scattering in the sky is R22.2.2.
struct SkyLights {
    float     sun_irradiance = 1.0F;  // the LUT's sun (1 = the reference sun)
    glm::vec3 moon_direction{0.0F, -1.0F, 0.0F}; // toward the Moon (world)
    float     moon_irradiance = 0.0F;
    // Natural night-sky floor on the ground (stars, airglow, zodiacal light).
    float     night_irradiance = 0.0F;

    friend bool operator==(const SkyLights&, const SkyLights&) = default;
};

// What the LUTs are computed for besides the sun (R27.4).
struct AtmosphereView {
    AtmosphereMediumGpu medium = make_atmosphere_medium(AtmosphereSettings{});
    float camera_radius_km = atmosphere_camera_radius_km(AtmosphereSettings{}, 0.0F);
};

class AtmospherePass {
public:
    // LUT resolutions (RGBA16F), for readback in tests and debug tooling.
    static constexpr VkExtent2D transmittance_extent{256, 64};
    static constexpr VkExtent2D skyview_extent{192, 108};
    static constexpr VkExtent2D multiscatter_extent{32, 32};
    // Sky irradiance LUT (RGBA32F; lib/atmosphere.slang SKY_IRRADIANCE_*).
    static constexpr VkExtent2D sky_irradiance_extent{128, 1};

    // Builds pipelines + LUT images and computes the static LUTs (blocking)
    // for `medium`.
    [[nodiscard]] static std::expected<AtmospherePass, core::Error>
    create(const rhi::Device& device, rhi::GpuAllocator& allocator, rhi::PipelineCache& cache,
           const std::string& cooked_shader_dir,
           const AtmosphereMediumGpu& medium = make_atmosphere_medium(AtmosphereSettings{}));

    AtmospherePass();
    AtmospherePass(AtmospherePass&&) noexcept;
    AtmospherePass& operator=(AtmospherePass&&) noexcept;
    ~AtmospherePass();
    AtmospherePass(const AtmospherePass&) = delete;
    AtmospherePass& operator=(const AtmospherePass&) = delete;

    // Recomputes the sky-view LUT when `sun_to` (unit, toward the sun),
    // `lights` or `view` changed since the last call (and the static LUTs
    // first when the medium did). Blocking compute submit on the graphics
    // queue — startup and tests only; the frame loop uses the graph variant
    // below.
    [[nodiscard]] std::expected<void, core::Error> ensure_skyview(const glm::vec3& sun_to,
                                                                  const SkyLights& lights = {},
                                                                  const AtmosphereView& view = {});

    // Graph variant: when the sun moved, records the LUT recompute as a
    // compute pass with its own barriers. Declare it BEFORE any pass that
    // samples skyview_view() this frame (the graph keeps declaration order
    // for independent passes). No-op when nothing changed. A medium change
    // rebakes the static LUTs in the same pass, ahead of the sky view.
    [[nodiscard]] std::expected<void, core::Error>
    add_skyview_update_to_graph(rhi::RenderGraph& graph, const glm::vec3& sun_to,
                                const SkyLights& lights = {}, const AtmosphereView& view = {});

    // The medium the LUTs hold (after the last update).
    [[nodiscard]] const AtmosphereMediumGpu& medium() const { return baked_medium_; }
    // The ambient illuminance table of this medium (#271): cooked on the host
    // from a read-back of the transmittance and sky-irradiance LUTs after
    // every bake (photometry::cook_ambient_table), read once the submission
    // holding the copy has completed. Ready when create() returns, and when
    // ensure_skyview() returns (it also takes a graph read-back still in
    // flight: its waited fence covers earlier submissions). After a graph
    // rebake it lands frames_in_flight frames later, when that frame's slot
    // comes round again (add_skyview_update_to_graph polls it), and until
    // then this is the previous medium's table. For photometry::
    // estimate_ambient_illuminance_lux (the exposure's dusk curve).
    [[nodiscard]] const photometry::AmbientTable& ambient_table() const { return ambient_table_; }
    // The frame loop's frames in flight (default 2): a graph read-back is read
    // that many add_skyview_update_to_graph calls later. The loop must call
    // add_skyview_update_to_graph once per frame, after waiting the fence of
    // the slot it records.
    void set_frames_in_flight(std::uint32_t frames) { frames_in_flight_ = frames < 1 ? 1 : frames; }
    // The view radius (km) the sky-view LUT was computed from (R27.4): every
    // consumer samples it with this radius (lib/atmosphere.slang
    // sample_skyview's `view_r`) so its horizon row is the LUT's horizon.
    // 0 before the first update (the shaders' reference height).
    [[nodiscard]] float skyview_radius_km() const { return skyview_radius_km_; }

    [[nodiscard]] bool valid() const { return skyview_view_.handle() != VK_NULL_HANDLE; }
    [[nodiscard]] VkImageView skyview_view() const { return skyview_view_.handle(); }
    [[nodiscard]] VkImageView transmittance_view() const { return transmittance_view_.handle(); }
    // The multiple-scattering LUT (R13.3: the aerial perspective volume).
    [[nodiscard]] VkImageView multiscatter_view() const { return multiscatter_view_.handle(); }
    [[nodiscard]] VkImageView sky_irradiance_view() const { return sky_irradiance_view_.handle(); }
    [[nodiscard]] VkImage sky_irradiance_image() const { return sky_irradiance_.handle(); }
    // Raw LUT images (SHADER_READ_ONLY_OPTIMAL between uses), for readback.
    [[nodiscard]] VkImage skyview_image() const { return skyview_.handle(); }
    [[nodiscard]] VkImage transmittance_image() const { return transmittance_.handle(); }
    [[nodiscard]] VkImage multiscatter_image() const { return multiscatter_.handle(); }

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
    rhi::DescriptorSetLayout       sky_irradiance_layout_;
    // Reflected binding of each kernel resource (atmosphere_pass.cpp enums).
    std::array<std::uint32_t, 1>   transmittance_slots_{};
    std::array<std::uint32_t, 3>   multiscatter_slots_{};
    std::array<std::uint32_t, 4>   sky_irradiance_slots_{};
    std::array<std::uint32_t, 5>   skyview_slots_{};
    rhi::ManagedPipeline           sky_irradiance_pipeline_;
    // Static-LUT rebake descriptors, created on the first rebake (once the
    // pass has settled in place: descriptor buffers point into db_fns_).
    rhi::DescriptorBuffer          transmittance_db_;
    rhi::DescriptorBuffer          multiscatter_db_;
    rhi::DescriptorBuffer          sky_irradiance_db_;
    bool                           static_descriptors_ = false;

    rhi::GpuImage  transmittance_;
    rhi::ImageView transmittance_view_;
    rhi::GpuImage  multiscatter_;
    rhi::ImageView multiscatter_view_;
    rhi::GpuImage  sky_irradiance_;
    rhi::ImageView sky_irradiance_view_;
    rhi::GpuImage  skyview_;
    rhi::ImageView skyview_view_;
    rhi::Sampler   sampler_;

    glm::vec3           skyview_sun_{0.0F};
    float               skyview_radius_km_ = 0.0F;
    SkyLights           skyview_lights_{};
    AtmosphereMediumGpu baked_medium_{};
    bool                skyview_valid_ = false;
    // #271: the LUTs' read-back for the ambient table, and the table.
    std::unique_ptr<AtmosphereAmbientReadback> ambient_readback_;
    photometry::AmbientTable ambient_table_ = photometry::default_ambient_table();
    std::uint32_t frames_in_flight_ = 2;

    [[nodiscard]] bool skyview_current(const glm::vec3& sun, const SkyLights& lights,
                                       const AtmosphereView& view) const;
    [[nodiscard]] std::expected<void, core::Error> ensure_static_descriptors();
    void record_static_bake(VkCommandBuffer cmd, const rhi::DescriptorBuffer& trans_db,
                            const rhi::DescriptorBuffer& ms_db, const rhi::DescriptorBuffer& irr_db,
                            const AtmosphereMediumGpu& medium, VkImageLayout from) const;
    void record_skyview(VkCommandBuffer cmd, const rhi::DescriptorBuffer& db, const void* push) const;
    // #271: takes a completed LUT read-back (after a waited blocking submit)
    // into ambient_table_; declares a stand-alone read-back pass when an
    // earlier bake's copy is still wanted.
    void take_completed_ambient();
    void add_ambient_readback(rhi::RenderGraph& graph);

    // Per-frame update descriptors, ring-buffered past frames-in-flight (2).
    std::array<rhi::DescriptorBuffer, 3> db_ring_;
    std::size_t                          ring_ = 0;
};

} // namespace engine::renderer
