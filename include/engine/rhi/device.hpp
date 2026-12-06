#pragma once

#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <span>
#include <string_view>

#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"
#include "engine/rhi/driver_info.hpp"
#include "engine/rhi/queue_selection.hpp"
#include "engine/rhi/texture_caps.hpp"

namespace engine::rhi {

namespace detail {
class SetLayoutRegistry;
}

// Which descriptor model the device was created with. ext_descriptor_buffer is
// the engine's mandated model (CLAUDE.md). classic_sets exists only as the
// ENGINE_DESCRIPTOR_SETS_FALLBACK compatibility path for drivers that do not
// implement VK_EXT_descriptor_buffer (MoltenVK on macOS); without that build
// flag a device lacking the extension is rejected and this is always
// ext_descriptor_buffer.
enum class DescriptorBackend : std::uint8_t { ext_descriptor_buffer, classic_sets };

// Creates the window surface for a freshly created instance (e.g. via
// SDL_Vulkan_CreateSurface). See Device::CreateInfo::create_surface.
using CreateSurfaceFn = std::function<std::expected<VkSurfaceKHR, core::Error>(VkInstance)>;

// Severity of a debug-messenger (validation layer) message.
enum class DebugMessageSeverity : std::uint8_t { warning, error };
// Receives every message the debug messenger reports, after it went to the
// engine log. Called on the thread that made the Vulkan call. The message
// names its message ID (VUID, SYNC-HAZARD-...) as "[ <id> ] <text>" unless the
// layer's text already contains it, so filters work across layer versions.
// See Device::CreateInfo::on_debug_message.
using DebugMessageFn = std::function<void(DebugMessageSeverity, std::string_view message)>;

// Owns the core Vulkan objects: instance, (debug build) debug messenger, the
// window surface (when one was requested), the selected physical device, the
// logical device, and its queues. Move-only RAII wrapper — destroying it tears
// everything down in order.
class Device {
public:
    struct CreateInfo {
        // Instance extensions required by the windowing system (from
        // SDL_Vulkan_GetInstanceExtensions). The device adds debug-utils itself
        // when validation is enabled.
        std::span<const char* const> instance_extensions{};
        // Enable VK_LAYER_KHRONOS_validation + debug messenger. Caller usually
        // passes true in debug builds, false in release.
        bool enable_validation = false;
        // With enable_validation: also run the layer's synchronization
        // validation (VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT),
        // which reports missing or wrong barriers as hazards even on drivers
        // that execute serially (lavapipe). Slow; tests and debugging only.
        bool synchronization_validation = false;
        const char* application_name = "quat-3d";
        // Optional. Called once the instance exists and before a physical
        // device is chosen: only devices with a queue family that can present
        // to the returned surface are considered (a graphics family that also
        // presents is preferred), and present_queue() is valid. The device
        // owns the surface and destroys it before the instance. Leave empty
        // for a surface-less device (tools, tests): present_queue() is then
        // null and queue_families().present is VK_QUEUE_FAMILY_IGNORED.
        CreateSurfaceFn create_surface{};
        // Optional. With validation enabled, also receives every warning- and
        // error-severity message (instance creation and destruction
        // included). The test fixture uses it to fail the running test on a
        // validation error; the engine itself only logs them.
        DebugMessageFn on_debug_message{};
    };

    [[nodiscard]] static std::expected<Device, core::Error> create(const CreateInfo& info);

    Device() = default;
    ~Device();

    Device(Device&& other) noexcept;
    Device& operator=(Device&& other) noexcept;
    Device(const Device&) = delete;
    Device& operator=(const Device&) = delete;

    [[nodiscard]] VkInstance instance() const { return instance_; }
    [[nodiscard]] VkPhysicalDevice physical_device() const { return physical_device_; }
    [[nodiscard]] VkDevice handle() const { return device_; }
    [[nodiscard]] const QueueFamilies& queue_families() const { return queue_families_; }
    [[nodiscard]] VkQueue graphics_queue() const { return graphics_queue_; }
    [[nodiscard]] VkQueue compute_queue() const { return compute_queue_; }
    [[nodiscard]] VkQueue transfer_queue() const { return transfer_queue_; }
    // The queue that presents to surface(): the graphics queue when its family
    // can present (the usual case), else one from queue_families().present.
    // Null for a surface-less device.
    [[nodiscard]] VkQueue present_queue() const { return present_queue_; }
    // The surface created through CreateInfo::create_surface (owned by the
    // device), or null.
    [[nodiscard]] VkSurfaceKHR surface() const { return surface_; }
    // Replaces a lost surface (VK_ERROR_SURFACE_LOST_KHR, issue #234) with a
    // new one from CreateInfo::create_surface: destroys the old surface, makes
    // the new one, and checks the present queue family can still present to
    // it. The caller has released every swapchain on the old surface
    // (Swapchain::release). Fails on a surface-less device, when the window
    // cannot make a surface, or when the selected GPU cannot present to the
    // new one (the window moved to a display only another GPU drives). A new
    // surface that is already lost again is returned, not an error: the
    // swapchain build reports it (SwapchainStatus::surface_lost).
    [[nodiscard]] std::expected<VkSurfaceKHR, core::Error> recreate_surface();
    [[nodiscard]] const VkPhysicalDeviceProperties& properties() const { return properties_; }
    // The driver behind the selected device (logged at creation; driver_info.hpp).
    [[nodiscard]] const DriverInfo& driver() const { return driver_; }
    [[nodiscard]] const VkPhysicalDeviceDescriptorBufferPropertiesEXT&
    descriptor_buffer_properties() const { return descriptor_buffer_props_; }
    // Device limit for anisotropic filtering; 0 when samplerAnisotropy is
    // unsupported (the feature is enabled whenever the device offers it).
    [[nodiscard]] float max_sampler_anisotropy() const { return max_sampler_anisotropy_; }
    // Per-attachment blend state (core independentBlend: every desktop driver
    // and MoltenVK offer it; enabled whenever offered). Weighted blended OIT
    // needs it.
    [[nodiscard]] bool independent_blend() const { return independent_blend_; }
    // Core 1.2 float controls a shader may declare for 32-bit floats.
    // Strict-float shaders (ShaderLoadOptions) declare each one offered:
    // SignedZeroInfNanPreserve (MoltenVK then compiles them without Metal
    // fast math), RoundingModeRTE and DenormPreserve. The last two count only
    // where the device sets them for 32-bit floats independently of the other
    // widths (independence not NONE).
    struct FloatControls32 {
        bool signed_zero_inf_nan_preserve = false;
        bool rounding_rte = false;
        bool denorm_preserve = false;
    };
    [[nodiscard]] FloatControls32 float_controls_f32() const { return float_controls_f32_; }
    // The largest single memory allocation the device allows (core 1.1
    // maxMemoryAllocationSize; at least 1 GiB by the spec).
    [[nodiscard]] VkDeviceSize max_memory_allocation_size() const { return max_memory_allocation_size_; }
    // Indirect-draw features (each enabled whenever offered) for GPU-driven
    // draws: a non-zero firstInstance in indirect commands, several commands
    // per call, and vkCmdDrawIndexedIndirectCount (Vulkan 1.2 drawIndirectCount).
    struct IndirectCaps {
        bool first_instance = false;
        bool multi_draw = false;
        bool count = false;
    };
    // shaderSampledImageArrayNonUniformIndexing (enabled whenever offered).
    [[nodiscard]] bool non_uniform_image_indexing() const { return non_uniform_image_indexing_; }
    // shaderSampledImageArrayDynamicIndexing (enabled whenever offered):
    // arrays of sampled images indexed by a dynamically uniform value (R24.1
    // decals index theirs by a workgroup-uniform slot).
    [[nodiscard]] bool dynamic_image_indexing() const { return dynamic_image_indexing_; }
    [[nodiscard]] IndirectCaps indirect_caps() const {
        if (!simulate_indirect_) return indirect_caps_;
        return {indirect_caps_.first_instance && simulated_indirect_.first_instance,
                indirect_caps_.multi_draw && simulated_indirect_.multi_draw,
                indirect_caps_.count && simulated_indirect_.count};
    }
    // Tests: behave as a device offering only the indirect-draw features set
    // in `caps` (of those it has); simulate_all_indirect() restores them.
    void simulate_indirect_caps(const IndirectCaps& caps) {
        simulated_indirect_ = caps;
        simulate_indirect_ = true;
    }
    void simulate_all_indirect() { simulate_indirect_ = false; }
    // Sampled-texture capabilities of this device (see TransferContext).
    [[nodiscard]] const TextureCaps& texture_caps() const {
        return texture_caps_;
    }
    [[nodiscard]] DescriptorBackend descriptor_backend() const { return descriptor_backend_; }
    [[nodiscard]] bool uses_descriptor_buffer() const {
        return descriptor_backend_ == DescriptorBackend::ext_descriptor_buffer;
    }

    // The bindings of every live DescriptorSetLayout created on this device
    // (rhi-internal; pipeline creation checks set layouts against the
    // shaders with it, #435). Null only for a default-constructed or
    // moved-from Device.
    [[nodiscard]] const std::shared_ptr<detail::SetLayoutRegistry>& set_layout_registry() const {
        return set_layout_registry_;
    }

    // Checks that shader storage images with these declared formats (see
    // LoadedShader::storage_image_formats) can be used on this device: each
    // format must support VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT with optimal
    // tiling, and a storage image without a declared format
    // (VK_FORMAT_UNDEFINED) is refused — the engine does not rely on the
    // optional shaderStorageImage{Read,Write}WithoutFormat features. Called
    // at pipeline creation; `what` names the shader in the error.
    [[nodiscard]] std::expected<void, core::Error>
    check_storage_image_formats(std::span<const VkFormat> formats, std::string_view what) const;

    // Whether shaderStorageImageExtendedFormats is enabled (it is whenever the
    // device offers it): storage images in the extended formats (RG32F, R8,
    // ...) are only defined with it.
    [[nodiscard]] bool storage_image_extended_formats() const {
        return storage_image_extended_formats_ && !simulate_missing_extended_formats_;
    }
    // For passes whose shaders write storage images in extended `formats`:
    // the feature above plus VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT for each.
    // The error names `what` and the missing piece.
    [[nodiscard]] std::expected<void, core::Error>
    require_extended_storage_formats(std::span<const VkFormat> formats,
                                     std::string_view what) const;
    // Tests: behave as a device without the extended storage formats.
    void simulate_missing_extended_storage_formats(bool missing) {
        simulate_missing_extended_formats_ = missing;
    }
    // VK_EXT_memory_budget, enabled whenever offered: VMA then reports the
    // driver's per-heap budget and usage instead of estimates (R4).
    [[nodiscard]] bool memory_budget() const { return memory_budget_; }
    // VK_EXT_device_fault with its deviceFault feature, enabled whenever
    // offered: after VK_ERROR_DEVICE_LOST, vkGetDeviceFaultInfoEXT describes
    // what faulted (issue #110; optional diagnostics only).
    [[nodiscard]] bool device_fault() const { return device_fault_; }
    // Which calibrated-timestamps extension is enabled (whenever offered),
    // for correlating GPU and CPU timestamps (R4 GPU profiling).
    enum class CalibratedTimestamps : std::uint8_t { none, khr, ext };
    [[nodiscard]] CalibratedTimestamps calibrated_timestamps() const {
        return calibrated_timestamps_;
    }

    // Whether the depthClamp feature is enabled (it is whenever offered).
    [[nodiscard]] bool depth_clamp() const {
        return depth_clamp_ && !simulate_missing_depth_clamp_;
    }
    // Tests: behave as a device without depthClamp.
    void simulate_missing_depth_clamp(bool missing) { simulate_missing_depth_clamp_ = missing; }
    // Whether VK_KHR_swapchain_mutable_format is enabled (surface devices
    // whose driver offers it and keeps a format view on its swapchain image,
    // rhi::swapchain_format_views_track_images): the Swapchain then creates
    // its sRGB images mutable-format with a UNORM view each
    // (Swapchain::unorm_image_views).
    [[nodiscard]] bool swapchain_mutable_format() const {
        return swapchain_mutable_format_ && !simulate_missing_swapchain_mutable_format_;
    }
    // Whether VK_EXT_swapchain_maintenance1 is enabled (surface devices whose
    // driver offers it; MoltenVK, Mesa and desktop drivers do): presents can
    // carry a fence (VkSwapchainPresentFenceInfoEXT), so a retired swapchain
    // is destroyed only after its presents are done (#234).
    [[nodiscard]] bool swapchain_maintenance1() const { return swapchain_maintenance1_; }
    // Behave as a device without it (tests; QUAT_NO_MUTABLE_SWAPCHAIN=1
    // exercises the editor UI's copy-composite fallback in the real game).
    void simulate_missing_swapchain_mutable_format(bool missing) {
        simulate_missing_swapchain_mutable_format_ = missing;
    }

private:
    void destroy() noexcept;

    VkInstance               instance_         = VK_NULL_HANDLE;
    VkDebugUtilsMessengerEXT debug_messenger_  = VK_NULL_HANDLE;
    VkSurfaceKHR             surface_          = VK_NULL_HANDLE;
    CreateSurfaceFn          create_surface_{}; // recreate_surface
    VkPhysicalDevice         physical_device_  = VK_NULL_HANDLE;
    VkDevice                 device_           = VK_NULL_HANDLE;
    QueueFamilies            queue_families_{};
    VkQueue                  graphics_queue_   = VK_NULL_HANDLE;
    VkQueue                  compute_queue_    = VK_NULL_HANDLE;
    VkQueue                  transfer_queue_   = VK_NULL_HANDLE;
    VkQueue                  present_queue_    = VK_NULL_HANDLE;
    VkPhysicalDeviceProperties properties_{};
    DriverInfo                 driver_{};
    VkPhysicalDeviceDescriptorBufferPropertiesEXT descriptor_buffer_props_{};
    float                    max_sampler_anisotropy_ = 0.0F;
    bool                     independent_blend_ = false;
    FloatControls32          float_controls_f32_{};
    VkDeviceSize             max_memory_allocation_size_ = VkDeviceSize{1} << 30U;
    IndirectCaps             indirect_caps_{};
    bool                     non_uniform_image_indexing_ = false;
    bool                     dynamic_image_indexing_ = false;
    IndirectCaps             simulated_indirect_{};
    bool                     simulate_indirect_ = false;
    TextureCaps              texture_caps_{};
    DescriptorBackend        descriptor_backend_ = DescriptorBackend::ext_descriptor_buffer;
    bool                     storage_image_extended_formats_ = false;
    bool                     simulate_missing_extended_formats_ = false;
    bool                     depth_clamp_ = false;
    bool                     simulate_missing_depth_clamp_ = false;
    bool                     swapchain_mutable_format_ = false;
    bool                     simulate_missing_swapchain_mutable_format_ = false;
    bool                     swapchain_maintenance1_ = false;
    bool                     memory_budget_ = false;
    bool                     device_fault_ = false;
    CalibratedTimestamps     calibrated_timestamps_ = CalibratedTimestamps::none;
    // CreateInfo::on_debug_message, on the heap: the messenger (and the
    // instance's pNext-chained messenger, used until vkDestroyInstance
    // returns) hold its address as user data, which must survive moves.
    std::unique_ptr<DebugMessageFn> debug_message_fn_;
    std::shared_ptr<detail::SetLayoutRegistry> set_layout_registry_;
};

} // namespace engine::rhi
