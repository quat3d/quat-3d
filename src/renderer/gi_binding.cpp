#include "gi_binding.hpp"

#include <cstring>
#include <memory>
#include <mutex>
#include <utility>

#include "engine/renderer/probe_grid.hpp"
#include "engine/rhi/device.hpp"

namespace engine::renderer::detail {

namespace {

// The one stand-in of the device: made by the first binding, held by all of
// them (weakly here, so it goes with the last pass). Passes are created
// one after another on the main thread; the lock only makes a concurrent
// creation safe.
std::expected<std::shared_ptr<const IblMaps>, core::Error>
shared_stand_in(const rhi::Device& device, rhi::GpuAllocator& allocator) {
    static std::mutex lock;
    static const rhi::Device* owner = nullptr;
    static std::weak_ptr<const IblMaps> cached;
    const std::lock_guard guard(lock);
    if (owner == &device) {
        if (auto live = cached.lock()) return live;
    }
    auto made = IblMaps::create_fallback(device, allocator);
    if (!made) return std::unexpected(made.error());
    auto shared = std::make_shared<const IblMaps>(std::move(*made));
    owner = &device;
    cached = shared;
    return shared;
}

} // namespace

std::expected<std::shared_ptr<GiBinding>, core::Error>
GiBinding::create(const rhi::Device& device, rhi::GpuAllocator& allocator) {
    auto out = std::make_shared<GiBinding>();
    out->device_ = &device;
    auto off = allocator.create_buffer(
        sizeof(GpuProbeVolume),
        VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
        VMA_MEMORY_USAGE_AUTO,
        VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT);
    if (!off) return std::unexpected(off.error());
    out->off_ = std::move(*off);
    std::memset(out->off_.mapped(), 0, sizeof(GpuProbeVolume));
    if (auto f = out->off_.flush(0, sizeof(GpuProbeVolume)); !f) return std::unexpected(f.error());
    auto stand_in = shared_stand_in(device, allocator);
    if (!stand_in) return std::unexpected(stand_in.error());
    out->stand_in_ = std::move(*stand_in);
    return out;
}

void GiBinding::declare(rhi::RenderGraph::PassBuilder& pass, const RadianceCacheView& gi,
                        const GiSlots& slots, rhi::ResourceUsage usage) {
    if (!gi.valid()) return;
    if (slots.irradiance != k_gi_unbound) pass.reads(gi.irradiance, usage);
    if (slots.visibility != k_gi_unbound) pass.reads(gi.visibility, usage);
    if (slots.probe_data != k_gi_unbound) pass.reads(gi.probe_data, usage);
    if (slots.ambient != k_gi_unbound) pass.reads(gi.ambient, usage);
}

void GiBinding::write(rhi::DescriptorBuffer& set, const GiSlots& slots, const RadianceCacheView& gi,
                      const rhi::PassContext& ctx) const {
    constexpr VkImageLayout ro = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    const bool on = gi.valid();
    const VkImageView stand_in = stand_in_->views().brdf_lut;
    const auto image = [&](std::uint32_t slot, rhi::ResourceHandle h) {
        if (slot == k_gi_unbound) return;
        set.write_sampled_image(slot, on ? ctx.resolve(h).view : stand_in, ro);
    };
    if (slots.volume != k_gi_unbound) {
        set.write_uniform_buffer(slots.volume,
                                 on ? gi.constants
                                    : rhi::buffer_device_address(device_->handle(), off_),
                                 sizeof(GpuProbeVolume));
    }
    image(slots.irradiance, gi.irradiance);
    image(slots.visibility, gi.visibility);
    image(slots.probe_data, gi.probe_data);
    image(slots.ambient, gi.ambient);
}

} // namespace engine::renderer::detail
