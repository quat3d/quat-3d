#pragma once

// DynamicIbl — incrementally refreshed environment probe (Phase 11, Slice 11.3).
//
// Replaces blocking IblBaker rebakes for the live scene: the probe re-renders
// one small compute step per frame inside the render graph (the env cube in
// 24 interleaved block phases, so every step marches the same mix of sky,
// horizon and ground; the irradiance convolution a face a step and the
// prefiltered-specular mips in slices of bounded work, ibl_schedule.hpp: 37
// steps per cycle, none more than about 1.6x the mean, #673), into the back
// set of two ping-ponged map sets. The front set is what lighting samples; it
// flips when a cycle completes, so ambient/reflections track the moving sun
// and drifting clouds with zero pipeline stalls. Between cycles the probe
// idles unless its inputs changed or the cloud-drift cadence is due. The BRDF
// LUT is sun-independent and baked once.
//
// Synchronisation: each step's pass carries its own sync2 barriers (the maps
// are multi-mip/layer persistent images, outside the graph's resource
// tracking). Declare the step pass BEFORE any pass that samples views() — the
// graph keeps declaration order for independent passes — so the post-flip
// frame's reads land after the cycle's trailing release barrier.

#include <array>
#include <cstdint>
#include <expected>
#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"
#include "engine/renderer/cloud_reference.hpp"
#include "engine/renderer/cloud_settings.hpp"
#include "engine/renderer/ibl_pass.hpp"
#include "engine/renderer/ibl_schedule.hpp"
#include "engine/rhi/descriptor_buffer.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/managed_pipeline.hpp"
#include "engine/rhi/render_graph.hpp"

namespace engine::rhi {
class Device;
class PipelineCache;
}

namespace engine::renderer {

class CloudNoisePass;

// Inputs of one probe refresh. Captured at cycle start so all six env faces
// see consistent sun/cloud parameters; when skyview/transmittance are both set
// the env bakes from the atmosphere LUTs, otherwise the procedural sky.
// R13.4: with `noise` set (and clouds.enabled) the LUT path bakes the
// volumetric clouds of `layer`, the layer the cloud pass draws.
struct IblCycleParams {
    glm::vec3     sun_to{0.0F, 1.0F, 0.0F}; // unit, toward the sun
    VkImageView   skyview = VK_NULL_HANDLE;
    VkImageView   transmittance = VK_NULL_HANDLE;
    float         skyview_radius_km = 0.0F; // AtmospherePass::skyview_radius_km (R27.4)
    CloudSettings clouds{};
    CloudLayerGpu layer{};
    const CloudNoisePass* noise = nullptr; // non-owning; null: no clouds in the probe
};

// A sky that changed too much in one frame for the sliced refresh to follow
// (#673): the first frames of a scene whose weather or season is set at load,
// a weather or season snap, clouds switched on or off, the sky LUTs replaced,
// the sun jumping. DynamicIbl then bakes the whole cycle at once (as at
// creation) so the first frame that shows the new sky lights with it, instead
// of the old sky for a whole cycle. Smooth changes (the sun's motion, a
// weather blend, the drift) change little a frame and keep the sliced cycle.
// Compares two consecutive frames' params; the cloud layer's drift offsets
// are not part of it, nor are the layer's sun, moon and phase (the sun's
// direction is `sun_to`, compared above). The first frame is not a jump by
// itself: create() seeds the "previous" params with the creation sky, so
// frame one jumps only when its sky differs from that. The limits are per
// frame, so a long frame makes a bigger step: a cooldown or a comparison with
// the last baked params is a follow-up if time-lapse sky changes ever show
// repeated whole bakes.
inline constexpr float k_ibl_jump_sun_degrees = 1.0F;    // sun angle between two frames
inline constexpr float k_ibl_jump_layer_change = 0.15F;  // relative change of a layer value
[[nodiscard]] bool ibl_sky_jumped(const IblCycleParams& before, const IblCycleParams& now);

class DynamicIbl {
public:
    // Builds pipelines + both map sets, bakes the BRDF LUT, and runs one full
    // blocking cycle with `initial` so views() is complete from frame one.
    [[nodiscard]] static std::expected<DynamicIbl, core::Error>
    create(const rhi::Device& device, rhi::GpuAllocator& allocator, rhi::PipelineCache& cache,
           const std::string& cooked_shader_dir, const IblCycleParams& initial,
           const IblCycleShape& shape = {});

    DynamicIbl();
    ~DynamicIbl();
    DynamicIbl(DynamicIbl&&) noexcept;
    DynamicIbl& operator=(DynamicIbl&&) noexcept;
    DynamicIbl(const DynamicIbl&) = delete;
    DynamicIbl& operator=(const DynamicIbl&) = delete;

    [[nodiscard]] bool valid() const { return device_ != nullptr; }

    // Views of the most recently completed probe, for lighting/transparent.
    // The handles change on cycle completion — fetch every frame, after
    // add_step_to_graph.
    // The maps store radiance * 2^-e with e in alpha, e the sky-view LUT's
    // exponent latched at cycle start (lib hdr.slang decode_ibl), so night
    // and day keep RGBA16F's precision.
    [[nodiscard]] IblViewSet views() const;

    // Record the next refresh step into the frame graph (call once per frame,
    // before declaring any pass that samples views()). `params` is latched at
    // the start of each cycle. Between cycles the probe idles unless the sun
    // or cloud settings changed, or the cloud drift cadence is due — idle
    // frames record nothing and cost nothing.
    [[nodiscard]] std::expected<void, core::Error>
    add_step_to_graph(rhi::RenderGraph& graph, const IblCycleParams& params);

    // Steps in one full refresh cycle (env tiles, then the convolution
    // slices of ibl_convolution_schedule).
    [[nodiscard]] static std::uint32_t cycle_step_count();
    // This probe's steps in a cycle (its schedule's slice size may differ).
    [[nodiscard]] std::uint32_t steps_in_cycle() const;
    // True while a cycle has left a back map in GENERAL (the convolution is
    // under way): a whole bake must close it before it starts (tests).
    [[nodiscard]] bool convolution_open() const { return irr_open_ || pre_open_; }

    // Raw front-set irradiance image (SHADER_READ_ONLY_OPTIMAL between
    // steps), for readback.
    [[nodiscard]] VkImage front_irradiance_image() const {
        return sets_[front_].irradiance.handle();
    }
    // Raw front-set prefiltered specular image (all mips, likewise).
    [[nodiscard]] VkImage front_prefiltered_image() const {
        return sets_[front_].prefiltered.handle();
    }

private:
    struct ProbeSet {
        rhi::GpuImage  irradiance;  // 16x16x6
        rhi::GpuImage  prefiltered; // 128x128x6, prefilter_mip_count mips
        rhi::ImageView irr_cube;    // sampled
        rhi::ImageView pre_cube;    // sampled, all mips
        rhi::ImageView irr_store;   // 2D array
        std::vector<rhi::ImageView> pre_store; // 2D array per mip
    };

    // One descriptor set per step; fallible, so done outside the execute lambda.
    [[nodiscard]] std::expected<rhi::DescriptorBuffer, core::Error>
    make_step_db(std::uint32_t step, std::uint32_t back, const IblCycleParams& params);
    // The cycle's cloud layer into layer_buffers_[cycle_ % 2].
    [[nodiscard]] std::expected<void, core::Error> write_layer(const IblCycleParams& params);
    // The whole cycle for `params` into probe set `back`: its descriptor sets, the
    // recording (shared by the blocking bake at creation and the in-graph bake of a sky
    // that jumped, ibl_sky_jumped), and the blocking submission.
    [[nodiscard]] std::expected<std::vector<rhi::DescriptorBuffer>, core::Error>
    make_whole_bake_dbs(const IblCycleParams& params, std::uint32_t back);
    void record_whole_bake(VkCommandBuffer cmd, std::uint32_t back, const IblCycleParams& params,
                           std::vector<rhi::DescriptorBuffer>& dbs);
    [[nodiscard]] std::expected<void, core::Error> bake_blocking(const IblCycleParams& params,
                                                                 std::uint32_t back);
    // Barriers + bind + dispatch for `step`, writing probe set `back`. The
    // back index is latched at record time — front_ flips before the cycle's
    // last lambda executes, so it must not be re-read here.
    void record_step(VkCommandBuffer cmd, std::uint32_t step, std::uint32_t back,
                     const IblCycleParams& params, rhi::DescriptorBuffer& db);

    const rhi::Device* device_    = nullptr;
    rhi::GpuAllocator* allocator_ = nullptr;
    std::vector<IblConvStep> schedule_; // the convolution steps after the env steps
    std::uint32_t            env_phases_ = k_ibl_env_phases; // env steps in a cycle

    rhi::DescriptorBufferFunctions db_fns_{};
    // The bake's kernels, their layouts reflected from the shaders (#212).
    std::unique_ptr<detail::IblKernels> kernels_;
    rhi::Sampler                   sampler_;

    rhi::GpuImage  env_;       // shared scratch env cube (GENERAL for life)
    rhi::ImageView env_cube_;  // sampled by the convolutions
    rhi::ImageView env_store_; // 2D array storage
    rhi::GpuImage  brdf_lut_;  // static, baked once
    rhi::ImageView brdf_view_;
    rhi::GpuImage  fallback_lut_; // 1x1 black for unused LUT slots
    rhi::ImageView fallback_view_;
    rhi::GpuImage  fallback_volume_; // 1x1x1 black for the cloud noise slots
    rhi::ImageView fallback_volume_view_;
    // The cloud layer of each cycle, alternating so a new cycle never
    // rewrites the block the previous one's last steps may still read.
    std::array<rhi::GpuBuffer, 2> layer_buffers_;
    std::uint32_t                 cycle_ = 0;

    std::array<ProbeSet, 2> sets_;
    std::uint32_t           front_ = 0;
    std::uint32_t           step_  = 0; // next step of the current cycle
    IblCycleParams          cycle_params_{};
    float                   last_cycle_start_s_ = 0.0F; // clouds.time_s clock
    // The last frame's params, to tell a jump from a change a cycle can follow.
    IblCycleParams          prev_frame_params_{};
    bool                    has_prev_frame_ = false;
    // Whether the back set's irradiance / prefiltered maps are open (GENERAL,
    // mid-cycle): a rebuild that abandons the cycle closes them first.
    bool                    irr_open_ = false;
    bool                    pre_open_ = false;

    // Per-frame step descriptors, ring-buffered past frames-in-flight (2).
    std::array<rhi::DescriptorBuffer, 3> db_ring_;
    // Descriptor buffers of the whole-cycle bakes recorded into the graph (a jump); a ring
    // so one still in flight is not replaced by the next frame's.
    std::array<std::vector<rhi::DescriptorBuffer>, 3> jump_dbs_;
    std::size_t jump_ring_ = 0;
    std::size_t                          ring_ = 0;
};

} // namespace engine::renderer
