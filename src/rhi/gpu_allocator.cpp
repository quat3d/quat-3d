#include "engine/rhi/gpu_allocator.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <format>
#include <utility>
#ifdef ENGINE_DESCRIPTOR_SETS_FALLBACK
#include <cstdio>
#include <iterator>
#include <map>
#include <mutex>
#endif

#include "engine/core/profile.hpp"
#include "engine/rhi/device.hpp"
#include "one_time_commands.hpp"

namespace engine::rhi {

namespace {

[[nodiscard]] std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{std::move(what)});
}

#ifdef ENGINE_DESCRIPTOR_SETS_FALLBACK
// Address -> buffer registry for the classic-sets fallback (see
// find_buffer_for_address in the header). Process-global because GpuBuffer only
// holds the VmaAllocator, not the GpuAllocator that created it, and keyed by
// device: addresses are only unique within one VkDevice, and tests (and tools)
// run several devices in one process. Guarded by a mutex: buffer
// create/destroy happens on asset-loader threads, never per draw, so this
// stays off the hot path required by CLAUDE.md.
struct AddressEntry {
    VkBuffer     buffer = VK_NULL_HANDLE;
    VkDeviceSize size = 0;
};
using AddressKey = std::pair<VkDevice, VkDeviceAddress>;
using BufferKey = std::pair<VkDevice, VkBuffer>;
std::mutex g_address_registry_mutex;
std::map<AddressKey, AddressEntry> g_address_registry; // keyed by (device, base address)
std::map<BufferKey, VkDeviceAddress> g_buffer_to_address; // for unregistering

[[nodiscard]] VkDevice allocator_device(VmaAllocator allocator) {
    VmaAllocatorInfo allocator_info{};
    vmaGetAllocatorInfo(allocator, &allocator_info);
    return allocator_info.device;
}

void register_buffer_address(VmaAllocator allocator, VkBuffer buffer, VkDeviceSize size) {
    const VkDevice device = allocator_device(allocator);
    VkBufferDeviceAddressInfo info{};
    info.sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO;
    info.buffer = buffer;
    const VkDeviceAddress address = vkGetBufferDeviceAddress(device, &info);

    const std::lock_guard<std::mutex> lock(g_address_registry_mutex);
    // Live buffers of one device never share addresses; an overlap means
    // the driver aliases them and descriptor writes would pick either one.
    auto next = g_address_registry.lower_bound({device, address});
    const bool overlaps_next = next != g_address_registry.end() && next->first.first == device &&
                               next->first.second < address + size;
    bool overlaps_prev = false;
    if (next != g_address_registry.begin()) {
        const auto prev = std::prev(next);
        overlaps_prev = prev->first.first == device &&
                        prev->first.second + prev->second.size > address;
    }
    if (overlaps_next || overlaps_prev || address == 0) {
        std::fprintf(stderr,
                     "[rhi] classic descriptor fallback: buffer address 0x%llx (+%llu) overlaps a "
                     "live buffer; descriptor writes into it are ambiguous\n",
                     static_cast<unsigned long long>(address),
                     static_cast<unsigned long long>(size));
    }
    g_address_registry[{device, address}] = AddressEntry{buffer, size};
    g_buffer_to_address[{device, buffer}] = address;
}

void unregister_buffer_address(VmaAllocator allocator, VkBuffer buffer) {
    const VkDevice device = allocator_device(allocator);
    const std::lock_guard<std::mutex> lock(g_address_registry_mutex);
    const auto it = g_buffer_to_address.find({device, buffer});
    if (it == g_buffer_to_address.end()) return;
    // Erase the address entry only while it still names this buffer: a
    // later registration at the same address owns it now.
    if (const auto entry = g_address_registry.find({device, it->second});
        entry != g_address_registry.end() && entry->second.buffer == buffer) {
        g_address_registry.erase(entry);
    }
    g_buffer_to_address.erase(it);
}
#endif

[[nodiscard]] bool is_depth_format(VkFormat format) {
    switch (format) {
    case VK_FORMAT_D16_UNORM:
    case VK_FORMAT_D32_SFLOAT:
    case VK_FORMAT_D16_UNORM_S8_UINT:
    case VK_FORMAT_D24_UNORM_S8_UINT:
    case VK_FORMAT_D32_SFLOAT_S8_UINT:
    case VK_FORMAT_X8_D24_UNORM_PACK32:
        return true;
    default:
        return false;
    }
}

} // namespace

// ===========================================================================
// GpuBuffer
// ===========================================================================
void GpuBuffer::destroy() noexcept {
    if (buffer_ != VK_NULL_HANDLE && allocator_ != nullptr) {
#ifdef ENGINE_DESCRIPTOR_SETS_FALLBACK
        unregister_buffer_address(allocator_, buffer_);
#endif
        vmaDestroyBuffer(allocator_, buffer_, allocation_);
    }
    allocator_ = nullptr;
    buffer_ = VK_NULL_HANDLE;
    allocation_ = nullptr;
    size_ = 0;
    mapped_ = nullptr;
}

std::expected<void, core::Error> GpuBuffer::invalidate_mapped() const {
    if (buffer_ == VK_NULL_HANDLE || allocator_ == nullptr) return fail("invalidate: no buffer");
    if (const VkResult r = vmaInvalidateAllocation(allocator_, allocation_, 0, VK_WHOLE_SIZE);
        r != VK_SUCCESS) {
        return fail(std::format("vmaInvalidateAllocation failed ({})", static_cast<int>(r)));
    }
    return {};
}

GpuBuffer::~GpuBuffer() { destroy(); }

std::expected<void, core::Error> GpuBuffer::flush(VkDeviceSize offset, VkDeviceSize size) const {
    if (allocation_ == nullptr) return {};
    if (VkResult r = vmaFlushAllocation(allocator_, allocation_, offset, size); r != VK_SUCCESS) {
        return fail(std::format("vmaFlushAllocation failed ({})", static_cast<int>(r)));
    }
    return {};
}

GpuBuffer::GpuBuffer(GpuBuffer&& other) noexcept { *this = std::move(other); }

GpuBuffer& GpuBuffer::operator=(GpuBuffer&& other) noexcept {
    if (this != &other) {
        destroy();
        allocator_  = std::exchange(other.allocator_, nullptr);
        buffer_     = std::exchange(other.buffer_, VK_NULL_HANDLE);
        allocation_ = std::exchange(other.allocation_, nullptr);
        size_       = std::exchange(other.size_, 0);
        mapped_     = std::exchange(other.mapped_, nullptr);
    }
    return *this;
}

// ===========================================================================
// GpuImage
// ===========================================================================
void GpuImage::destroy() noexcept {
    if (image_ != VK_NULL_HANDLE && allocator_ != nullptr) {
        vmaDestroyImage(allocator_, image_, allocation_);
    }
    allocator_ = nullptr;
    image_ = VK_NULL_HANDLE;
    allocation_ = nullptr;
    format_ = VK_FORMAT_UNDEFINED;
    extent_ = VkExtent3D{};
}

GpuImage::~GpuImage() { destroy(); }

GpuImage::GpuImage(GpuImage&& other) noexcept { *this = std::move(other); }

GpuImage& GpuImage::operator=(GpuImage&& other) noexcept {
    if (this != &other) {
        destroy();
        allocator_  = std::exchange(other.allocator_, nullptr);
        image_      = std::exchange(other.image_, VK_NULL_HANDLE);
        allocation_ = std::exchange(other.allocation_, nullptr);
        format_     = std::exchange(other.format_, VK_FORMAT_UNDEFINED);
        extent_     = std::exchange(other.extent_, VkExtent3D{});
    }
    return *this;
}

// ===========================================================================
// ImageView
// ===========================================================================
void ImageView::destroy() noexcept {
    if (view_ != VK_NULL_HANDLE && device_ != VK_NULL_HANDLE) {
        vkDestroyImageView(device_, view_, nullptr);
    }
    device_ = VK_NULL_HANDLE;
    view_ = VK_NULL_HANDLE;
}

ImageView::~ImageView() { destroy(); }

ImageView::ImageView(ImageView&& other) noexcept { *this = std::move(other); }

ImageView& ImageView::operator=(ImageView&& other) noexcept {
    if (this != &other) {
        destroy();
        device_ = std::exchange(other.device_, VK_NULL_HANDLE);
        view_   = std::exchange(other.view_, VK_NULL_HANDLE);
    }
    return *this;
}

// ===========================================================================
// Sampler
// ===========================================================================
void Sampler::destroy() noexcept {
    if (sampler_ != VK_NULL_HANDLE && device_ != VK_NULL_HANDLE) {
        vkDestroySampler(device_, sampler_, nullptr);
    }
    device_ = VK_NULL_HANDLE;
    sampler_ = VK_NULL_HANDLE;
}

Sampler::~Sampler() { destroy(); }

Sampler::Sampler(Sampler&& other) noexcept { *this = std::move(other); }

Sampler& Sampler::operator=(Sampler&& other) noexcept {
    if (this != &other) {
        destroy();
        device_  = std::exchange(other.device_, VK_NULL_HANDLE);
        sampler_ = std::exchange(other.sampler_, VK_NULL_HANDLE);
    }
    return *this;
}

// ===========================================================================
// GpuAllocator
// ===========================================================================
std::expected<GpuAllocator, core::Error> GpuAllocator::create(const Device& device) {
    VmaVulkanFunctions fns{};
    fns.vkGetInstanceProcAddr = vkGetInstanceProcAddr;
    fns.vkGetDeviceProcAddr = vkGetDeviceProcAddr;

    VmaAllocatorCreateInfo info{};
    // Buffers may request a device address (required by descriptor buffers and
    // bindless), so the allocator must opt into VK_KHR_buffer_device_address.
    info.flags = VMA_ALLOCATOR_CREATE_BUFFER_DEVICE_ADDRESS_BIT;
    // The driver's own budget / usage per heap when the device enabled
    // VK_EXT_memory_budget (profiling, R4); VMA estimates otherwise.
    if (device.memory_budget()) info.flags |= VMA_ALLOCATOR_CREATE_EXT_MEMORY_BUDGET_BIT;
    info.instance = device.instance();
    info.physicalDevice = device.physical_device();
    info.device = device.handle();
    info.vulkanApiVersion = VK_API_VERSION_1_3;
    info.pVulkanFunctions = &fns;

    GpuAllocator out;
    if (VkResult r = vmaCreateAllocator(&info, &out.allocator_); r != VK_SUCCESS) {
        return fail(std::format("vmaCreateAllocator failed ({})", static_cast<int>(r)));
    }
    return out;
}

void GpuAllocator::heap_stats(std::vector<GpuHeapStats>& out) const {
    out.clear();
    if (allocator_ == nullptr) return;
    const VkPhysicalDeviceMemoryProperties* props = nullptr;
    vmaGetMemoryProperties(allocator_, &props);
    if (props == nullptr) return;
    std::array<VmaBudget, VK_MAX_MEMORY_HEAPS> budgets{};
    vmaGetHeapBudgets(allocator_, budgets.data());
    out.reserve(props->memoryHeapCount);
    for (std::uint32_t h = 0; h < props->memoryHeapCount; ++h) {
        const VmaBudget& b = budgets[h];
        out.push_back(GpuHeapStats{
            .heap = h,
            .device_local = (props->memoryHeaps[h].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) != 0,
            .size = props->memoryHeaps[h].size,
            .budget = b.budget,
            .usage = b.usage,
            .block_bytes = b.statistics.blockBytes,
            .allocation_bytes = b.statistics.allocationBytes,
            .allocations = b.statistics.allocationCount});
    }
}

GpuAllocator::~GpuAllocator() {
    if (allocator_ != nullptr) {
        vmaDestroyAllocator(allocator_);
        allocator_ = nullptr;
    }
}

GpuAllocator::GpuAllocator(GpuAllocator&& other) noexcept
    : allocator_(std::exchange(other.allocator_, nullptr)) {}

GpuAllocator& GpuAllocator::operator=(GpuAllocator&& other) noexcept {
    if (this != &other) {
        if (allocator_ != nullptr) {
            vmaDestroyAllocator(allocator_);
        }
        allocator_ = std::exchange(other.allocator_, nullptr);
    }
    return *this;
}

std::expected<GpuBuffer, core::Error>
GpuAllocator::create_buffer(VkDeviceSize size, VkBufferUsageFlags usage,
                            VmaMemoryUsage memory_usage, VmaAllocationCreateFlags flags) {
    VkBufferCreateInfo buffer_info{};
    buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    buffer_info.size = size;
    buffer_info.usage = usage;
    buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VmaAllocationCreateInfo alloc_info{};
    alloc_info.usage = memory_usage;
    alloc_info.flags = flags;

    GpuBuffer buffer;
    VmaAllocationInfo result_info{};
    if (VkResult r = vmaCreateBuffer(allocator_, &buffer_info, &alloc_info,
                                     &buffer.buffer_, &buffer.allocation_, &result_info);
        r != VK_SUCCESS) {
        return fail(std::format("vmaCreateBuffer failed ({})", static_cast<int>(r)));
    }
    buffer.allocator_ = allocator_;
    buffer.size_ = size;
    if (flags & VMA_ALLOCATION_CREATE_MAPPED_BIT) {
        buffer.mapped_ = result_info.pMappedData;
    }
#ifdef ENGINE_DESCRIPTOR_SETS_FALLBACK
    if (usage & VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT) {
        register_buffer_address(allocator_, buffer.buffer_, size);
    }
#endif
    return buffer;
}

std::expected<GpuBuffer, core::Error>
GpuAllocator::create_staging_buffer(VkDeviceSize size, VkBufferUsageFlags usage) {
    return create_buffer(size, usage, VMA_MEMORY_USAGE_AUTO,
                         VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT
                         | VMA_ALLOCATION_CREATE_MAPPED_BIT);
}

std::expected<GpuImage, core::Error>
GpuAllocator::create_image_from(VkImageCreateInfo info, std::span<const VkFormat> view_formats) {
    info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    info.samples = VK_SAMPLE_COUNT_1_BIT;
    info.tiling = VK_IMAGE_TILING_OPTIMAL;
    info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VkImageFormatListCreateInfo format_list{};
    if (!view_formats.empty()) {
        format_list.sType = VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO;
        format_list.viewFormatCount = static_cast<std::uint32_t>(view_formats.size());
        format_list.pViewFormats = view_formats.data();
        info.pNext = &format_list;
    }

    VmaAllocationCreateInfo alloc_info{};
    alloc_info.usage = VMA_MEMORY_USAGE_AUTO;
    // Render targets get their own VkDeviceMemory: the usual advice (VMA's
    // usage guide; NVIDIA's Vulkan guidance), and on an NVIDIA L4 a D32 depth
    // image suballocated after six colour targets, at an offset that is not
    // 64 KiB aligned, read back zeros after LOAD_OP_CLEAR to 1.0 although the
    // driver's requirements allowed it and VMA's ranges never overlapped
    // (issue #554).
    constexpr VkImageUsageFlags attachment_usage =
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
    // Depth images too, whatever their usage: a depth image that is only cleared
    // or copied into and then sampled (the volumetrics test harness's scene
    // depth) reads back zeros from a suballocation the same way (issue #608).
    const bool depth_image = is_depth_format(info.format);
    if ((info.usage & attachment_usage) != 0 || depth_image) {
        alloc_info.flags |= VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT;
    }

    GpuImage image;
    if (VkResult r = vmaCreateImage(allocator_, &info, &alloc_info, &image.image_,
                                    &image.allocation_, nullptr);
        r != VK_SUCCESS) {
        return fail(std::format("vmaCreateImage ({}D) failed ({})",
                                info.imageType == VK_IMAGE_TYPE_3D ? 3 : 2, static_cast<int>(r)));
    }
    image.allocator_ = allocator_;
    image.format_ = info.format;
    image.extent_ = info.extent;
    return image;
}

std::expected<GpuImage, core::Error>
GpuAllocator::create_image(VkFormat format, VkExtent2D extent, VkImageUsageFlags usage,
                           std::uint32_t mip_levels, std::uint32_t array_layers,
                           VkImageCreateFlags flags, std::span<const VkFormat> view_formats) {
    VkImageCreateInfo info{};
    info.flags = flags;
    info.imageType = VK_IMAGE_TYPE_2D;
    info.format = format;
    info.extent = {extent.width, extent.height, 1};
    info.mipLevels = mip_levels;
    info.arrayLayers = array_layers;
    info.usage = usage;
    return create_image_from(info, view_formats);
}

std::expected<GpuImage, core::Error>
GpuAllocator::create_image_3d(VkFormat format, VkExtent3D extent, VkImageUsageFlags usage,
                              std::uint32_t mip_levels, VkImageCreateFlags flags,
                              std::span<const VkFormat> view_formats) {
    VkImageCreateInfo info{};
    info.flags = flags;
    info.imageType = VK_IMAGE_TYPE_3D;
    info.format = format;
    info.extent = extent;
    info.mipLevels = std::max(mip_levels, 1U);
    info.arrayLayers = 1;
    info.usage = usage;
    return create_image_from(info, view_formats);
}

// ===========================================================================
// Staging upload
// ===========================================================================
std::expected<GpuBuffer, core::Error>
upload_device_buffer(GpuAllocator& allocator, const TransferContext& transfer,
                     const void* data, VkDeviceSize size, VkBufferUsageFlags usage) {
    QUAT_ZONE_N("upload_buffer");
    auto staging = allocator.create_staging_buffer(size);
    if (!staging) return std::unexpected(staging.error());
    std::memcpy(staging->mapped(), data, size);
    if (auto flushed = staging->flush(); !flushed) return std::unexpected(flushed.error());

    auto device_buffer = allocator.create_buffer(
        size, usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VMA_MEMORY_USAGE_AUTO);
    if (!device_buffer) return std::unexpected(device_buffer.error());

    const VkBuffer src = staging->handle();
    const VkBuffer dst = device_buffer->handle();
    auto copied = detail::run_one_time_commands(transfer, [&](VkCommandBuffer cmd) {
        VkBufferCopy region{0, 0, size};
        vkCmdCopyBuffer(cmd, src, dst, 1, &region);
    });
    if (!copied) return std::unexpected(copied.error());

    return std::move(*device_buffer);
}

VkDeviceAddress buffer_device_address(VkDevice device, const GpuBuffer& buffer) {
    VkBufferDeviceAddressInfo info{};
    info.sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO;
    info.buffer = buffer.handle();
    return vkGetBufferDeviceAddress(device, &info);
}

#ifdef ENGINE_DESCRIPTOR_SETS_FALLBACK
std::optional<BufferAddressRange> find_buffer_for_address(VkDevice device,
                                                          VkDeviceAddress address) {
    const std::lock_guard<std::mutex> lock(g_address_registry_mutex);
    auto it = g_address_registry.upper_bound({device, address});
    if (it == g_address_registry.begin()) return std::nullopt;
    --it; // greatest (device, base address) <= (device, address)
    if (it->first.first != device || address >= it->first.second + it->second.size) {
        return std::nullopt;
    }
    return BufferAddressRange{it->second.buffer, address - it->first.second};
}
#endif

std::expected<ImageView, core::Error>
create_image_view(VkDevice device, VkImage image, VkFormat format,
                  VkImageAspectFlags aspect, std::uint32_t mip_levels,
                  VkImageViewType view_type, std::uint32_t base_mip,
                  std::uint32_t base_layer, std::uint32_t layer_count,
                  VkComponentMapping components, VkImageUsageFlags usage) {
    VkImageViewCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    info.image = image;
    info.viewType = view_type;
    info.format = format;
    info.components = components;
    info.subresourceRange.aspectMask = aspect;
    info.subresourceRange.baseMipLevel = base_mip;
    info.subresourceRange.levelCount = mip_levels;
    info.subresourceRange.baseArrayLayer = base_layer;
    info.subresourceRange.layerCount = layer_count;
    VkImageViewUsageCreateInfo view_usage{};
    if (usage != 0) {
        view_usage.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_USAGE_CREATE_INFO;
        view_usage.usage = usage;
        info.pNext = &view_usage;
    }

    VkImageView view = VK_NULL_HANDLE;
    if (vkCreateImageView(device, &info, nullptr, &view) != VK_SUCCESS) {
        return fail("create_image_view: vkCreateImageView failed");
    }
    return ImageView{device, view};
}

std::expected<Sampler, core::Error>
create_sampler(VkDevice device, SamplerAddress address, std::uint32_t mip_levels,
               float max_anisotropy, float mip_lod_bias) {
    VkSamplerAddressMode mode = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    switch (address) {
        case SamplerAddress::repeat:          mode = VK_SAMPLER_ADDRESS_MODE_REPEAT; break;
        case SamplerAddress::clamp_to_edge:   mode = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE; break;
        case SamplerAddress::mirrored_repeat: mode = VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT; break;
    }

    VkSamplerCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    info.magFilter = VK_FILTER_LINEAR;
    info.minFilter = VK_FILTER_LINEAR;
    info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    info.addressModeU = mode;
    info.addressModeV = mode;
    info.addressModeW = mode;
    info.maxLod = static_cast<float>(mip_levels);
    // maxSamplerLodBias is at least 2 on every conformant device.
    info.mipLodBias = std::clamp(mip_lod_bias, -2.0F, 2.0F);
    info.anisotropyEnable = max_anisotropy > 0.0F ? VK_TRUE : VK_FALSE;
    info.maxAnisotropy = std::max(max_anisotropy, 1.0F);
    info.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_BLACK;

    VkSampler sampler = VK_NULL_HANDLE;
    if (vkCreateSampler(device, &info, nullptr, &sampler) != VK_SUCCESS) {
        return fail("create_sampler: vkCreateSampler failed");
    }
    return Sampler{device, sampler};
}

std::expected<Sampler, core::Error> create_sampler(VkDevice device, const SamplerDesc& desc) {
    VkSamplerCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    info.magFilter = desc.filter;
    info.minFilter = desc.filter;
    info.mipmapMode = desc.mip_mode;
    info.addressModeU = desc.address;
    info.addressModeV = desc.address;
    info.addressModeW = desc.address;
    info.maxLod = desc.max_lod;
    info.compareEnable = desc.compare ? VK_TRUE : VK_FALSE;
    info.compareOp = desc.compare_op;
    info.borderColor = desc.border;

    VkSampler sampler = VK_NULL_HANDLE;
    if (vkCreateSampler(device, &info, nullptr, &sampler) != VK_SUCCESS) {
        return fail("create_sampler: vkCreateSampler failed");
    }
    return Sampler{device, sampler};
}

} // namespace engine::rhi
