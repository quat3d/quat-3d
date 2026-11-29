#pragma once

// FrameFences — the frame loop's in-flight fences and the queue submit that
// signals them (issue #110), behind a small seam (QueueSyncOps) so tests can
// make a submit or a wait fail.
//
// The loop never blocks forever on the GPU:
//   * waits use a finite timeout; expiry is reported as a GPU hang;
//   * a failed submit never leaves its slot's fence reset and unsignalled
//     (nothing would ever signal it, and the next wait on that slot would
//     block): the fence is re-signalled with an empty submit, or recreated
//     signalled when that fails too, and the error is reported;
//   * VK_ERROR_DEVICE_LOST from any call is reported as such, and later
//     waits return it at once instead of touching the lost device.
// The first fault is kept (fault()); the frame loop stops on it and takes the
// device-loss path (device_loss.hpp).

#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include <vulkan/vulkan.h>

namespace quat::app {

enum class GpuFaultKind : std::uint8_t {
    device_lost,   // VK_ERROR_DEVICE_LOST
    hang,          // a fence wait ran past the timeout
    submit_failed, // vkQueueSubmit2 failed (out of memory, ...)
    sync_failed,   // a wait / reset / acquire / present failed otherwise
};

[[nodiscard]] const char* gpu_fault_kind_name(GpuFaultKind kind);

struct GpuFault {
    GpuFaultKind kind = GpuFaultKind::sync_failed;
    VkResult     result = VK_SUCCESS;
    std::string  call; // the Vulkan call that reported it, e.g. "vkQueueSubmit2"
};

// The fault a failed `call` reports: device_lost for VK_ERROR_DEVICE_LOST,
// hang for VK_TIMEOUT, otherwise `otherwise`.
[[nodiscard]] GpuFault classify_gpu_fault(VkResult result, std::string call,
                                          GpuFaultKind otherwise = GpuFaultKind::sync_failed);

// One line for the log: kind, call and VkResult.
[[nodiscard]] std::string describe_gpu_fault(const GpuFault& fault);

// What the frame loop does after vkAcquireNextImageKHR (FrameFences::after_acquire).
enum class AcquireVerdict : std::uint8_t {
    ok,       // an image was acquired (VK_SUCCESS / VK_SUBOPTIMAL_KHR)
    recreate, // VK_ERROR_OUT_OF_DATE_KHR: rebuild the swapchain, skip the frame
    rebuild_surface, // VK_ERROR_SURFACE_LOST_KHR: new surface, then swapchain (#234)
    retry,    // timed out while the GPU is idle: presentation is blocked, try again
    fault,    // a GPU fault (fault() holds it): stop rendering
};

// The Vulkan calls FrameFences makes, overridable by tests (fault injection).
class QueueSyncOps {
public:
    QueueSyncOps() = default;
    QueueSyncOps(const QueueSyncOps&) = delete;
    QueueSyncOps& operator=(const QueueSyncOps&) = delete;
    virtual ~QueueSyncOps() = default;

    [[nodiscard]] virtual VkResult create_fence(bool signaled, VkFence* out) = 0;
    virtual void                   destroy_fence(VkFence fence) = 0;
    [[nodiscard]] virtual VkResult wait_fence(VkFence fence, std::uint64_t timeout_ns) = 0;
    [[nodiscard]] virtual VkResult reset_fence(VkFence fence) = 0;
    // vkQueueSubmit2 on the frame queue; `submits` may be empty (a fence-only
    // submit, signalled once all earlier work on the queue completes).
    [[nodiscard]] virtual VkResult submit(std::span<const VkSubmitInfo2> submits,
                                          VkFence fence) = 0;
    // vkQueueWaitIdle on the present queue: after the frame fences were
    // waited (bounded), this only waits out queued presents.
    [[nodiscard]] virtual VkResult present_queue_wait_idle() = 0;
};

// The real calls on `device` / `queue`; presents go to `present_queue`.
[[nodiscard]] std::unique_ptr<QueueSyncOps>
make_vulkan_queue_sync_ops(VkDevice device, VkQueue queue, VkQueue present_queue);

class FrameFences {
public:
    // A frame that is still running after this long is a GPU hang. Far
    // above any real frame (a TDR resets the GPU after about 2 s on Windows),
    // and above a heavy frame on a software rasteriser (lavapipe in CI).
    static constexpr std::uint64_t k_default_timeout_ns = 10'000'000'000ULL;

    FrameFences() = default;
    ~FrameFences();
    FrameFences(const FrameFences&) = delete;
    FrameFences& operator=(const FrameFences&) = delete;
    FrameFences(FrameFences&&) = delete;
    FrameFences& operator=(FrameFences&&) = delete;

    // `slots` fences, created signalled. Waits time out after `timeout_ns`.
    [[nodiscard]] std::expected<void, GpuFault> create(std::unique_ptr<QueueSyncOps> ops,
                                                       std::uint32_t slots,
                                                       std::uint64_t timeout_ns);
    // Destroys the fences (the caller has idled the device). Idempotent.
    void destroy();

    // Waits for `slot`'s last submission to finish.
    [[nodiscard]] std::expected<void, GpuFault> wait(std::uint32_t slot);
    // Waits for every slot (each with the finite timeout): all submitted frames
    // are done. Call before an operation that idles the device without a
    // timeout, or that needs every frame done without one (a swapchain or
    // surface rebuild, #234), so a hung GPU is reported as a hang instead of
    // blocking there.
    [[nodiscard]] std::expected<void, GpuFault> wait_all();
    // Unsignals `slot`'s fence before recording into it.
    [[nodiscard]] std::expected<void, GpuFault> reset(std::uint32_t slot);
    // Submits `info` signalling `slot`'s fence. On failure the fence is left
    // signalled (see the header comment) and the fault returned.
    [[nodiscard]] std::expected<void, GpuFault> submit(std::uint32_t slot,
                                                       const VkSubmitInfo2& info);

    // Classifies vkAcquireNextImageKHR's `result`. The acquire must use
    // timeout_ns() as its timeout: with a hung GPU and a two-image FIFO
    // swapchain, the loop would otherwise block in acquire (waiting for an
    // image the presentation engine never releases) before it reaches a
    // bounded fence wait. A timeout is ambiguous, though: a compositor that
    // stopped presenting (a hidden Wayland window) withholds images too. The
    // fence of the last submitted frame (`last_slot`) decides: still running
    // after another timeout_ns() is a GPU hang; finished means the GPU is
    // fine and presentation is blocked, so the frame is skipped (retry).
    [[nodiscard]] AcquireVerdict after_acquire(VkResult result, std::uint32_t last_slot);
    // The timeout for the next vkAcquireNextImageKHR: timeout_ns(), or
    // k_blocked_acquire_timeout_ns while presentation is blocked (the last
    // acquire timed out with the GPU idle), so a hidden window does not stall
    // event handling and remote control for timeout_ns() every frame. Hang
    // detection is unaffected: after_acquire still waits timeout_ns() on the
    // last frame's fence.
    [[nodiscard]] std::uint64_t acquire_timeout_ns() const {
        return presentation_blocked_ ? k_blocked_acquire_timeout_ns : timeout_ns_;
    }
    static constexpr std::uint64_t k_blocked_acquire_timeout_ns = 50'000'000ULL; // 50 ms

    // ---- Present fences (#234) ------------------------------------------
    // The frame fences cover queue submits, not the presents that follow
    // them, yet a swapchain (or its surface) may only be destroyed once its
    // presents are done (VUID-vkDestroySwapchainKHR-swapchain-01282). With
    // VK_EXT_swapchain_maintenance1 each present carries a fence
    // (VkSwapchainPresentFenceInfoEXT) waited with the finite timeout; without
    // it, the present queue is idled once the frame fences are done.
    //
    // Creates one present fence per slot (call after create()); `enabled`
    // false leaves presents unfenced.
    [[nodiscard]] std::expected<void, GpuFault> enable_present_fences(bool enabled);
    [[nodiscard]] bool present_fences_enabled() const { return !present_fences_.empty(); }
    // The fence to chain onto `slot`'s next present (null when unfenced).
    // The slot's previous present is waited out first and its fence reset.
    [[nodiscard]] std::expected<VkFence, GpuFault> present_fence(std::uint32_t slot);
    // After vkQueuePresentKHR on `slot` returned `result`: presented
    // (SUCCESS / SUBOPTIMAL) means its fence will signal; any other result
    // leaves that unknown, so the next wait idles the present queue instead.
    void presented(std::uint32_t slot, VkResult result);
    // Every present is done (call after wait_all()): the pending present
    // fences are waited (finite timeout), or the present queue is idled when
    // presents are unfenced or a fence's state is unknown.
    [[nodiscard]] std::expected<void, GpuFault> drain_presents();

    // Records a fault found outside these calls (acquire, present) so it is
    // reported like the others. Returns it.
    std::unexpected<GpuFault> report(GpuFault fault);

    // The first fault, if any.
    [[nodiscard]] const std::optional<GpuFault>& fault() const { return fault_; }
    [[nodiscard]] VkFence fence(std::uint32_t slot) const { return fences_[slot]; }
    [[nodiscard]] std::uint64_t timeout_ns() const { return timeout_ns_; }

private:
    // After a device loss or a hang the GPU is not waited on again.
    [[nodiscard]] bool gpu_unusable() const;
    // Leaves `slot`'s fence signalled after a failed submit.
    void resignal(std::uint32_t slot);

    enum class PresentState : std::uint8_t { idle, fenced, unknown };
    // Waits out `slot`'s last present and resets its fence.
    [[nodiscard]] std::expected<void, GpuFault> settle_present(std::uint32_t slot);
    [[nodiscard]] std::expected<void, GpuFault> idle_present_queue();

    std::unique_ptr<QueueSyncOps> ops_;
    std::vector<VkFence>          fences_;
    std::vector<VkFence>          present_fences_; // one per slot; empty: unfenced
    std::vector<PresentState>     present_states_;
    bool                          unfenced_presents_ = false; // presents since the last idle
    std::uint64_t                 timeout_ns_ = k_default_timeout_ns;
    std::optional<GpuFault>       fault_;
    bool                          presentation_blocked_ = false;
};

} // namespace quat::app
