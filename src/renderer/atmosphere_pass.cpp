#include "engine/renderer/atmosphere_pass.hpp"

#include "atmosphere_ambient_readback.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <utility>

#include "engine/rhi/device.hpp"
#include "engine/rhi/pipeline_cache.hpp"
#include "engine/rhi/queue_submit.hpp"
#include "post_stage.hpp"

namespace engine::renderer {

namespace {

[[nodiscard]] std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{std::move(what)});
}

constexpr VkShaderStageFlags kComputeStage = VK_SHADER_STAGE_COMPUTE_BIT;
constexpr VkFormat kLutFormat = VK_FORMAT_R16G16B16A16_SFLOAT;

constexpr std::uint32_t kTransmittanceW = AtmospherePass::transmittance_extent.width;
constexpr std::uint32_t kTransmittanceH = AtmospherePass::transmittance_extent.height;
constexpr std::uint32_t kMultiScatterSize = AtmospherePass::multiscatter_extent.width;
constexpr std::uint32_t kSkyViewW = AtmospherePass::skyview_extent.width;
constexpr std::uint32_t kSkyViewH = AtmospherePass::skyview_extent.height;

constexpr VkFormat kIrradianceFormat = VK_FORMAT_R32G32B32A32_SFLOAT;
// lib/atmosphere.slang SKY_IRRADIANCE_TEXELS.
constexpr std::uint32_t kIrradianceW = AtmospherePass::sky_irradiance_extent.width;

// Mirrors PushConstants in atmos_skyview.slang (112 bytes).
struct SkyViewPush {
    glm::vec4           sun_direction{0.0F};  // xyz toward the sun, w relative irradiance
    glm::vec4           moon_direction{0.0F}; // xyz toward the Moon, w relative irradiance
    glm::vec4           night{0.0F};          // x night-sky floor (relative), y view radius (km)
    AtmosphereMediumGpu medium{};
};
static_assert(sizeof(SkyViewPush) == 112, "must match atmos_skyview.slang");

// Mirrors the medium push of atmos_transmittance / atmos_multiscatter /
// atmos_sky_irradiance.slang.
struct MediumPush {
    AtmosphereMediumGpu medium{};
};
static_assert(sizeof(MediumPush) == 64, "must match the static LUT shaders");

// A camera move smaller than this keeps the sky view (km).
constexpr float k_skyview_radius_epsilon_km = 0.005F;

// Every stage that samples the LUTs: compute (sky view, AP, fog, clouds),
// fragment (sky, transparents) and vertex (particles' media, R27.4).
constexpr VkPipelineStageFlags2 k_sample_stages = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT |
                                                  VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT |
                                                  VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;

// The static LUTs depend on the medium's coefficients and scale heights, not
// on the Mie phase g (transmittance has no phase; the multiple-scattering
// LUT is isotropic): a g change refreshes only the sky view.
[[nodiscard]] bool same_static_medium(const AtmosphereMediumGpu& a, const AtmosphereMediumGpu& b) {
    return a.rayleigh == b.rayleigh && glm::vec3(a.mie) == glm::vec3(b.mie) && a.ozone == b.ozone &&
           a.ground == b.ground; // the multiple-scattering LUT's ground bounce
}

[[nodiscard]] float finite_nonneg(float v) { return std::isfinite(v) ? std::max(v, 0.0F) : 0.0F; }

[[nodiscard]] SkyViewPush make_push(const glm::vec3& sun, const SkyLights& lights,
                                    const AtmosphereView& view) {
    SkyViewPush push{};
    push.sun_direction = glm::vec4(sun, finite_nonneg(lights.sun_irradiance));
    glm::vec3 moon = lights.moon_direction;
    const float len = glm::length(moon);
    moon = std::isfinite(len) && len > 1e-6F ? moon / len : glm::vec3(0.0F, -1.0F, 0.0F);
    push.moon_direction = glm::vec4(moon, finite_nonneg(lights.moon_irradiance));
    push.night = glm::vec4(finite_nonneg(lights.night_irradiance), view.camera_radius_km, 0.0F,
                           0.0F);
    push.medium = view.medium;
    return push;
}

// Each LUT kernel's resources, bound by name (slots from the shader's
// reflection, CLAUDE.md); each enum indexes its table and slot array.
enum TransmittanceSlot : std::size_t { t_out, t_count };
constexpr std::array<rhi::BindingRequest, t_count> kTransmittanceResources{{
    {"g_out", VK_DESCRIPTOR_TYPE_STORAGE_IMAGE},
}};
enum MultiscatterSlot : std::size_t { m_transmittance, m_samp, m_out, m_count };
constexpr std::array<rhi::BindingRequest, m_count> kMultiscatterResources{{
    {"g_transmittance", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_samp", VK_DESCRIPTOR_TYPE_SAMPLER},
    {"g_out", VK_DESCRIPTOR_TYPE_STORAGE_IMAGE},
}};
// Sky irradiance: transmittance, multiple scattering, sampler, output.
enum IrradianceSlot : std::size_t { i_transmittance, i_multiscatter, i_samp, i_out, i_count };
constexpr std::array<rhi::BindingRequest, i_count> kIrradianceResources{{
    {"g_transmittance", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_multiscatter", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_samp", VK_DESCRIPTOR_TYPE_SAMPLER},
    {"g_out", VK_DESCRIPTOR_TYPE_STORAGE_IMAGE},
}};
// Sky view: the same, plus the sky irradiance LUT (ground lighting).
enum SkyViewSlot : std::size_t {
    v_transmittance, v_multiscatter, v_samp, v_out, v_sky_irradiance, v_count
};
constexpr std::array<rhi::BindingRequest, v_count> kSkyViewResources{{
    {"g_transmittance", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_multiscatter", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_samp", VK_DESCRIPTOR_TYPE_SAMPLER},
    {"g_out", VK_DESCRIPTOR_TYPE_STORAGE_IMAGE},
    {"g_sky_irradiance", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
}};

void transition(VkCommandBuffer cmd, VkImage image, VkImageLayout old_layout,
                VkImageLayout new_layout, VkPipelineStageFlags2 src_stage,
                VkAccessFlags2 src_access, VkPipelineStageFlags2 dst_stage,
                VkAccessFlags2 dst_access) {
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
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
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
        return fail("atmosphere: vkCreateCommandPool failed");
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
    auto done = rhi::submit_and_wait_idle(device.graphics_queue(), si, "atmosphere");
    vkDestroyCommandPool(device.handle(), pool, nullptr);
    return done;
}

} // namespace

AtmospherePass::AtmospherePass() = default;
AtmospherePass::AtmospherePass(AtmospherePass&&) noexcept = default;
AtmospherePass& AtmospherePass::operator=(AtmospherePass&&) noexcept = default;
AtmospherePass::~AtmospherePass() = default;

std::expected<AtmospherePass, core::Error>
AtmospherePass::create(const rhi::Device& device, rhi::GpuAllocator& allocator,
                       rhi::PipelineCache& cache, const std::string& cooked_shader_dir,
                       const AtmosphereMediumGpu& medium) {
    AtmospherePass out;
    out.device_ = &device;
    out.allocator_ = &allocator;

    out.db_fns_ = rhi::DescriptorBufferFunctions::load(device.handle());
    if (!out.db_fns_.valid()) {
        return fail("atmosphere: descriptor buffer functions unavailable");
    }

    // Builds a kernel's layout and pipeline from its reflection and records
    // its slots.
    const auto stage = [&](const char* name, std::span<const rhi::BindingRequest> resources,
                           std::uint32_t push_size, std::span<std::uint32_t> slots)
        -> std::expected<post::ComputeStage, core::Error> {
        auto built = post::make_compute_stage(device, out.db_fns_, cache, cooked_shader_dir, name,
                                              resources, push_size);
        if (!built) return fail("atmosphere: " + built.error().message);
        std::copy_n(built->slots.begin(), slots.size(), slots.begin());
        return built;
    };
    auto trans = stage("atmos_transmittance", kTransmittanceResources, sizeof(MediumPush),
                       out.transmittance_slots_);
    if (!trans) return std::unexpected(trans.error());
    auto ms = stage("atmos_multiscatter", kMultiscatterResources, sizeof(MediumPush),
                    out.multiscatter_slots_);
    if (!ms) return std::unexpected(ms.error());
    auto irr = stage("atmos_sky_irradiance", kIrradianceResources, sizeof(MediumPush),
                     out.sky_irradiance_slots_);
    if (!irr) return std::unexpected(irr.error());
    auto sky = stage("atmos_skyview", kSkyViewResources, sizeof(SkyViewPush), out.skyview_slots_);
    if (!sky) return std::unexpected(sky.error());
    static_assert(std::tuple_size_v<decltype(out.transmittance_slots_)> == t_count);
    static_assert(std::tuple_size_v<decltype(out.multiscatter_slots_)> == m_count);
    static_assert(std::tuple_size_v<decltype(out.sky_irradiance_slots_)> == i_count);
    static_assert(std::tuple_size_v<decltype(out.skyview_slots_)> == v_count);

    constexpr VkImageUsageFlags lut_usage = VK_IMAGE_USAGE_STORAGE_BIT |
                                            VK_IMAGE_USAGE_SAMPLED_BIT |
                                            VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    auto trans_img =
        allocator.create_image(kLutFormat, {kTransmittanceW, kTransmittanceH}, lut_usage);
    if (!trans_img) return std::unexpected(trans_img.error());
    auto ms_img =
        allocator.create_image(kLutFormat, {kMultiScatterSize, kMultiScatterSize}, lut_usage);
    if (!ms_img) return std::unexpected(ms_img.error());
    auto sky_img = allocator.create_image(kLutFormat, {kSkyViewW, kSkyViewH}, lut_usage);
    if (!sky_img) return std::unexpected(sky_img.error());
    auto irr_img = allocator.create_image(kIrradianceFormat, {kIrradianceW, 1}, lut_usage);
    if (!irr_img) return std::unexpected(irr_img.error());
    out.sky_irradiance_ = std::move(*irr_img);
    out.transmittance_ = std::move(*trans_img);
    out.multiscatter_ = std::move(*ms_img);
    out.skyview_ = std::move(*sky_img);

    const VkDevice dev = device.handle();
    auto tv = rhi::create_image_view(dev, out.transmittance_.handle(), kLutFormat);
    if (!tv) return std::unexpected(tv.error());
    out.transmittance_view_ = std::move(*tv);
    auto mv = rhi::create_image_view(dev, out.multiscatter_.handle(), kLutFormat);
    if (!mv) return std::unexpected(mv.error());
    out.multiscatter_view_ = std::move(*mv);
    auto iv = rhi::create_image_view(dev, out.sky_irradiance_.handle(), kIrradianceFormat);
    if (!iv) return std::unexpected(iv.error());
    out.sky_irradiance_view_ = std::move(*iv);
    auto sv = rhi::create_image_view(dev, out.skyview_.handle(), kLutFormat);
    if (!sv) return std::unexpected(sv.error());
    out.skyview_view_ = std::move(*sv);

    auto sampler = rhi::create_sampler(dev, rhi::SamplerAddress::clamp_to_edge);
    if (!sampler) return std::unexpected(sampler.error());
    out.sampler_ = std::move(*sampler);

    out.transmittance_layout_ = std::move(trans->layout);
    out.transmittance_pipeline_ = std::move(trans->pipeline);
    out.multiscatter_layout_ = std::move(ms->layout);
    out.multiscatter_pipeline_ = std::move(ms->pipeline);
    out.skyview_layout_ = std::move(sky->layout);
    out.skyview_pipeline_ = std::move(sky->pipeline);
    out.sky_irradiance_layout_ = std::move(irr->layout);
    out.sky_irradiance_pipeline_ = std::move(irr->pipeline);

    // Static LUTs: transmittance, then multiple scattering (reads it), then
    // the sky irradiance (reads both). The
    // descriptor buffers live only inside this scope — written, used in one
    // blocking submit, discarded — so the buffers never dangle when `out`
    // moves (DescriptorBuffer keeps pointers into its creator). Rebakes
    // (R27.4) use the members created by ensure_static_descriptors.
    auto trans_db =
        rhi::DescriptorBuffer::create(device, allocator, out.db_fns_, out.transmittance_layout_);
    if (!trans_db) return std::unexpected(trans_db.error());
    auto ms_db =
        rhi::DescriptorBuffer::create(device, allocator, out.db_fns_, out.multiscatter_layout_);
    if (!ms_db) return std::unexpected(ms_db.error());
    auto irr_db =
        rhi::DescriptorBuffer::create(device, allocator, out.db_fns_, out.sky_irradiance_layout_);
    if (!irr_db) return std::unexpected(irr_db.error());
    constexpr VkImageLayout gen = VK_IMAGE_LAYOUT_GENERAL;
    constexpr VkImageLayout ro = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    trans_db->write_storage_image(out.transmittance_slots_[t_out], out.transmittance_view_.handle(),
                                  gen);
    ms_db->write_sampled_image(out.multiscatter_slots_[m_transmittance],
                               out.transmittance_view_.handle(), ro);
    ms_db->write_sampler(out.multiscatter_slots_[m_samp], out.sampler_.handle());
    ms_db->write_storage_image(out.multiscatter_slots_[m_out], out.multiscatter_view_.handle(),
                               gen);
    irr_db->write_sampled_image(out.sky_irradiance_slots_[i_transmittance],
                                out.transmittance_view_.handle(), ro);
    irr_db->write_sampled_image(out.sky_irradiance_slots_[i_multiscatter],
                                out.multiscatter_view_.handle(), ro);
    irr_db->write_sampler(out.sky_irradiance_slots_[i_samp], out.sampler_.handle());
    irr_db->write_storage_image(out.sky_irradiance_slots_[i_out], out.sky_irradiance_view_.handle(),
                                gen);

    auto readback = AtmosphereAmbientReadback::create(allocator);
    if (!readback) return std::unexpected(readback.error());
    out.ambient_readback_ = std::make_unique<AtmosphereAmbientReadback>(std::move(*readback));
    out.ambient_readback_->request();

    const VkImage sky_image = out.skyview_.handle();
    auto baked = submit_blocking(device, [&](VkCommandBuffer cmd) {
        out.record_static_bake(cmd, *trans_db, *ms_db, *irr_db, medium, VK_IMAGE_LAYOUT_UNDEFINED);
        out.ambient_readback_->record(cmd, out.transmittance_.handle(),
                                      out.sky_irradiance_.handle());
        // The sky-view image starts in SHADER_READ_ONLY (black is fine until
        // the first ensure_skyview) so the lighting pass can always bind it.
        transition(cmd, sky_image, VK_IMAGE_LAYOUT_UNDEFINED, ro,
                   VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, 0,
                   VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    });
    if (!baked) return std::unexpected(baked.error());
    out.baked_medium_ = medium;
    out.take_completed_ambient(); // the blocking submit waited its fence
    return out;
}

void AtmospherePass::record_static_bake(VkCommandBuffer cmd, const rhi::DescriptorBuffer& trans_db,
                                        const rhi::DescriptorBuffer& ms_db,
                                        const rhi::DescriptorBuffer& irr_db,
                                        const AtmosphereMediumGpu& medium,
                                        VkImageLayout from) const {
    constexpr VkImageLayout gen = VK_IMAGE_LAYOUT_GENERAL;
    constexpr VkImageLayout ro = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    // From UNDEFINED at creation; from SHADER_READ_ONLY on a rebake, after
    // every earlier sample (any frame's lighting, sky, fog or AP pass).
    const bool first = from == VK_IMAGE_LAYOUT_UNDEFINED;
    const VkPipelineStageFlags2 src_stage =
        first ? VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT : k_sample_stages;
    const VkAccessFlags2 src_access = first ? 0 : VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
    const MediumPush push{medium};

    transition(cmd, transmittance_.handle(), from, gen, src_stage, src_access,
               VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, transmittance_pipeline_.handle());
    trans_db.bind(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, transmittance_pipeline_.layout(), 0);
    vkCmdPushConstants(cmd, transmittance_pipeline_.layout(), kComputeStage, 0, sizeof(push), &push);
    vkCmdDispatch(cmd, (kTransmittanceW + 7) / 8, (kTransmittanceH + 7) / 8, 1);
    transition(cmd, transmittance_.handle(), gen, ro, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
               VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT, k_sample_stages,
               VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);

    transition(cmd, multiscatter_.handle(), from, gen, src_stage, src_access,
               VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, multiscatter_pipeline_.handle());
    ms_db.bind(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, multiscatter_pipeline_.layout(), 0);
    vkCmdPushConstants(cmd, multiscatter_pipeline_.layout(), kComputeStage, 0, sizeof(push), &push);
    vkCmdDispatch(cmd, (kMultiScatterSize + 7) / 8, (kMultiScatterSize + 7) / 8, 1);
    transition(cmd, multiscatter_.handle(), gen, ro, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
               VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT, k_sample_stages,
               VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);

    // Sky irradiance (R22.2.1; reads both LUTs above).
    transition(cmd, sky_irradiance_.handle(), from, gen, src_stage, src_access,
               VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, sky_irradiance_pipeline_.handle());
    irr_db.bind(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, sky_irradiance_pipeline_.layout(), 0);
    vkCmdPushConstants(cmd, sky_irradiance_pipeline_.layout(), kComputeStage, 0, sizeof(push),
                       &push);
    vkCmdDispatch(cmd, (kIrradianceW + 63) / 64, 1, 1);
    transition(cmd, sky_irradiance_.handle(), gen, ro, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
               VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT, k_sample_stages,
               VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
}

void AtmospherePass::record_skyview(VkCommandBuffer cmd, const rhi::DescriptorBuffer& db,
                                    const void* push) const {
    constexpr VkImageLayout g = VK_IMAGE_LAYOUT_GENERAL;
    constexpr VkImageLayout r = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    const VkImage sky_image = skyview_.handle();
    // Prior frames' samples (lighting compute + any fragment use) are in the
    // src scope; the trailing barrier re-publishes for this frame's
    // consumers, which are recorded after this pass.
    transition(cmd, sky_image, r, g, k_sample_stages, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
               VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, skyview_pipeline_.handle());
    db.bind(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, skyview_pipeline_.layout(), 0);
    vkCmdPushConstants(cmd, skyview_pipeline_.layout(), kComputeStage, 0, sizeof(SkyViewPush),
                       push);
    vkCmdDispatch(cmd, (kSkyViewW + 7) / 8, (kSkyViewH + 7) / 8, 1);
    transition(cmd, sky_image, g, r, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
               VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT, k_sample_stages,
               VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
}

bool AtmospherePass::skyview_current(const glm::vec3& sun, const SkyLights& lights,
                                     const AtmosphereView& view) const {
    return skyview_valid_ && glm::dot(sun, skyview_sun_) > 0.99999F && lights == skyview_lights_ &&
           std::abs(view.camera_radius_km - skyview_radius_km_) < k_skyview_radius_epsilon_km &&
           view.medium == baked_medium_;
}

std::expected<void, core::Error> AtmospherePass::ensure_static_descriptors() {
    if (static_descriptors_) return {};
    auto trans_db =
        rhi::DescriptorBuffer::create(*device_, *allocator_, db_fns_, transmittance_layout_);
    if (!trans_db) return std::unexpected(trans_db.error());
    auto ms_db = rhi::DescriptorBuffer::create(*device_, *allocator_, db_fns_, multiscatter_layout_);
    if (!ms_db) return std::unexpected(ms_db.error());
    trans_db->write_storage_image(transmittance_slots_[t_out], transmittance_view_.handle(),
                                  VK_IMAGE_LAYOUT_GENERAL);
    ms_db->write_sampled_image(multiscatter_slots_[m_transmittance], transmittance_view_.handle(),
                               VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    ms_db->write_sampler(multiscatter_slots_[m_samp], sampler_.handle());
    ms_db->write_storage_image(multiscatter_slots_[m_out], multiscatter_view_.handle(),
                               VK_IMAGE_LAYOUT_GENERAL);
    auto irr_db =
        rhi::DescriptorBuffer::create(*device_, *allocator_, db_fns_, sky_irradiance_layout_);
    if (!irr_db) return std::unexpected(irr_db.error());
    irr_db->write_sampled_image(sky_irradiance_slots_[i_transmittance],
                                transmittance_view_.handle(),
                                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    irr_db->write_sampled_image(sky_irradiance_slots_[i_multiscatter], multiscatter_view_.handle(),
                                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    irr_db->write_sampler(sky_irradiance_slots_[i_samp], sampler_.handle());
    irr_db->write_storage_image(sky_irradiance_slots_[i_out], sky_irradiance_view_.handle(),
                                VK_IMAGE_LAYOUT_GENERAL);
    transmittance_db_ = std::move(*trans_db);
    multiscatter_db_ = std::move(*ms_db);
    sky_irradiance_db_ = std::move(*irr_db);
    static_descriptors_ = true;
    return {};
}

std::expected<void, core::Error> AtmospherePass::ensure_skyview(const glm::vec3& sun_to,
                                                                const SkyLights& lights,
                                                                const AtmosphereView& view) {
    const glm::vec3 sun = glm::normalize(sun_to);
    if (skyview_current(sun, lights, view)) return {};
    const bool rebake = !same_static_medium(view.medium, baked_medium_);
    if (rebake) {
        if (auto d = ensure_static_descriptors(); !d) return std::unexpected(d.error());
    }

    // Fresh descriptor buffer per recompute: sun changes are user-driven and
    // rare, and a local buffer cannot dangle across moves of this pass.
    auto db = rhi::DescriptorBuffer::create(*device_, *allocator_, db_fns_, skyview_layout_);
    if (!db) return std::unexpected(db.error());
    constexpr VkImageLayout gen = VK_IMAGE_LAYOUT_GENERAL;
    constexpr VkImageLayout ro = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    db->write_sampled_image(skyview_slots_[v_transmittance], transmittance_view_.handle(), ro);
    db->write_sampled_image(skyview_slots_[v_multiscatter], multiscatter_view_.handle(), ro);
    db->write_sampler(skyview_slots_[v_samp], sampler_.handle());
    db->write_storage_image(skyview_slots_[v_out], skyview_view_.handle(), gen);
    db->write_sampled_image(skyview_slots_[v_sky_irradiance], sky_irradiance_view_.handle(), ro);
    const SkyViewPush push = make_push(sun, lights, view);
    if (rebake && ambient_readback_) ambient_readback_->request();
    auto submitted = submit_blocking(*device_, [&](VkCommandBuffer cmd) {
        if (rebake) {
            record_static_bake(cmd, transmittance_db_, multiscatter_db_, sky_irradiance_db_,
                               view.medium, ro);
        }
        record_skyview(cmd, *db, &push);
        if (ambient_readback_ && ambient_readback_->wants_record()) {
            ambient_readback_->record(cmd, transmittance_.handle(), sky_irradiance_.handle());
        }
    });
    if (!submitted) return std::unexpected(submitted.error());
    // The waited fence covers every earlier submission on the queue too: a
    // graph copy still pending (of an older bake) has completed. Take it,
    // then copy this bake's LUTs if that one was in the way.
    take_completed_ambient();
    if (ambient_readback_ && ambient_readback_->wants_record()) {
        auto copied = submit_blocking(*device_, [&](VkCommandBuffer cmd) {
            ambient_readback_->record(cmd, transmittance_.handle(), sky_irradiance_.handle());
        });
        if (!copied) return std::unexpected(copied.error());
        take_completed_ambient();
    }

    baked_medium_ = view.medium;
    skyview_sun_ = sun;
    skyview_radius_km_ = view.camera_radius_km;
    skyview_lights_ = lights;
    skyview_valid_ = true;
    return {};
}

std::expected<void, core::Error>
AtmospherePass::add_skyview_update_to_graph(rhi::RenderGraph& graph, const glm::vec3& sun_to,
                                            const SkyLights& lights,
                                            const AtmosphereView& view) {
    const glm::vec3 sun = glm::normalize(sun_to);
    // Once per frame, after the frame loop waited this slot's fence: the
    // copy recorded frames_in_flight frames ago has completed.
    if (ambient_readback_) {
        if (auto table = ambient_readback_->poll_frame(frames_in_flight_)) ambient_table_ = *table;
    }
    if (skyview_current(sun, lights, view)) {
        add_ambient_readback(graph); // a copy re-requested by an earlier bake
        return {};
    }
    const bool rebake = !same_static_medium(view.medium, baked_medium_);
    if (rebake) {
        if (auto d = ensure_static_descriptors(); !d) return std::unexpected(d.error());
        if (ambient_readback_) ambient_readback_->request();
    }

    auto db = rhi::DescriptorBuffer::create(*device_, *allocator_, db_fns_, skyview_layout_);
    if (!db) return std::unexpected(db.error());
    constexpr VkImageLayout gen = VK_IMAGE_LAYOUT_GENERAL;
    constexpr VkImageLayout ro = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    db->write_sampled_image(skyview_slots_[v_transmittance], transmittance_view_.handle(), ro);
    db->write_sampled_image(skyview_slots_[v_multiscatter], multiscatter_view_.handle(), ro);
    db->write_sampler(skyview_slots_[v_samp], sampler_.handle());
    db->write_storage_image(skyview_slots_[v_out], skyview_view_.handle(), gen);
    db->write_sampled_image(skyview_slots_[v_sky_irradiance], sky_irradiance_view_.handle(), ro);
    ring_ = (ring_ + 1) % db_ring_.size();
    db_ring_[ring_] = std::move(*db);

    const SkyViewPush push = make_push(sun, lights, view);
    const AtmosphereMediumGpu medium = view.medium;
    auto pass = graph.add_pass(rebake ? "atmosphere_rebake" : "skyview_update",
                               rhi::PassType::compute);
    pass.execute([this, slot = ring_, push, rebake, medium](rhi::PassContext& ctx) {
        // A rebake is rare (a settings edit). Frames still in flight sampled
        // the LUTs earlier on the same queue; the bake's leading barrier
        // orders its writes after those reads.
        if (rebake) {
            record_static_bake(ctx.cmd(), transmittance_db_, multiscatter_db_, sky_irradiance_db_,
                               medium, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        }
        record_skyview(ctx.cmd(), db_ring_[slot], &push);
        // The LUT copy in the same pass, after the bake it reads.
        if (ambient_readback_ && ambient_readback_->wants_record()) {
            ambient_readback_->record(ctx.cmd(), transmittance_.handle(),
                                      sky_irradiance_.handle());
        }
    });

    baked_medium_ = view.medium;
    skyview_sun_ = sun;
    skyview_radius_km_ = view.camera_radius_km;
    skyview_lights_ = lights;
    skyview_valid_ = true;
    return {};
}

void AtmospherePass::take_completed_ambient() {
    if (!ambient_readback_) return;
    if (auto table = ambient_readback_->poll_completed()) ambient_table_ = *table;
}

void AtmospherePass::add_ambient_readback(rhi::RenderGraph& graph) {
    if (!ambient_readback_ || !ambient_readback_->wants_record()) return;
    // No bake this frame (the LUTs are as an earlier frame left them): the
    // copy stands alone and carries its own barriers, as the bake does.
    (void)graph.add_pass("atmosphere_ambient_readback", rhi::PassType::transfer)
        .execute([this](rhi::PassContext& ctx) {
            ambient_readback_->record(ctx.cmd(), transmittance_.handle(),
                                      sky_irradiance_.handle());
        });
}

} // namespace engine::renderer
