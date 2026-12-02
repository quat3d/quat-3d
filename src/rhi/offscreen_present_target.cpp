#include "engine/rhi/offscreen_present_target.hpp"

#include <array>
#include <format>
#include <utility>

#include "engine/rhi/device.hpp"
#include "engine/rhi/formats.hpp"

namespace engine::rhi {

namespace {

// What Swapchain asks of a window's images: colour attachment for the passes,
// transfer destination for the present copy, transfer source for screenshots.
constexpr VkImageUsageFlags k_usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                                      VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                                      VK_IMAGE_USAGE_TRANSFER_SRC_BIT;

// Every stage that touches a presentable image: rendering (the editor UI)
// and the present / screenshot / capture copies. Acquire's signal is ordered
// after these accesses of every earlier submission, so the image acquired
// is no longer in use by the frame that last drew it.
constexpr VkPipelineStageFlags2 k_image_access_stages =
    VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;

[[nodiscard]] std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{std::move(what)});
}

[[nodiscard]] bool renders_and_copies(VkPhysicalDevice gpu, VkFormat format) {
    VkFormatProperties props{};
    vkGetPhysicalDeviceFormatProperties(gpu, format, &props);
    constexpr VkFormatFeatureFlags k_needed =
        VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT | VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT |
        VK_FORMAT_FEATURE_TRANSFER_SRC_BIT | VK_FORMAT_FEATURE_TRANSFER_DST_BIT;
    return (props.optimalTilingFeatures & k_needed) == k_needed;
}

// Whether images of `format` can be created mutable-format, viewable as the
// formats in `list` (the image parameters a mutable-format swapchain implies).
[[nodiscard]] bool supports_mutable(VkPhysicalDevice gpu, VkFormat format,
                                    const VkImageFormatListCreateInfo& list) {
    VkPhysicalDeviceImageFormatInfo2 query{};
    query.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_FORMAT_INFO_2;
    query.pNext = &list;
    query.format = format;
    query.type = VK_IMAGE_TYPE_2D;
    query.tiling = VK_IMAGE_TILING_OPTIMAL;
    query.usage = k_usage;
    query.flags = VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT;
    VkImageFormatProperties2 props{};
    props.sType = VK_STRUCTURE_TYPE_IMAGE_FORMAT_PROPERTIES_2;
    return vkGetPhysicalDeviceImageFormatProperties2(gpu, &query, &props) == VK_SUCCESS;
}

} // namespace

VkFormat choose_offscreen_present_format(VkPhysicalDevice gpu) {
    if (renders_and_copies(gpu, VK_FORMAT_B8G8R8A8_SRGB)) return VK_FORMAT_B8G8R8A8_SRGB;
    return VK_FORMAT_R8G8B8A8_SRGB;
}

std::expected<OffscreenPresentTarget, core::Error>
OffscreenPresentTarget::create(const Device& device, GpuAllocator& allocator,
                               VkExtent2D window_extent, Options options) {
    if (options.image_count == 0) return fail("offscreen present target: no images requested");
    OffscreenPresentTarget target;
    target.device_ = &device;
    target.allocator_ = &allocator;
    target.options_ = options;
    target.format_ = options.format != VK_FORMAT_UNDEFINED
                         ? options.format
                         : choose_offscreen_present_format(device.physical_device());
    if (!renders_and_copies(device.physical_device(), target.format_)) {
        return fail(std::format("offscreen present target: format {} cannot be rendered to, "
                                "blended and copied",
                                static_cast<int>(target.format_)));
    }
    auto built = target.build(window_extent);
    if (!built) return std::unexpected(built.error());
    return target;
}

std::expected<SwapchainStatus, core::Error>
OffscreenPresentTarget::build(VkExtent2D window_extent) {
    release();
    requested_extent_ = window_extent;
    // A 0x0 window has no images, as a window swapchain has none: the frame
    // loop pauses until the extent is non-zero again.
    if (window_extent.width == 0 || window_extent.height == 0) {
        return SwapchainStatus::zero_extent;
    }
    const VkPhysicalDevice gpu = device_->physical_device();
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(gpu, &props);
    const std::uint32_t max_dim = props.limits.maxImageDimension2D;
    if (window_extent.width > max_dim || window_extent.height > max_dim) {
        return fail(std::format("offscreen present target: {}x{} px exceeds the device's "
                                "{} px image limit",
                                window_extent.width, window_extent.height, max_dim));
    }

    const VkFormat unorm = unorm_of_srgb(format_);
    const std::array<VkFormat, 2> view_formats{format_, unorm};
    VkImageFormatListCreateInfo format_list{};
    format_list.sType = VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO;
    format_list.viewFormatCount = static_cast<std::uint32_t>(view_formats.size());
    format_list.pViewFormats = view_formats.data();
    const bool mutable_format = options_.mutable_format && unorm != VK_FORMAT_UNDEFINED &&
                                supports_mutable(gpu, format_, format_list);

    const VkDevice vk_device = device_->handle();
    for (std::uint32_t i = 0; i < options_.image_count; ++i) {
        auto image =
            mutable_format
                ? allocator_->create_image(format_, window_extent, k_usage, 1, 1,
                                           VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT, view_formats)
                : allocator_->create_image(format_, window_extent, k_usage);
        if (!image) {
            release();
            return fail("offscreen present target: " + image.error().message);
        }
        auto view = create_image_view(vk_device, image->handle(), format_);
        if (!view) {
            release();
            return fail("offscreen present target: " + view.error().message);
        }
        image_handles_.push_back(image->handle());
        view_handles_.push_back(view->handle());
        if (mutable_format) {
            auto unorm_view = create_image_view(vk_device, image->handle(), unorm);
            if (!unorm_view) {
                release();
                return fail("offscreen present target (UNORM view): " +
                            unorm_view.error().message);
            }
            unorm_view_handles_.push_back(unorm_view->handle());
            unorm_views_.push_back(std::move(*unorm_view));
        }
        images_.push_back(std::move(*image));
        views_.push_back(std::move(*view));
    }
    extent_ = window_extent;
    return SwapchainStatus::ready;
}

std::expected<SwapchainStatus, core::Error>
OffscreenPresentTarget::recreate(VkExtent2D window_extent) {
    if (device_ == nullptr) return fail("offscreen present target recreate: no device");
    return build(window_extent);
}

void OffscreenPresentTarget::release() noexcept {
    // Views before the images they borrow.
    unorm_view_handles_.clear();
    view_handles_.clear();
    image_handles_.clear();
    unorm_views_.clear();
    views_.clear();
    images_.clear();
    extent_ = {};
    next_ = 0;
}

VkResult OffscreenPresentTarget::acquire(std::uint64_t /*timeout_ns*/, VkSemaphore image_ready,
                                         std::uint32_t& index) {
    if (images_.empty()) return VK_ERROR_OUT_OF_DATE_KHR; // released: rebuild first
    index = next_;
    next_ = (next_ + 1) % static_cast<std::uint32_t>(images_.size());
    // A window's presentation engine signals the semaphore once the image is
    // released; here an empty submit does, after every earlier access to a
    // presentable image on this queue.
    VkSemaphoreSubmitInfo signal{};
    signal.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO;
    signal.semaphore = image_ready;
    signal.stageMask = k_image_access_stages;
    VkSubmitInfo2 submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2;
    submit.signalSemaphoreInfoCount = 1;
    submit.pSignalSemaphoreInfos = &signal;
    return vkQueueSubmit2(device_->graphics_queue(), 1, &submit, VK_NULL_HANDLE);
}

VkResult OffscreenPresentTarget::present(VkSemaphore render_done, std::uint32_t index,
                                         VkFence present_fence) {
    if (index >= images_.size()) return VK_ERROR_OUT_OF_DATE_KHR;
    // Consumes the render-finished signal (a binary semaphore must be waited
    // before it is signalled again) and signals the present fence once the
    // frame's work up to that signal is done.
    VkSemaphoreSubmitInfo wait{};
    wait.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO;
    wait.semaphore = render_done;
    wait.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    VkSubmitInfo2 submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2;
    submit.waitSemaphoreInfoCount = 1;
    submit.pWaitSemaphoreInfos = &wait;
    return vkQueueSubmit2(device_->graphics_queue(), 1, &submit, present_fence);
}

} // namespace engine::rhi
