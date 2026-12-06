#include "engine/renderer/imgui_textures.hpp"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <string>
#include <utility>

#include <imgui.h>

#include "engine/rhi/device.hpp"

// Dear ImGui's backend contract for ImGuiBackendFlags_RendererHasTextures:
// docs/BACKENDS.md in the ImGui sources ("Texture updates"). Dear ImGui's own
// Vulkan backend follows it with one image per ImTextureData and the copies
// recorded into the frame's command buffer, as done here.

namespace engine::renderer {

namespace {

constexpr VkFormat k_format = VK_FORMAT_R8G8B8A8_UNORM;

[[nodiscard]] std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{std::move(what)});
}

// A one-shot image barrier (synchronization2) around a transfer.
void transition(VkCommandBuffer cmd, VkImage image, VkImageLayout from, VkImageLayout to,
                VkPipelineStageFlags2 src_stage, VkAccessFlags2 src_access,
                VkPipelineStageFlags2 dst_stage, VkAccessFlags2 dst_access) {
    VkImageMemoryBarrier2 b{};
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
    b.srcStageMask = src_stage;
    b.srcAccessMask = src_access;
    b.dstStageMask = dst_stage;
    b.dstAccessMask = dst_access;
    b.oldLayout = from;
    b.newLayout = to;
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

} // namespace

ImGuiTextures::ImGuiTextures(const rhi::Device& device, rhi::GpuAllocator& allocator,
                             const rhi::DescriptorBufferFunctions& fns,
                             rhi::DescriptorSetLayout layout, std::array<std::uint32_t, 2> slots,
                             rhi::Sampler sampler)
    : device_(&device), allocator_(&allocator), fns_(fns), layout_(std::move(layout)),
      slots_(slots), sampler_(std::move(sampler)) {}

std::expected<std::shared_ptr<ImGuiTextures>, core::Error>
ImGuiTextures::create(const rhi::Device& device, rhi::GpuAllocator& allocator,
                      const rhi::DescriptorBufferFunctions& fns, rhi::DescriptorSetLayout layout,
                      std::array<std::uint32_t, 2> slots, rhi::Sampler sampler) {
    if (!fns.valid()) return fail("imgui textures: descriptor buffer functions unavailable");
    // The constructor is private (descriptor buffers keep references to this
    // object's functions and layout, so it never moves): owned at once.
    return std::shared_ptr<ImGuiTextures>(
        new ImGuiTextures(device, allocator, fns, std::move(layout), slots, std::move(sampler)));
}

ImGuiTextures::~ImGuiTextures() {
    // The textures ImGui still holds must not keep ids of this cache: their
    // next frame asks for a fresh upload (an atlas keeps its pixels, so
    // SetStatus(Destroyed) turns into WantCreate).
    if (ImGui::GetCurrentContext() == nullptr) return;
    for (ImTextureData* tex : ImGui::GetPlatformIO().Textures) {
        if (tex == nullptr || tex->BackendUserData == nullptr) continue;
        // Matched by identity, not by id: ids restart at 16 in every cache, and
        // another renderer's textures (a second context) are not ours to reset.
        const bool ours = std::any_of(entries_.begin(), entries_.end(), [&](const auto& kv) {
            return kv.second.get() == tex->BackendUserData;
        });
        if (!ours) continue;
        tex->SetTexID(ImTextureID_Invalid);
        tex->BackendUserData = nullptr;
        tex->SetStatus(ImTextureStatus_Destroyed);
    }
}

std::expected<void, core::Error> ImGuiTextures::sync(const ImDrawData* draw_data) {
    if (draw_data == nullptr || draw_data->Textures == nullptr) return {};
    for (ImTextureData* tex : *draw_data->Textures) {
        if (tex == nullptr) continue;
        switch (tex->Status) {
        case ImTextureStatus_WantCreate:
            if (auto r = create_texture(*tex); !r) return r;
            break;
        case ImTextureStatus_WantUpdates:
            if (auto r = update_texture(*tex); !r) return r;
            break;
        case ImTextureStatus_WantDestroy:
            // ImGui counts the frames the texture went unused; the GPU may
            // still read it for as many frames as are in flight.
            if (tex->UnusedFrames >= unused_frames_before_destroy) destroy_texture(*tex);
            break;
        case ImTextureStatus_OK:
        case ImTextureStatus_Destroyed:
            break;
        }
    }
    return {};
}

std::expected<rhi::GpuBuffer, core::Error>
ImGuiTextures::stage(const ImTextureData& tex, int x, int y, int w, int h) {
    const VkDeviceSize bytes = static_cast<VkDeviceSize>(w) * static_cast<VkDeviceSize>(h) * 4;
    auto buffer = allocator_->create_buffer(
        bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VMA_MEMORY_USAGE_AUTO,
        VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT);
    if (!buffer) return std::unexpected(buffer.error());
    auto* dst = static_cast<unsigned char*>(buffer->mapped());
    const std::size_t row_bytes = static_cast<std::size_t>(w) * 4;
    for (int row = 0; row < h; ++row) {
        const auto* src = static_cast<const unsigned char*>(tex.Pixels) +
                          (static_cast<std::size_t>(y + row) * static_cast<std::size_t>(tex.Width) +
                           static_cast<std::size_t>(x)) *
                              static_cast<std::size_t>(tex.BytesPerPixel);
        unsigned char* out = dst + static_cast<std::size_t>(row) * row_bytes;
        if (tex.Format == ImTextureFormat_RGBA32) {
            std::memcpy(out, src, row_bytes);
        } else { // Alpha8: white with the coverage as alpha, as the legacy path gave
            for (int col = 0; col < w; ++col) {
                out[col * 4 + 0] = 255;
                out[col * 4 + 1] = 255;
                out[col * 4 + 2] = 255;
                out[col * 4 + 3] = src[col];
            }
        }
    }
    if (auto f = buffer->flush(0, bytes); !f) return std::unexpected(f.error());
    return buffer;
}

std::expected<void, core::Error> ImGuiTextures::create_texture(ImTextureData& tex) {
    if (tex.Pixels == nullptr || tex.Width <= 0 || tex.Height <= 0) {
        return fail("imgui textures: a texture without pixels was requested");
    }
    const VkExtent2D extent{static_cast<std::uint32_t>(tex.Width),
                            static_cast<std::uint32_t>(tex.Height)};
    auto image = allocator_->create_image(
        k_format, extent, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    if (!image) return std::unexpected(image.error());
    auto view = rhi::create_image_view(device_->handle(), image->handle(), k_format);
    if (!view) return std::unexpected(view.error());
    auto descriptor = rhi::DescriptorBuffer::create(*device_, *allocator_, fns_, layout_);
    if (!descriptor) return std::unexpected(descriptor.error());
    descriptor->write_sampled_image(slots_[0], view->handle(),
                                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    descriptor->write_sampler(slots_[1], sampler_.handle());

    auto staging = stage(tex, 0, 0, tex.Width, tex.Height);
    if (!staging) return std::unexpected(staging.error());

    auto entry = std::make_unique<Entry>();
    entry->image = std::move(*image);
    entry->view = std::move(*view);
    entry->descriptor = std::move(*descriptor);
    entry->id = next_id_++;

    pending_.push_back({staging->handle(), entry->image.handle(), {0, 0}, extent, true});
    pending_staging_.push_back(std::move(*staging));

    tex.SetTexID(static_cast<ImTextureID>(entry->id));
    tex.BackendUserData = entry.get();
    tex.SetStatus(ImTextureStatus_OK);
    entries_.emplace(entry->id, std::move(entry));
    return {};
}

std::expected<void, core::Error> ImGuiTextures::update_texture(ImTextureData& tex) {
    const auto it = tex.TexID == ImTextureID_Invalid
                        ? entries_.end()
                        : entries_.find(static_cast<std::uint64_t>(tex.TexID));
    if (it == entries_.end()) return create_texture(tex); // never uploaded: the whole texture
    // The bounding box of the queued updates (ImGui merges them), clamped.
    const int x = std::min<int>(tex.UpdateRect.x, tex.Width);
    const int y = std::min<int>(tex.UpdateRect.y, tex.Height);
    const int w = std::min<int>(tex.UpdateRect.w, tex.Width - x);
    const int h = std::min<int>(tex.UpdateRect.h, tex.Height - y);
    if (w > 0 && h > 0) {
        auto staging = stage(tex, x, y, w, h);
        if (!staging) return std::unexpected(staging.error());
        pending_.push_back({staging->handle(), it->second->image.handle(),
                            {x, y},
                            {static_cast<std::uint32_t>(w), static_cast<std::uint32_t>(h)},
                            false});
        pending_staging_.push_back(std::move(*staging));
    }
    tex.SetStatus(ImTextureStatus_OK);
    return {};
}

void ImGuiTextures::destroy_texture(ImTextureData& tex) {
    if (tex.TexID != ImTextureID_Invalid) {
        const auto it = entries_.find(static_cast<std::uint64_t>(tex.TexID));
        if (it != entries_.end()) {
            // The frames in flight may still sample it: released later.
            auto holder = std::make_shared<std::unique_ptr<Entry>>(std::move(it->second));
            retired_.push(frame_, [holder]() mutable { holder->reset(); });
            entries_.erase(it);
        }
    }
    tex.SetTexID(ImTextureID_Invalid);
    tex.BackendUserData = nullptr;
    tex.SetStatus(ImTextureStatus_Destroyed);
}

void ImGuiTextures::advance_frame() { retired_.collect(++frame_); }

std::vector<ImGuiTextures::Upload> ImGuiTextures::take_uploads() {
    // The staging buffers live until the frame these copies are recorded
    // into is done with them.
    for (rhi::GpuBuffer& buffer : pending_staging_) {
        auto holder = std::make_shared<rhi::GpuBuffer>(std::move(buffer));
        retired_.push(frame_, [holder]() mutable { holder.reset(); });
    }
    pending_staging_.clear();
    return std::exchange(pending_, {});
}

void ImGuiTextures::record(VkCommandBuffer cmd, std::span<const Upload> uploads) {
    for (const Upload& u : uploads) {
        // Before: whatever sampled the image in an earlier frame must be done
        // (a first use starts from UNDEFINED).
        transition(cmd, u.image,
                   u.first_use ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                   u.first_use ? VK_PIPELINE_STAGE_2_NONE : VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                   VK_ACCESS_2_NONE, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
        VkBufferImageCopy region{};
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.imageOffset = {u.offset.x, u.offset.y, 0};
        region.imageExtent = {u.extent.width, u.extent.height, 1};
        vkCmdCopyBufferToImage(cmd, u.staging, u.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
                               &region);
        transition(cmd, u.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                   VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT,
                   VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                   VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    }
}

const rhi::DescriptorBuffer* ImGuiTextures::descriptor(std::uint64_t id) const {
    const auto it = entries_.find(id);
    return it != entries_.end() ? &it->second->descriptor : nullptr;
}

std::expected<rhi::DescriptorBuffer, core::Error> ImGuiTextures::new_descriptor() {
    return rhi::DescriptorBuffer::create(*device_, *allocator_, fns_, layout_);
}

} // namespace engine::renderer
