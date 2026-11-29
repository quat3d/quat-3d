#include "app/frame_sync.hpp"

#include <cstdio>
#include <utility>

namespace quat::app {
namespace {

class VulkanQueueSyncOps final : public QueueSyncOps {
public:
    VulkanQueueSyncOps(VkDevice device, VkQueue queue, VkQueue present_queue)
        : device_(device), queue_(queue), present_queue_(present_queue) {}

    VkResult create_fence(bool signaled, VkFence* out) override {
        VkFenceCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        info.flags = signaled ? VK_FENCE_CREATE_SIGNALED_BIT : 0U;
        return vkCreateFence(device_, &info, nullptr, out);
    }
    void destroy_fence(VkFence fence) override { vkDestroyFence(device_, fence, nullptr); }
    VkResult wait_fence(VkFence fence, std::uint64_t timeout_ns) override {
        return vkWaitForFences(device_, 1, &fence, VK_TRUE, timeout_ns);
    }
    VkResult reset_fence(VkFence fence) override { return vkResetFences(device_, 1, &fence); }
    VkResult submit(std::span<const VkSubmitInfo2> submits, VkFence fence) override {
        return vkQueueSubmit2(queue_, static_cast<std::uint32_t>(submits.size()),
                              submits.empty() ? nullptr : submits.data(), fence);
    }
    VkResult present_queue_wait_idle() override {
        return present_queue_ == VK_NULL_HANDLE ? VK_SUCCESS : vkQueueWaitIdle(present_queue_);
    }

private:
    VkDevice device_;
    VkQueue  queue_;
    VkQueue  present_queue_;
};

} // namespace

const char* gpu_fault_kind_name(GpuFaultKind kind) {
    switch (kind) {
    case GpuFaultKind::device_lost: return "GPU device lost";
    case GpuFaultKind::hang: return "GPU hang (fence wait timed out)";
    case GpuFaultKind::submit_failed: return "GPU submit failed";
    case GpuFaultKind::sync_failed: return "GPU synchronisation failed";
    }
    return "GPU fault";
}

GpuFault classify_gpu_fault(VkResult result, std::string call, GpuFaultKind otherwise) {
    GpuFaultKind kind = otherwise;
    if (result == VK_ERROR_DEVICE_LOST) {
        kind = GpuFaultKind::device_lost;
    } else if (result == VK_TIMEOUT) {
        kind = GpuFaultKind::hang;
    }
    return GpuFault{kind, result, std::move(call)};
}

std::string describe_gpu_fault(const GpuFault& fault) {
    return std::string(gpu_fault_kind_name(fault.kind)) + ": " + fault.call + " returned " +
           std::to_string(static_cast<int>(fault.result));
}

std::unique_ptr<QueueSyncOps> make_vulkan_queue_sync_ops(VkDevice device, VkQueue queue,
                                                        VkQueue present_queue) {
    return std::make_unique<VulkanQueueSyncOps>(device, queue, present_queue);
}

FrameFences::~FrameFences() {
    destroy();
}

std::expected<void, GpuFault> FrameFences::create(std::unique_ptr<QueueSyncOps> ops,
                                                  std::uint32_t slots,
                                                  std::uint64_t timeout_ns) {
    destroy();
    ops_ = std::move(ops);
    timeout_ns_ = timeout_ns;
    fault_.reset();
    fences_.assign(slots, VK_NULL_HANDLE);
    for (VkFence& f : fences_) {
        if (const VkResult r = ops_->create_fence(true, &f); r != VK_SUCCESS) {
            f = VK_NULL_HANDLE;
            return std::unexpected(classify_gpu_fault(r, "vkCreateFence"));
        }
    }
    return {};
}

void FrameFences::destroy() {
    if (ops_) {
        for (VkFence f : fences_) {
            if (f != VK_NULL_HANDLE) ops_->destroy_fence(f);
        }
        for (VkFence f : present_fences_) {
            if (f != VK_NULL_HANDLE) ops_->destroy_fence(f);
        }
    }
    fences_.clear();
    present_fences_.clear();
    present_states_.clear();
    unfenced_presents_ = false;
}

std::expected<void, GpuFault> FrameFences::enable_present_fences(bool enabled) {
    for (VkFence f : present_fences_) {
        if (f != VK_NULL_HANDLE) ops_->destroy_fence(f);
    }
    present_fences_.clear();
    present_states_.clear();
    if (!enabled) return {};
    // Unsignalled: a present fence is signalled by its present.
    present_fences_.assign(fences_.size(), VK_NULL_HANDLE);
    present_states_.assign(fences_.size(), PresentState::idle);
    for (VkFence& f : present_fences_) {
        if (const VkResult r = ops_->create_fence(false, &f); r != VK_SUCCESS) {
            f = VK_NULL_HANDLE;
            return std::unexpected(classify_gpu_fault(r, "vkCreateFence"));
        }
    }
    return {};
}

std::expected<void, GpuFault> FrameFences::idle_present_queue() {
    if (gpu_unusable()) return std::unexpected(*fault_);
    const VkResult r = ops_->present_queue_wait_idle();
    if (r != VK_SUCCESS) return report(classify_gpu_fault(r, "vkQueueWaitIdle (present)"));
    unfenced_presents_ = false;
    return {};
}

std::expected<void, GpuFault> FrameFences::settle_present(std::uint32_t slot) {
    switch (present_states_[slot]) {
    case PresentState::idle: return {};
    case PresentState::fenced:
        if (gpu_unusable()) return std::unexpected(*fault_);
        if (const VkResult r = ops_->wait_fence(present_fences_[slot], timeout_ns_);
            r != VK_SUCCESS) {
            return report(classify_gpu_fault(r, "vkWaitForFences (present)"));
        }
        break;
    case PresentState::unknown:
        // The fence may or may not signal: once the queue is idle it is
        // settled either way, and resetting it is valid.
        if (auto idle = idle_present_queue(); !idle) return idle;
        break;
    }
    if (const VkResult r = ops_->reset_fence(present_fences_[slot]); r != VK_SUCCESS) {
        return report(classify_gpu_fault(r, "vkResetFences (present)"));
    }
    present_states_[slot] = PresentState::idle;
    return {};
}

std::expected<VkFence, GpuFault> FrameFences::present_fence(std::uint32_t slot) {
    if (present_fences_.empty()) return VkFence{VK_NULL_HANDLE};
    if (auto settled = settle_present(slot); !settled) return std::unexpected(settled.error());
    return present_fences_[slot];
}

void FrameFences::presented(std::uint32_t slot, VkResult result) {
    if (present_fences_.empty()) {
        unfenced_presents_ = true;
        return;
    }
    present_states_[slot] = result == VK_SUCCESS || result == VK_SUBOPTIMAL_KHR
                                ? PresentState::fenced
                                : PresentState::unknown;
}

std::expected<void, GpuFault> FrameFences::drain_presents() {
    if (unfenced_presents_) {
        if (auto idle = idle_present_queue(); !idle) return idle;
    }
    for (std::uint32_t slot = 0; slot < present_states_.size(); ++slot) {
        if (auto settled = settle_present(slot); !settled) return settled;
    }
    return {};
}

bool FrameFences::gpu_unusable() const {
    return fault_ &&
           (fault_->kind == GpuFaultKind::device_lost || fault_->kind == GpuFaultKind::hang);
}

std::unexpected<GpuFault> FrameFences::report(GpuFault fault) {
    if (!fault_) fault_ = fault;
    return std::unexpected(std::move(fault));
}

std::expected<void, GpuFault> FrameFences::wait(std::uint32_t slot) {
    if (gpu_unusable()) return std::unexpected(*fault_);
    const VkResult r = ops_->wait_fence(fences_[slot], timeout_ns_);
    if (r == VK_SUCCESS) return {};
    return report(classify_gpu_fault(r, "vkWaitForFences"));
}

std::expected<void, GpuFault> FrameFences::wait_all() {
    for (std::uint32_t slot = 0; slot < fences_.size(); ++slot) {
        if (auto waited = wait(slot); !waited) return waited;
    }
    return {};
}

std::expected<void, GpuFault> FrameFences::reset(std::uint32_t slot) {
    if (gpu_unusable()) return std::unexpected(*fault_);
    const VkResult r = ops_->reset_fence(fences_[slot]);
    if (r == VK_SUCCESS) return {};
    return report(classify_gpu_fault(r, "vkResetFences"));
}

std::expected<void, GpuFault> FrameFences::submit(std::uint32_t slot, const VkSubmitInfo2& info) {
    const VkResult r = ops_->submit(std::span<const VkSubmitInfo2>(&info, 1), fences_[slot]);
    if (r == VK_SUCCESS) return {};
    // The batch was not queued, so nothing will signal the fence the caller
    // reset for it: leave it signalled before reporting.
    resignal(slot);
    return report(classify_gpu_fault(r, "vkQueueSubmit2", GpuFaultKind::submit_failed));
}

AcquireVerdict FrameFences::after_acquire(VkResult result, std::uint32_t last_slot) {
    if (result == VK_SUCCESS || result == VK_SUBOPTIMAL_KHR) {
        presentation_blocked_ = false;
        return AcquireVerdict::ok;
    }
    if (result == VK_ERROR_OUT_OF_DATE_KHR) return AcquireVerdict::recreate;
    if (result == VK_ERROR_SURFACE_LOST_KHR) return AcquireVerdict::rebuild_surface;
    if (result == VK_TIMEOUT || result == VK_NOT_READY) {
        // Is the GPU still working on the last frame? wait() reports a hang
        // (or a device loss) itself when it is.
        if (!wait(last_slot)) return AcquireVerdict::fault;
        if (!presentation_blocked_) {
            std::fprintf(stderr,
                         "[warn] vkAcquireNextImageKHR timed out with the GPU idle (presentation "
                         "blocked, e.g. a hidden window); skipping frames until it resumes\n");
        }
        presentation_blocked_ = true;
        return AcquireVerdict::retry;
    }
    (void)report(classify_gpu_fault(result, "vkAcquireNextImageKHR"));
    return AcquireVerdict::fault;
}

void FrameFences::resignal(std::uint32_t slot) {
    // A fence-only submit signals once the queue's earlier work is done.
    if (ops_->submit({}, fences_[slot]) == VK_SUCCESS) return;
    // The queue refuses work too (device lost, out of memory): replace the
    // fence with one created signalled.
    VkFence fresh = VK_NULL_HANDLE;
    if (const VkResult r = ops_->create_fence(true, &fresh); r != VK_SUCCESS) {
        // Nothing left to signal with. The fault is reported by the caller,
        // and the loop stops on it, so this fence is never waited on again.
        std::fprintf(stderr, "[error] could not re-create frame fence %u (%d)\n", slot,
                     static_cast<int>(r));
        return;
    }
    ops_->destroy_fence(fences_[slot]);
    fences_[slot] = fresh;
}

} // namespace quat::app
