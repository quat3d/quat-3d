#include "media_binding.hpp"

#include <cstring>
#include <utility>

#include "engine/rhi/device.hpp"

namespace engine::renderer::detail {

std::expected<std::shared_ptr<MediaBinding>, core::Error>
MediaBinding::create(const rhi::Device& device, rhi::GpuAllocator& allocator) {
    auto out = std::make_shared<MediaBinding>();
    out->device_ = &device;
    auto constants = allocator.create_buffer(
        sizeof(MediaFrameGpu),
        VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
        VMA_MEMORY_USAGE_AUTO,
        VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT);
    if (!constants) return std::unexpected(constants.error());
    out->constants_ = std::move(*constants);
    auto stand_in = TrackedImage::create(device.handle(), allocator, VK_FORMAT_R16G16B16A16_SFLOAT,
                                         {1, 1, 2});
    if (!stand_in) return std::unexpected(stand_in.error());
    out->stand_in_ = std::move(*stand_in);
    auto black = IblMaps::create_fallback(device, allocator);
    if (!black) return std::unexpected(black.error());
    out->black_ = std::move(*black);
    return out;
}

std::expected<MediaBinding::Frame, core::Error>
MediaBinding::prepare(rhi::RenderGraph& graph, const FrameMedia& media, VkExtent2D extent) {
    MediaFrameGpu frame = media.frame;
    frame.viewport = {1.0F / static_cast<float>(std::max(extent.width, 1U)),
                      1.0F / static_cast<float>(std::max(extent.height, 1U)), 0.0F, 0.0F};
    const bool ap = media.aerial_perspective.valid() && frame.flags.x > 0.5F;
    const bool fog = media.fog.valid() && frame.flags.z > 0.5F;
    frame.flags.x = ap ? 1.0F : 0.0F;
    frame.flags.y = 0.0F;
    frame.flags.z = fog ? 1.0F : 0.0F;
    // The analytic fog reads the transmittance LUT only with it present.
    if (media.transmittance == VK_NULL_HANDLE) frame.atmosphere.x = 0.0F;
    if (media.irradiance == VK_NULL_HANDLE) frame.scale.w = 0.0F;
    std::memcpy(constants_.mapped(), &frame, sizeof(frame));
    if (auto f = constants_.flush(0, sizeof(frame)); !f) return std::unexpected(f.error());

    Frame out;
    const rhi::ResourceHandle stand_in =
        (ap && fog) ? rhi::ResourceHandle{} : stand_in_.import(graph, "media_stand_in", true);
    out.aerial = ap ? media.aerial_perspective : stand_in;
    out.fog = fog ? media.fog : stand_in;
    const IblViewSet black = black_.views();
    out.transmittance = media.transmittance != VK_NULL_HANDLE ? media.transmittance : black.brdf_lut;
    out.irradiance = media.irradiance != VK_NULL_HANDLE ? media.irradiance : black.irradiance;
    return out;
}

void MediaBinding::declare(rhi::RenderGraph::PassBuilder& pass, const Frame& f,
                           rhi::ResourceUsage usage) {
    pass.reads(f.aerial, usage);
    if (f.fog.index != f.aerial.index) pass.reads(f.fog, usage);
}

void MediaBinding::write_static(rhi::DescriptorBuffer& set, const MediaSlots& slots,
                                const Frame& f) const {
    constexpr VkImageLayout ro = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    set.write_uniform_buffer(slots.frame, rhi::buffer_device_address(device_->handle(), constants_),
                             sizeof(MediaFrameGpu));
    set.write_sampled_image(slots.transmittance, f.transmittance, ro);
    set.write_sampled_image(slots.irradiance, f.irradiance, ro);
}

void MediaBinding::write_volumes(rhi::DescriptorBuffer& set, const MediaSlots& slots,
                                 const Frame& f, const rhi::PassContext& ctx) {
    constexpr VkImageLayout ro = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    set.write_sampled_image(slots.aerial, ctx.resolve(f.aerial).view, ro);
    set.write_sampled_image(slots.fog, ctx.resolve(f.fog).view, ro);
}

} // namespace engine::renderer::detail
