// InstanceLodHistory — see include/engine/renderer/instance_lod_history.hpp.

#include "engine/renderer/instance_lod_history.hpp"

#include <algorithm>
#include <bit>

namespace engine::renderer {

std::expected<InstanceLodHistory::Frame, core::Error>
InstanceLodHistory::begin_frame(rhi::RenderGraph& graph, std::uint32_t slots,
                                std::uint32_t views) {
    ++frame_;
    // Replaced buffers live until every frame that could still read them
    // has completed.
    std::erase_if(retired_, [this](const auto& r) { return frame_ - r.second > frames_in_flight_; });
    if (slots == 0 || views == 0) return Frame{};

    bool fresh = false;
    if (buffer_.handle() == VK_NULL_HANDLE || slots > slots_ || views > views_) {
        // Room for growth: the slot space grows as entities are added.
        const std::uint32_t new_slots = std::max(slots_, std::bit_ceil(std::max(slots, 1024U)));
        const std::uint32_t new_views = std::max(views_, views);
        auto created = allocator_->create_buffer(
            VkDeviceSize{new_slots} * new_views * sizeof(std::uint32_t),
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT |
                VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
            VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE);
        if (!created) return std::unexpected(created.error());
        if (buffer_.handle() != VK_NULL_HANDLE) retired_.emplace_back(std::move(buffer_), frame_);
        buffer_ = std::move(*created);
        slots_ = new_slots;
        views_ = new_views;
        written_ = false;
        fresh = true;
    }

    Frame out;
    out.bytes = buffer_.size();
    out.slots = slots_;
    out.frame = frame_;
    out.address = rhi::buffer_device_address(device_, buffer_);
    out.buffer = written_ ? graph.import_buffer("lod_history", buffer_.handle(), out.bytes,
                                                VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                                                VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT)
                          : graph.import_buffer("lod_history", buffer_.handle(), out.bytes);
    if (fresh) {
        const rhi::ResourceHandle h = out.buffer;
        const VkDeviceSize bytes = out.bytes;
        (void)graph.add_pass("lod_history_clear", rhi::PassType::transfer)
            .writes(h, rhi::ResourceUsage::transfer_dst)
            .execute([h, bytes](rhi::PassContext& ctx) {
                vkCmdFillBuffer(ctx.cmd(), ctx.resolve(h).buffer, 0, bytes, 0);
            });
    }
    written_ = true;
    return out;
}

} // namespace engine::renderer
