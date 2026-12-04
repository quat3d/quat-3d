#include "csm_binding.hpp"

#include <cmath>
#include <cstring>
#include <utility>

#include "engine/renderer/csm.hpp"
#include "engine/rhi/device.hpp"

namespace engine::renderer::detail {

namespace {
constexpr VkFormat k_stand_in_shadow_format = VK_FORMAT_D16_UNORM;
constexpr VkImageLayout k_ro = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
} // namespace

std::expected<std::shared_ptr<CsmBinding>, core::Error>
CsmBinding::create(const rhi::Device& device, rhi::GpuAllocator& allocator) {
    auto out = std::make_shared<CsmBinding>();
    out->device_ = &device;
    const VkDevice vk = device.handle();

    rhi::SamplerDesc cmp;
    cmp.compare = true;
    cmp.compare_op = VK_COMPARE_OP_LESS_OR_EQUAL;
    cmp.mip_mode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    auto cmp_sampler = rhi::create_sampler(vk, cmp);
    if (!cmp_sampler) return std::unexpected(cmp_sampler.error());
    out->comparison_ = std::move(*cmp_sampler);
    rhi::SamplerDesc point;
    point.filter = VK_FILTER_NEAREST;
    point.mip_mode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    auto point_sampler = rhi::create_sampler(vk, point);
    if (!point_sampler) return std::unexpected(point_sampler.error());
    out->point_ = std::move(*point_sampler);

    auto shadow = allocator.create_image(k_stand_in_shadow_format, {1, 1},
                                         VK_IMAGE_USAGE_SAMPLED_BIT);
    if (!shadow) return std::unexpected(shadow.error());
    out->shadow_ = std::move(*shadow);
    auto shadow_view = rhi::create_image_view(vk, out->shadow_.handle(), k_stand_in_shadow_format,
                                              VK_IMAGE_ASPECT_DEPTH_BIT, 1,
                                              VK_IMAGE_VIEW_TYPE_2D_ARRAY, 0, 0, 1);
    if (!shadow_view) return std::unexpected(shadow_view.error());
    out->shadow_view_ = std::move(*shadow_view);

    auto transmittance = allocator.create_image(translucent_shadow_format, {1, 1},
                                                VK_IMAGE_USAGE_SAMPLED_BIT);
    if (!transmittance) return std::unexpected(transmittance.error());
    out->transmittance_ = std::move(*transmittance);
    auto transmittance_view = rhi::create_image_view(
        vk, out->transmittance_.handle(), translucent_shadow_format, VK_IMAGE_ASPECT_COLOR_BIT, 1,
        VK_IMAGE_VIEW_TYPE_2D_ARRAY, 0, 0, 1);
    if (!transmittance_view) return std::unexpected(transmittance_view.error());
    out->transmittance_view_ = std::move(*transmittance_view);

    auto cascades = allocator.create_buffer(
        sizeof(GpuCascades),
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
        VMA_MEMORY_USAGE_AUTO,
        VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT);
    if (!cascades) return std::unexpected(cascades.error());
    out->cascades_ = std::move(*cascades);
    std::memset(out->cascades_.mapped(), 0, sizeof(GpuCascades));
    if (auto f = out->cascades_.flush(); !f) return std::unexpected(f.error());
    return out;
}

float CsmBinding::mode_of(const CascadedShadows& shadows) {
    if (!shadows.valid()) return 0.0F;
    return shadows.transmittance.valid() ? 2.0F : 1.0F;
}

glm::vec4 CsmBinding::filter_of(const CsmSettings& settings) {
    const CsmSettings csm = settings.sanitized();
    const float sun_tan = std::tan(glm::radians(csm.light_size_deg));
    return {csm.pcf_radius, sun_tan, csm.normal_bias, csm.depth_bias};
}

float CsmBinding::noise_offset(std::uint32_t frame_index) {
    return 5.588238F * static_cast<float>(frame_index % 64U);
}

CsmFrame CsmBinding::prepare(rhi::RenderGraph& graph, const CascadedShadows& shadows) const {
    const bool has_shadow = shadows.valid();
    CsmFrame f;
    f.mode = mode_of(shadows);
    f.shadow_map = has_shadow ? shadows.shadow_map
                              : graph.import_image("csm_fallback", shadow_.handle(),
                                                   shadow_view_.handle(), k_stand_in_shadow_format,
                                                   {1, 1}, VK_IMAGE_LAYOUT_UNDEFINED, k_ro);
    f.transmittance = (has_shadow && shadows.transmittance.valid())
                          ? shadows.transmittance
                          : graph.import_image("csm_transmittance_fallback",
                                               transmittance_.handle(), transmittance_view_.handle(),
                                               translucent_shadow_format, {1, 1},
                                               VK_IMAGE_LAYOUT_UNDEFINED, k_ro);
    if (has_shadow) {
        f.cascades = shadows.cascades;
        f.cascades_address = shadows.cascades_address;
    } else {
        f.cascades_address = rhi::buffer_device_address(device_->handle(), cascades_);
    }
    return f;
}

void CsmBinding::declare(rhi::RenderGraph::PassBuilder& pass, const CsmFrame& frame,
                         rhi::ResourceUsage image_usage, rhi::ResourceUsage buffer_usage) {
    pass.reads(frame.shadow_map, image_usage).reads(frame.transmittance, image_usage);
    if (frame.cascades.valid()) pass.reads(frame.cascades, buffer_usage);
}

void CsmBinding::write(rhi::DescriptorBuffer& set, const CsmSlots& slots, const CsmFrame& frame,
                       const rhi::PassContext& ctx) const {
    set.write_sampled_image(slots.shadow_map, ctx.resolve(frame.shadow_map).view, k_ro);
    set.write_sampled_image(slots.transmittance, ctx.resolve(frame.transmittance).view, k_ro);
    set.write_sampler(slots.comparison, comparison_.handle());
    set.write_sampler(slots.point, point_.handle());
    set.write_storage_buffer(slots.cascades, frame.cascades_address, sizeof(GpuCascades));
}

} // namespace engine::renderer::detail
