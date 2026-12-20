#include "engine/renderer/dynamic_ibl.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "engine/renderer/cloud_noise_pass.hpp"
#include "engine/renderer/ibl_schedule.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/pipeline_cache.hpp"
#include "ibl_kernels.hpp"
#include "engine/rhi/queue_submit.hpp"

namespace engine::renderer {

namespace {

[[nodiscard]] std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{std::move(what)});
}

constexpr VkFormat           kCubeFormat   = VK_FORMAT_R16G16B16A16_SFLOAT;

// Resolutions match the blocking IblBaker so the two paths are comparable.
constexpr std::uint32_t kEnvSize        = 256;
constexpr std::uint32_t kIrradianceSize = ibl_irradiance_size;
constexpr std::uint32_t kPrefilterSize  = ibl_prefilter_size;
constexpr std::uint32_t kBrdfSize       = ibl_brdf_lut_size;

// Cycle layout: the env cube is baked in k_ibl_env_phases steps, each an even
// interleave of 8x8 blocks over all six faces (the per-texel cloud march makes
// a full cube too heavy for one frame's budget on slow rasterizers, and a
// contiguous tile's cost depends on where it looks; see ibl_schedule.hpp),
// then the convolution steps of ibl_convolution_schedule (the irradiance a
// face a step, the prefiltered mips in slices of at most k_ibl_slice_samples
// environment reads, #673). A cycle therefore spans 37 frames at runtime.
constexpr std::uint32_t kEnvBlock = 8; // texels per block edge (the shader's workgroup)
static_assert(k_ibl_env_blocks == 6 * (kEnvSize / kEnvBlock) * (kEnvSize / kEnvBlock),
              "ibl_schedule.hpp's block count must match the env cube");


// While nothing changes the probe idles; cloud drift alone re-triggers a cycle
// at this cadence (the deck moves metres per second against km-scale features,
// so reflections lagging by a second is imperceptible). Sun or cloud-setting
// edits start a cycle immediately.
constexpr float kDriftRefreshSeconds = 1.0F;
// R13.4: the v2 layer is anchored to the world, so drift (wind or weather)
// and camera motion move its field offset; a cycle starts once it moved this
// far (km) since the last one.
constexpr float kDriftRefreshKm = 0.15F;

// Whether the probe bakes clouds for `p`.
[[nodiscard]] bool probe_clouds(const IblCycleParams& p) {
    return p.noise != nullptr && p.noise->valid() && p.clouds.enabled;
}

// The layers differ in anything but their field offsets. The ground albedo
// is not an edit either: it follows the weather's snow continuously, so
// restarting on it would keep the probe from finishing a cycle; the next
// cycle bakes it.
[[nodiscard]] bool layer_edited(const CloudLayerGpu& a, const CloudLayerGpu& b) {
    return a.shell != b.shell || a.medium != b.medium || a.scale != b.scale ||
           glm::vec3(a.cirrus) != glm::vec3(b.cirrus) || a.octaves != b.octaves ||
           a.phase != b.phase || a.moon != b.moon;
}

// Push-constant blocks mirroring the IBL shaders (see ibl_bake_env.slang).
struct BakeParams {
    glm::vec4     sun_dir{0.0F};
    glm::vec4     cloud_a{0.0F};
    glm::vec4     cloud_b{0.0F};
    std::uint32_t face_size = 0;
    std::uint32_t face_offset = 0;
    std::uint32_t tile_x = 0, tile_y = 0;
};
struct IrradianceParams {
    std::uint32_t face_size = 0;
    std::uint32_t face_offset = 0; // the first face this dispatch writes
    std::uint32_t pad1 = 0, pad2 = 0;
};
struct PrefilterParams {
    float         roughness = 0.0F;
    std::uint32_t mip_size = 0;
    std::uint32_t face_offset = 0;
    std::uint32_t pad1 = 0;
};
struct LutParams {
    std::uint32_t size = 0;
    std::uint32_t pad0 = 0, pad1 = 0, pad2 = 0;
};

void transition(VkCommandBuffer cmd, VkImage image, VkImageLayout old_layout,
                VkImageLayout new_layout, VkPipelineStageFlags2 src_stage,
                VkAccessFlags2 src_access, VkPipelineStageFlags2 dst_stage,
                VkAccessFlags2 dst_access, std::uint32_t mip_levels = 1,
                std::uint32_t layer_count = 1) {
    VkImageMemoryBarrier2 b{};
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
    b.srcStageMask = src_stage;
    b.srcAccessMask = src_access;
    b.dstStageMask = dst_stage;
    b.dstAccessMask = dst_access;
    b.oldLayout = old_layout;
    b.newLayout = new_layout;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = image;
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, mip_levels, 0, layer_count};
    VkDependencyInfo dep{};
    dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dep.imageMemoryBarrierCount = 1;
    dep.pImageMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &dep);
}

template <typename Record>
[[nodiscard]] std::expected<void, core::Error> submit_blocking(const rhi::Device& device,
                                                               Record&& record) {
    VkCommandPool pool = VK_NULL_HANDLE;
    VkCommandPoolCreateInfo pi{};
    pi.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pi.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    pi.queueFamilyIndex = device.queue_families().graphics;
    if (vkCreateCommandPool(device.handle(), &pi, nullptr, &pool) != VK_SUCCESS) {
        return fail("dynamic ibl: vkCreateCommandPool failed");
    }
    VkCommandBufferAllocateInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    ai.commandPool = pool;
    ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    ai.commandBufferCount = 1;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    vkAllocateCommandBuffers(device.handle(), &ai, &cmd);
    VkCommandBufferBeginInfo bi{};
    bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(cmd, &bi);
    record(cmd);
    vkEndCommandBuffer(cmd);

    VkCommandBufferSubmitInfo ci{};
    ci.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO;
    ci.commandBuffer = cmd;
    VkSubmitInfo2 si{};
    si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2;
    si.commandBufferInfoCount = 1;
    si.pCommandBufferInfos = &ci;
    auto done = rhi::submit_and_wait_idle(device.graphics_queue(), si, "dynamic ibl");
    vkDestroyCommandPool(device.handle(), pool, nullptr);
    return done;
}

[[nodiscard]] std::uint32_t groups(std::uint32_t n) { return (n + 7) / 8; }

constexpr VkImageLayout kGen = VK_IMAGE_LAYOUT_GENERAL;
constexpr VkImageLayout kRo  = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

// The probe sets are sampled by the lighting compute pass and the transparent
// fragment pass — both must be in the src scope when a set leaves READ_ONLY.
constexpr VkPipelineStageFlags2 kSampleStages =
    VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;

} // namespace

DynamicIbl::DynamicIbl() = default;
DynamicIbl::~DynamicIbl() = default;
DynamicIbl::DynamicIbl(DynamicIbl&&) noexcept = default;
DynamicIbl& DynamicIbl::operator=(DynamicIbl&&) noexcept = default;

std::expected<DynamicIbl, core::Error>
DynamicIbl::create(const rhi::Device& device, rhi::GpuAllocator& allocator,
                   rhi::PipelineCache& cache, const std::string& cooked_shader_dir,
                   const IblCycleParams& initial, const IblCycleShape& shape) {
    DynamicIbl out;
    if (shape.env_phases == 0 || k_ibl_env_blocks % shape.env_phases != 0) {
        return fail("dynamic ibl: env_phases must divide the env cube's blocks");
    }
    out.schedule_ = make_ibl_schedule(shape.slice_samples);
    out.env_phases_ = shape.env_phases;
    out.device_ = &device;
    out.allocator_ = &allocator;
    const VkDevice dev = device.handle();

    out.db_fns_ = rhi::DescriptorBufferFunctions::load(dev);
    if (!out.db_fns_.valid()) return fail("dynamic ibl: descriptor buffer functions unavailable");

    auto kernels = detail::IblKernels::create(device, out.db_fns_, cache, cooked_shader_dir,
                                              sizeof(BakeParams), sizeof(IrradianceParams),
                                              sizeof(PrefilterParams), sizeof(LutParams));
    if (!kernels) return std::unexpected(kernels.error());
    out.kernels_ = std::make_unique<detail::IblKernels>(std::move(*kernels));

    auto samp = rhi::create_sampler(dev, rhi::SamplerAddress::clamp_to_edge, prefilter_mip_count);
    if (!samp) return std::unexpected(samp.error());
    out.sampler_ = std::move(*samp);

    // --- images ---------------------------------------------------------------
    constexpr VkImageUsageFlags map_usage =
        VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    constexpr VkImageCreateFlags cube_flags = VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT;

    auto env = allocator.create_image(kCubeFormat, {kEnvSize, kEnvSize}, map_usage, 1, 6,
                                      cube_flags);
    if (!env) return std::unexpected(env.error());
    out.env_ = std::move(*env);
    auto env_cube = rhi::create_image_view(dev, out.env_.handle(), kCubeFormat,
                                           VK_IMAGE_ASPECT_COLOR_BIT, 1, VK_IMAGE_VIEW_TYPE_CUBE,
                                           0, 0, 6);
    auto env_store = rhi::create_image_view(dev, out.env_.handle(), kCubeFormat,
                                            VK_IMAGE_ASPECT_COLOR_BIT, 1,
                                            VK_IMAGE_VIEW_TYPE_2D_ARRAY, 0, 0, 6);
    if (!env_cube || !env_store) return fail("dynamic ibl: env view creation failed");
    out.env_cube_ = std::move(*env_cube);
    out.env_store_ = std::move(*env_store);

    auto brdf = allocator.create_image(kCubeFormat, {kBrdfSize, kBrdfSize}, map_usage);
    if (!brdf) return std::unexpected(brdf.error());
    out.brdf_lut_ = std::move(*brdf);
    auto brdf_view = rhi::create_image_view(dev, out.brdf_lut_.handle(), kCubeFormat);
    if (!brdf_view) return std::unexpected(brdf_view.error());
    out.brdf_view_ = std::move(*brdf_view);

    auto fb = allocator.create_image(kCubeFormat, {1, 1},
                                     VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    if (!fb) return std::unexpected(fb.error());
    out.fallback_lut_ = std::move(*fb);
    auto fb_view = rhi::create_image_view(dev, out.fallback_lut_.handle(), kCubeFormat);
    if (!fb_view) return std::unexpected(fb_view.error());
    out.fallback_view_ = std::move(*fb_view);
    auto fb_volume = allocator.create_image_3d(
        kCubeFormat, {1, 1, 1}, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    if (!fb_volume) return std::unexpected(fb_volume.error());
    out.fallback_volume_ = std::move(*fb_volume);
    auto fb_volume_view = rhi::create_image_view(dev, out.fallback_volume_.handle(), kCubeFormat,
                                                 VK_IMAGE_ASPECT_COLOR_BIT, 1,
                                                 VK_IMAGE_VIEW_TYPE_3D);
    if (!fb_volume_view) return std::unexpected(fb_volume_view.error());
    out.fallback_volume_view_ = std::move(*fb_volume_view);
    for (rhi::GpuBuffer& b : out.layer_buffers_) {
        auto buf = allocator.create_buffer(
            sizeof(CloudLayerGpu),
            VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
            VMA_MEMORY_USAGE_AUTO,
            VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                VMA_ALLOCATION_CREATE_MAPPED_BIT);
        if (!buf) return std::unexpected(buf.error());
        b = std::move(*buf);
        std::memset(b.mapped(), 0, sizeof(CloudLayerGpu));
        if (auto f = b.flush(); !f) return std::unexpected(f.error());
    }

    for (ProbeSet& set : out.sets_) {
        auto irr = allocator.create_image(kCubeFormat, {kIrradianceSize, kIrradianceSize},
                                          map_usage, 1, 6, cube_flags);
        if (!irr) return std::unexpected(irr.error());
        set.irradiance = std::move(*irr);
        auto pre = allocator.create_image(kCubeFormat, {kPrefilterSize, kPrefilterSize}, map_usage,
                                          prefilter_mip_count, 6, cube_flags);
        if (!pre) return std::unexpected(pre.error());
        set.prefiltered = std::move(*pre);

        auto irr_cube = rhi::create_image_view(dev, set.irradiance.handle(), kCubeFormat,
                                               VK_IMAGE_ASPECT_COLOR_BIT, 1,
                                               VK_IMAGE_VIEW_TYPE_CUBE, 0, 0, 6);
        auto pre_cube = rhi::create_image_view(dev, set.prefiltered.handle(), kCubeFormat,
                                               VK_IMAGE_ASPECT_COLOR_BIT, prefilter_mip_count,
                                               VK_IMAGE_VIEW_TYPE_CUBE, 0, 0, 6);
        auto irr_store = rhi::create_image_view(dev, set.irradiance.handle(), kCubeFormat,
                                                VK_IMAGE_ASPECT_COLOR_BIT, 1,
                                                VK_IMAGE_VIEW_TYPE_2D_ARRAY, 0, 0, 6);
        if (!irr_cube || !pre_cube || !irr_store) {
            return fail("dynamic ibl: probe view creation failed");
        }
        set.irr_cube = std::move(*irr_cube);
        set.pre_cube = std::move(*pre_cube);
        set.irr_store = std::move(*irr_store);
        set.pre_store.clear();
        set.pre_store.reserve(prefilter_mip_count);
        for (std::uint32_t mip = 0; mip < prefilter_mip_count; ++mip) {
            auto v = rhi::create_image_view(dev, set.prefiltered.handle(), kCubeFormat,
                                            VK_IMAGE_ASPECT_COLOR_BIT, 1,
                                            VK_IMAGE_VIEW_TYPE_2D_ARRAY, mip, 0, 6);
            if (!v) return fail("dynamic ibl: prefilter mip view failed");
            set.pre_store.push_back(std::move(*v));
        }
    }

    // --- one-time init: steady-state layouts + static BRDF LUT + fallback -----
    const detail::IblKernels& k = *out.kernels_;
    auto lut_db = rhi::DescriptorBuffer::create(device, allocator, out.db_fns_, k.lut.layout);
    if (!lut_db) return std::unexpected(lut_db.error());
    lut_db->write_storage_image(k.lut_slot(detail::ibl_lut_out), out.brdf_view_.handle(), kGen);

    const VkImage env_img = out.env_.handle();
    const VkImage brdf_img = out.brdf_lut_.handle();
    const VkImage fb_img = out.fallback_lut_.handle();
    const VkImage fb_volume_img = out.fallback_volume_.handle();
    auto init = submit_blocking(device, [&](VkCommandBuffer cmd) {
        constexpr auto top = VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
        constexpr auto cs = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        constexpr auto w = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        constexpr auto r = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;

        // Fallback: clear to black, leave sampled.
        VkClearColorValue black{};
        transition(cmd, fb_img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                   top, 0, VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
        VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdClearColorImage(cmd, fb_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &range);
        transition(cmd, fb_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, kRo,
                   VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, cs, r);
        transition(cmd, fb_volume_img, VK_IMAGE_LAYOUT_UNDEFINED,
                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, top, 0, VK_PIPELINE_STAGE_2_CLEAR_BIT,
                   VK_ACCESS_2_TRANSFER_WRITE_BIT);
        vkCmdClearColorImage(cmd, fb_volume_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1,
                             &range);
        transition(cmd, fb_volume_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, kRo,
                   VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, cs, r);

        // env lives in GENERAL; the probe sets idle in READ_ONLY.
        transition(cmd, env_img, VK_IMAGE_LAYOUT_UNDEFINED, kGen, top, 0, cs, w, 1, 6);
        for (const ProbeSet& set : out.sets_) {
            transition(cmd, set.irradiance.handle(), VK_IMAGE_LAYOUT_UNDEFINED, kRo, top, 0,
                       kSampleStages, r, 1, 6);
            transition(cmd, set.prefiltered.handle(), VK_IMAGE_LAYOUT_UNDEFINED, kRo, top, 0,
                       kSampleStages, r, prefilter_mip_count, 6);
        }

        // Static BRDF LUT (sun-independent, shared by both sets).
        transition(cmd, brdf_img, VK_IMAGE_LAYOUT_UNDEFINED, kGen, top, 0, cs, w);
        LutParams lp{};
        lp.size = kBrdfSize;
        k.lut.dispatch(cmd, *lut_db, &lp, groups(kBrdfSize), groups(kBrdfSize), 1);
        transition(cmd, brdf_img, kGen, kRo, cs, w, kSampleStages, r);
    });
    if (!init) return std::unexpected(init.error());

    // --- initial blocking cycle so views() is complete from frame one ---------
    out.cycle_params_ = initial;
    out.prev_frame_params_ = initial;
    out.has_prev_frame_ = true;
    out.last_cycle_start_s_ = initial.clouds.time_s;
    if (auto w = out.write_layer(initial); !w) return std::unexpected(w.error());
    if (auto baked = out.bake_blocking(initial, /*back=*/1); !baked) {
        return std::unexpected(baked.error());
    }
    out.front_ = 1; // the cycle wrote set 1; set 0 becomes the first runtime back set

    return out;
}

std::expected<std::vector<rhi::DescriptorBuffer>, core::Error>
DynamicIbl::make_whole_bake_dbs(const IblCycleParams& params, std::uint32_t back) {
    std::vector<rhi::DescriptorBuffer> dbs;
    dbs.reserve(steps_in_cycle());
    for (std::uint32_t step = 0; step < steps_in_cycle(); ++step) {
        auto db = make_step_db(step, back, params);
        if (!db) return std::unexpected(db.error());
        dbs.push_back(std::move(*db));
    }
    return dbs;
}

void DynamicIbl::record_whole_bake(VkCommandBuffer cmd, std::uint32_t back,
                                   const IblCycleParams& params,
                                   std::vector<rhi::DescriptorBuffer>& dbs) {
    constexpr auto cs = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    constexpr auto w = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    constexpr auto r = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
    // A cycle abandoned mid-way left its back maps open (GENERAL): put them
    // back to the layout the full bake starts from.
    if (irr_open_) {
        transition(cmd, sets_[back].irradiance.handle(), kGen, kRo, cs, w, kSampleStages, r, 1, 6);
        irr_open_ = false;
    }
    if (pre_open_) {
        transition(cmd, sets_[back].prefiltered.handle(), kGen, kRo, cs, w, kSampleStages, r,
                   prefilter_mip_count, 6);
        pre_open_ = false;
    }
    for (std::uint32_t step = 0; step < steps_in_cycle(); ++step) {
        record_step(cmd, step, back, params, dbs[step]);
    }
}

std::expected<void, core::Error> DynamicIbl::bake_blocking(const IblCycleParams& params,
                                                           std::uint32_t back) {
    auto dbs = make_whole_bake_dbs(params, back);
    if (!dbs) return std::unexpected(dbs.error());
    return submit_blocking(*device_, [&](VkCommandBuffer cmd) {
        record_whole_bake(cmd, back, params, *dbs);
    });
}

bool ibl_sky_jumped(const IblCycleParams& before, const IblCycleParams& now) {
    const float cos_limit = std::cos(glm::radians(k_ibl_jump_sun_degrees));
    if (glm::dot(glm::normalize(before.sun_to), glm::normalize(now.sun_to)) < cos_limit) return true;
    if (probe_clouds(before) != probe_clouds(now)) return true;
    if (before.skyview != now.skyview || before.transmittance != now.transmittance) return true;
    if (!probe_clouds(now)) return false;
    // The cloud layer's values (not its drift offsets): a relative change past
    // the limit in one frame is a snap, a weather blend moves them a little.
    const auto changed = [](const glm::vec4& a, const glm::vec4& b) {
        for (int i = 0; i < 4; ++i) {
            const float scale = std::max({std::abs(a[i]), std::abs(b[i]), 0.05F});
            if (std::abs(a[i] - b[i]) > k_ibl_jump_layer_change * scale) return true;
        }
        return false;
    };
    const CloudLayerGpu& a = before.layer;
    const CloudLayerGpu& b = now.layer;
    return changed(a.shell, b.shell) || changed(a.medium, b.medium) || changed(a.cirrus, b.cirrus);
}

IblViewSet DynamicIbl::views() const {
    const ProbeSet& set = sets_[front_];
    return {set.irr_cube.handle(), set.pre_cube.handle(), brdf_view_.handle(), sampler_.handle()};
}

std::expected<rhi::DescriptorBuffer, core::Error>
DynamicIbl::make_step_db(std::uint32_t step, std::uint32_t back_index,
                         const IblCycleParams& params) {
    const ProbeSet& back = sets_[back_index];
    const detail::IblKernels& k = *kernels_;
    const bool irradiance_step =
        step >= env_phases_ && schedule_[step - env_phases_].kind == IblConvKind::irradiance;
    const detail::ComputeKernel& kernel =
        step < env_phases_ ? k.env : (irradiance_step ? k.irradiance : k.prefilter);
    auto db = rhi::DescriptorBuffer::create(*device_, *allocator_, db_fns_, kernel.layout);
    if (!db) return std::unexpected(db.error());
    if (step < env_phases_) {
        const bool atmos =
            params.skyview != VK_NULL_HANDLE && params.transmittance != VK_NULL_HANDLE;
        const auto slot = [&](detail::IblEnvSlot s) { return k.env_slot(s); };
        db->write_storage_image(slot(detail::ibl_env_out), env_store_.handle(), kGen);
        db->write_sampled_image(slot(detail::ibl_env_skyview),
                                atmos ? params.skyview : fallback_view_.handle(), kRo);
        db->write_sampled_image(slot(detail::ibl_env_transmittance),
                                atmos ? params.transmittance : fallback_view_.handle(), kRo);
        db->write_sampler(slot(detail::ibl_env_sampler), sampler_.handle());
        const rhi::GpuBuffer& layer = layer_buffers_[cycle_ % 2];
        db->write_uniform_buffer(slot(detail::ibl_env_layer),
                                 rhi::buffer_device_address(device_->handle(), layer),
                                 sizeof(CloudLayerGpu));
        const bool clouds = probe_clouds(params);
        db->write_sampled_image(slot(detail::ibl_env_base),
                                clouds ? params.noise->base_view()
                                       : fallback_volume_view_.handle(),
                                kRo);
        db->write_sampled_image(slot(detail::ibl_env_detail),
                                clouds ? params.noise->detail_view()
                                       : fallback_volume_view_.handle(),
                                kRo);
        db->write_sampled_image(slot(detail::ibl_env_curl),
                                clouds ? params.noise->curl_view() : fallback_view_.handle(), kRo);
        db->write_sampled_image(slot(detail::ibl_env_weather),
                                clouds ? params.noise->weather_view() : fallback_view_.handle(),
                                kRo);
        db->write_sampler(slot(detail::ibl_env_noise_sampler),
                          clouds ? params.noise->sampler() : sampler_.handle());
    } else {
        const IblConvStep& conv = schedule_[step - env_phases_];
        const auto slot = [&](detail::IblConvSlot s) {
            return irradiance_step ? k.irradiance_slot(s) : k.prefilter_slot(s);
        };
        db->write_sampled_image(slot(detail::ibl_conv_env), env_cube_.handle(),
                                kGen); // env stays GENERAL
        db->write_sampler(slot(detail::ibl_conv_sampler), sampler_.handle());
        const VkImageView target = irradiance_step ? back.irr_store.handle()
                                                   : back.pre_store[conv.mip].handle();
        db->write_storage_image(slot(detail::ibl_conv_out), target, kGen);
    }
    return db;
}

void DynamicIbl::record_step(VkCommandBuffer cmd, std::uint32_t step, std::uint32_t back_index,
                             const IblCycleParams& params, rhi::DescriptorBuffer& db) {
    constexpr auto cs = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    constexpr auto w = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    constexpr auto r = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
    const ProbeSet& back = sets_[back_index];

    if (step < env_phases_) {
        if (step == 0) {
            // env: last cycle's convolution reads (or init) -> this cycle's writes.
            transition(cmd, env_.handle(), kGen, kGen, cs, r | w, cs, w, 1, 6);
        } else {
            // Every later env step reads the cycle's exponent back from texel
            // (0, 0, 0), which step 0 wrote (ibl_bake_env.slang): its write
            // must be visible first. The initial bake records all steps in
            // one command buffer and each frame's step is a graph pass that
            // declares nothing, so this barrier is the only ordering. Without
            // it an NVIDIA L4 baked the night with a stale (daytime, ~0)
            // exponent (#388); lavapipe runs the dispatches serially.
            transition(cmd, env_.handle(), kGen, kGen, cs, w, cs,
                       VK_ACCESS_2_SHADER_STORAGE_READ_BIT | w, 1, 6);
        }
        const bool atmos =
            params.skyview != VK_NULL_HANDLE && params.transmittance != VK_NULL_HANDLE;
        BakeParams bp{};
        bp.sun_dir = glm::vec4(glm::normalize(params.sun_to), atmos ? 1.0F : 0.0F);
        bp.cloud_a = glm::vec4(probe_clouds(params) && atmos
                                   ? static_cast<float>(std::clamp(params.clouds.march_steps, 8, 96))
                                   : 0.0F,
                               params.skyview_radius_km, 0.0F, 0.0F);
        bp.face_size = kEnvSize;
        // Interleaved blocks: cloud_b = (steps in the cycle, this step).
        bp.cloud_b = glm::vec4(static_cast<float>(env_phases_), static_cast<float>(step), 0.0F, 0.0F);
        kernels_->env.dispatch(cmd, db, &bp, k_ibl_env_blocks / env_phases_, 1, 1);
        return;
    }

    const std::span<const IblConvStep> schedule = schedule_;
    const std::uint32_t index = step - env_phases_;
    const IblConvStep& conv = schedule[index];
    const bool first_of_kind = index == 0 || schedule[index - 1].kind != conv.kind;
    const bool last_of_kind =
        index + 1 == schedule.size() || schedule[index + 1].kind != conv.kind;

    if (conv.kind == IblConvKind::irradiance) {
        if (first_of_kind) {
            // env: face writes -> convolution reads. The back irradiance
            // leaves READ_ONLY; prior-frame samples of it (it was the front
            // two cycles ago) are in the src scope.
            transition(cmd, env_.handle(), kGen, kGen, cs, w, cs, r, 1, 6);
            transition(cmd, back.irradiance.handle(), kRo, kGen, kSampleStages, r, cs, w, 1, 6);
            irr_open_ = true;
        }
        IrradianceParams ip{};
        ip.face_size = kIrradianceSize;
        ip.face_offset = conv.face_first;
        kernels_->irradiance.dispatch(cmd, db, &ip, groups(kIrradianceSize),
                                      groups(kIrradianceSize), conv.face_count);
        if (last_of_kind) {
            transition(cmd, back.irradiance.handle(), kGen, kRo, cs, w, kSampleStages, r, 1, 6);
            irr_open_ = false;
        }
        return;
    }

    // Prefilter: the slices of a mip write disjoint faces and each mip its
    // own level, so only the first step opens the set and the last closes it.
    if (first_of_kind) {
        transition(cmd, back.prefiltered.handle(), kRo, kGen, kSampleStages, r, cs, w,
                   prefilter_mip_count, 6);
        pre_open_ = true;
    }
    PrefilterParams pp{};
    pp.roughness = static_cast<float>(conv.mip) / static_cast<float>(prefilter_mip_count - 1);
    pp.mip_size = kPrefilterSize >> conv.mip;
    pp.face_offset = conv.face_first;
    kernels_->prefilter.dispatch(cmd, db, &pp, groups(pp.mip_size), groups(pp.mip_size),
                                 conv.face_count);
    if (last_of_kind) {
        transition(cmd, back.prefiltered.handle(), kGen, kRo, cs, w, kSampleStages, r,
                   prefilter_mip_count, 6);
        pre_open_ = false;
    }
}

std::expected<void, core::Error> DynamicIbl::add_step_to_graph(rhi::RenderGraph& graph,
                                                               const IblCycleParams& params) {
    // A sky that jumped (a weather or season set at load or snapped, clouds
    // toggled, the LUTs replaced): bake the whole cycle now, whatever cycle is
    // under way, so this frame's lookups light with the new sky (#673).
    const bool jumped = (has_prev_frame_ && ibl_sky_jumped(prev_frame_params_, params));
    prev_frame_params_ = params;
    has_prev_frame_ = true;
    if (jumped) {
        ++cycle_;
        if (auto w = write_layer(params); !w) return std::unexpected(w.error());
        cycle_params_ = params;
        last_cycle_start_s_ = params.clouds.time_s;
        const std::uint32_t back = front_ ^ 1U;
        // Recorded into this frame's graph, not submitted on the spot: the sky
        // LUTs this reads are rendered by passes declared earlier in the same
        // graph (on the first frame after a load they are not yet drawn).
        auto dbs = make_whole_bake_dbs(params, back);
        if (!dbs) return std::unexpected(dbs.error());
        jump_ring_ = (jump_ring_ + 1) % jump_dbs_.size();
        jump_dbs_[jump_ring_] = std::move(*dbs);
        auto pass = graph.add_pass("ibl_bake_whole", rhi::PassType::compute);
        pass.execute([this, back, slot = jump_ring_, p = params](rhi::PassContext& ctx) {
            record_whole_bake(ctx.cmd(), back, p, jump_dbs_[slot]);
        });
        front_ = back; // this frame's consumers pick up the freshly baked set
        step_ = 0;
        return {};
    }
    if (step_ == 0) {
        // Between cycles: only start a new one when the inputs changed (sun or
        // cloud settings) or the clouds have drifted long enough to warrant a
        // refresh. Everything else leaves the probe idle — no GPU cost.
        const CloudSettings& a = params.clouds;
        const CloudSettings& b = cycle_params_.clouds;
        const bool sun_moved =
            glm::dot(glm::normalize(params.sun_to), glm::normalize(cycle_params_.sun_to)) <
            0.99999F;
        const bool clouds_edited = a.enabled != b.enabled ||
                                   probe_clouds(params) != probe_clouds(cycle_params_) ||
                                   layer_edited(params.layer, cycle_params_.layer);
        const bool atmos_changed = params.skyview != cycle_params_.skyview ||
                                   params.transmittance != cycle_params_.transmittance;
        const glm::vec2 moved = glm::vec2(params.layer.offset) - glm::vec2(cycle_params_.layer.offset);
        const bool drift_due =
            probe_clouds(params) &&
            (glm::length(moved) >= kDriftRefreshKm ||
             (a.wind_speed > 0.0F && a.time_s - last_cycle_start_s_ >= kDriftRefreshSeconds));
        if (!(sun_moved || clouds_edited || atmos_changed || drift_due)) {
            return {};
        }
        ++cycle_;
        if (auto w = write_layer(params); !w) return std::unexpected(w.error());
        cycle_params_ = params; // latch for face consistency
        last_cycle_start_s_ = a.time_s;
    }
    const std::uint32_t step = step_;
    const std::uint32_t back = front_ ^ 1U; // latched: front_ flips below, the
                                            // lambda runs after that

    auto db = make_step_db(step, back, cycle_params_);
    if (!db) return std::unexpected(db.error());
    ring_ = (ring_ + 1) % db_ring_.size();
    db_ring_[ring_] = std::move(*db);

    auto pass = graph.add_pass("ibl_step", rhi::PassType::compute);
    pass.execute([this, step, back, slot = ring_, p = cycle_params_](rhi::PassContext& ctx) {
        record_step(ctx.cmd(), step, back, p, db_ring_[slot]);
    });

    if (++step_ == steps_in_cycle()) {
        step_ = 0;
        front_ ^= 1U; // this frame's consumers pick up the freshly completed set
    }
    return {};
}

std::uint32_t DynamicIbl::cycle_step_count() {
    return k_ibl_env_phases + static_cast<std::uint32_t>(ibl_convolution_schedule().size());
}

std::uint32_t DynamicIbl::steps_in_cycle() const {
    return env_phases_ + static_cast<std::uint32_t>(schedule_.size());
}

std::expected<void, core::Error> DynamicIbl::write_layer(const IblCycleParams& params) {
    rhi::GpuBuffer& buffer = layer_buffers_[cycle_ % 2];
    CloudLayerGpu layer = params.layer;
    if (!probe_clouds(params)) layer = CloudLayerGpu{};
    std::memcpy(buffer.mapped(), &layer, sizeof(layer));
    return buffer.flush(0, sizeof(layer));
}

} // namespace engine::renderer
