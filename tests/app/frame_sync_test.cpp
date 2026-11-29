// Issue #110: the frame loop's fences never leave it blocked. A fake queue
// (QueueSyncOps) stands in for the GPU: it tracks each fence's state and
// records a wait on a fence nothing will ever signal — the hang the issue
// describes — instead of blocking the test.

#include <bit>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "app/frame_sync.hpp"

namespace {

using quat::app::FrameFences;
using quat::app::GpuFault;
using quat::app::GpuFaultKind;
using quat::app::QueueSyncOps;

struct FakeGpu {
    struct Fence {
        bool signaled = false;
        bool pending = false; // a queued submit will signal it
        bool alive = true;
    };
    std::vector<Fence> fences;

    VkResult submit_result = VK_SUCCESS;       // submits with work
    VkResult empty_submit_result = VK_SUCCESS; // fence-only submits
    VkResult wait_result = VK_SUCCESS;         // forced result of the next waits
    bool     hung = false;                     // queued work never finishes

    int           waits = 0;
    bool          waited_forever = false; // a wait no submit would ever end
    std::uint64_t last_timeout = 0;
    std::vector<VkFence> waited;          // every fence waited, in order

    int      queue_idles = 0;              // present_queue_wait_idle calls
    VkResult queue_idle_result = VK_SUCCESS;
    int      created_unsignalled = 0;      // fences created unsignalled (present fences)
};

// Fake handles are fence indices + 1 (a non-dispatchable handle is 64 bits:
// a pointer or a uint64_t, depending on the platform).
[[nodiscard]] VkFence to_handle(std::size_t index) {
    return std::bit_cast<VkFence>(static_cast<std::uint64_t>(index + 1));
}

[[nodiscard]] std::size_t to_index(VkFence fence) {
    return static_cast<std::size_t>(std::bit_cast<std::uint64_t>(fence) - 1);
}

class FakeOps final : public QueueSyncOps {
public:
    explicit FakeOps(FakeGpu& gpu) : gpu_(gpu) {}

    VkResult create_fence(bool signaled, VkFence* out) override {
        if (!signaled) ++gpu_.created_unsignalled;
        gpu_.fences.push_back({.signaled = signaled});
        *out = to_handle(gpu_.fences.size() - 1);
        return VK_SUCCESS;
    }
    void destroy_fence(VkFence fence) override { gpu_.fences[to_index(fence)].alive = false; }
    VkResult wait_fence(VkFence fence, std::uint64_t timeout_ns) override {
        ++gpu_.waits;
        gpu_.waited.push_back(fence);
        gpu_.last_timeout = timeout_ns;
        if (gpu_.wait_result != VK_SUCCESS) return gpu_.wait_result;
        FakeGpu::Fence& f = gpu_.fences[to_index(fence)];
        EXPECT_TRUE(f.alive) << "waited on a destroyed fence";
        if (f.signaled) return VK_SUCCESS;
        if (f.pending && !gpu_.hung) {
            f.signaled = true; // the GPU finished the work
            f.pending = false;
            return VK_SUCCESS;
        }
        if (!f.pending) gpu_.waited_forever = true; // nothing will ever signal it
        return VK_TIMEOUT;
    }
    VkResult reset_fence(VkFence fence) override {
        gpu_.fences[to_index(fence)].signaled = false;
        return VK_SUCCESS;
    }
    VkResult submit(std::span<const VkSubmitInfo2> submits, VkFence fence) override {
        const VkResult r = submits.empty() ? gpu_.empty_submit_result : gpu_.submit_result;
        if (r == VK_SUCCESS) gpu_.fences[to_index(fence)].pending = true;
        return r;
    }
    VkResult present_queue_wait_idle() override {
        ++gpu_.queue_idles;
        if (gpu_.queue_idle_result != VK_SUCCESS) return gpu_.queue_idle_result;
        for (FakeGpu::Fence& f : gpu_.fences) { // every queued present completes
            if (f.pending) {
                f.signaled = true;
                f.pending = false;
            }
        }
        return VK_SUCCESS;
    }

private:
    FakeGpu& gpu_;
};

constexpr std::uint64_t k_timeout = 2'000'000'000ULL;

[[nodiscard]] VkSubmitInfo2 frame_submit() {
    VkSubmitInfo2 info{};
    info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2;
    return info;
}

// One slot through wait -> reset -> submit, as FrameRenderer runs it.
void begin_frame(FrameFences& fences, std::uint32_t slot) {
    ASSERT_TRUE(fences.wait(slot).has_value());
    ASSERT_TRUE(fences.reset(slot).has_value());
}

TEST(FrameFences, NormalFramesWaitWithTheFiniteTimeout) {
    FakeGpu gpu;
    FrameFences fences;
    ASSERT_TRUE(fences.create(std::make_unique<FakeOps>(gpu), 2, k_timeout).has_value());
    for (std::uint32_t frame = 0; frame < 6; ++frame) {
        const std::uint32_t slot = frame % 2;
        begin_frame(fences, slot);
        ASSERT_TRUE(fences.submit(slot, frame_submit()).has_value());
    }
    EXPECT_EQ(gpu.last_timeout, k_timeout) << "never UINT64_MAX";
    EXPECT_FALSE(gpu.waited_forever);
    EXPECT_FALSE(fences.fault().has_value());
}

TEST(FrameFences, WaitForSlotReturnsAfterAFailedSubmit) {
    FakeGpu gpu;
    FrameFences fences;
    ASSERT_TRUE(fences.create(std::make_unique<FakeOps>(gpu), 2, k_timeout).has_value());
    begin_frame(fences, 0);
    gpu.submit_result = VK_ERROR_OUT_OF_DEVICE_MEMORY;
    const auto submitted = fences.submit(0, frame_submit());
    ASSERT_FALSE(submitted.has_value());
    EXPECT_EQ(submitted.error().kind, GpuFaultKind::submit_failed);
    EXPECT_EQ(submitted.error().result, VK_ERROR_OUT_OF_DEVICE_MEMORY);
    EXPECT_EQ(submitted.error().call, "vkQueueSubmit2");

    // The slot comes round again: the wait returns, it does not hang on the
    // fence the failed frame reset.
    EXPECT_TRUE(fences.wait(0).has_value());
    EXPECT_FALSE(gpu.waited_forever);
    ASSERT_TRUE(fences.fault().has_value());
    EXPECT_EQ(fences.fault()->kind, GpuFaultKind::submit_failed);
}

TEST(FrameFences, FenceIsRecreatedSignalledWhenTheQueueRefusesAnEmptySubmit) {
    FakeGpu gpu;
    FrameFences fences;
    ASSERT_TRUE(fences.create(std::make_unique<FakeOps>(gpu), 2, k_timeout).has_value());
    begin_frame(fences, 1);
    const VkFence before = fences.fence(1);
    gpu.submit_result = VK_ERROR_OUT_OF_HOST_MEMORY;
    gpu.empty_submit_result = VK_ERROR_OUT_OF_HOST_MEMORY;
    ASSERT_FALSE(fences.submit(1, frame_submit()).has_value());

    EXPECT_NE(fences.fence(1), before);
    EXPECT_FALSE(gpu.fences[to_index(before)].alive) << "the unsignalled fence is destroyed";
    EXPECT_TRUE(fences.wait(1).has_value());
    EXPECT_FALSE(gpu.waited_forever);
}

TEST(FrameFences, DeviceLostOnSubmitIsReportedAndNeverWaitedOn) {
    FakeGpu gpu;
    FrameFences fences;
    ASSERT_TRUE(fences.create(std::make_unique<FakeOps>(gpu), 2, k_timeout).has_value());
    begin_frame(fences, 0);
    gpu.submit_result = VK_ERROR_DEVICE_LOST;
    gpu.empty_submit_result = VK_ERROR_DEVICE_LOST;
    const auto submitted = fences.submit(0, frame_submit());
    ASSERT_FALSE(submitted.has_value());
    EXPECT_EQ(submitted.error().kind, GpuFaultKind::device_lost);

    const int waits = gpu.waits;
    for (const std::uint32_t slot : {0U, 1U}) {
        const auto waited = fences.wait(slot);
        ASSERT_FALSE(waited.has_value());
        EXPECT_EQ(waited.error().kind, GpuFaultKind::device_lost);
    }
    EXPECT_EQ(gpu.waits, waits) << "the lost device is not waited on";
    EXPECT_FALSE(gpu.waited_forever);
}

TEST(FrameFences, DeviceLostOnWaitIsReported) {
    FakeGpu gpu;
    FrameFences fences;
    ASSERT_TRUE(fences.create(std::make_unique<FakeOps>(gpu), 2, k_timeout).has_value());
    gpu.wait_result = VK_ERROR_DEVICE_LOST;
    const auto waited = fences.wait(0);
    ASSERT_FALSE(waited.has_value());
    EXPECT_EQ(waited.error().kind, GpuFaultKind::device_lost);
    EXPECT_EQ(waited.error().call, "vkWaitForFences");
    EXPECT_FALSE(fences.reset(0).has_value()) << "no reset after a device loss";
}

TEST(FrameFences, AFrameThatNeverFinishesIsAHang) {
    FakeGpu gpu;
    FrameFences fences;
    ASSERT_TRUE(fences.create(std::make_unique<FakeOps>(gpu), 2, k_timeout).has_value());
    begin_frame(fences, 0);
    ASSERT_TRUE(fences.submit(0, frame_submit()).has_value());
    gpu.hung = true; // e.g. a material shader looping forever
    const auto waited = fences.wait(0);
    ASSERT_FALSE(waited.has_value());
    EXPECT_EQ(waited.error().kind, GpuFaultKind::hang);
    EXPECT_EQ(gpu.last_timeout, k_timeout);
    const int waits = gpu.waits;
    EXPECT_FALSE(fences.wait(1).has_value()) << "a hung GPU is not waited on again";
    EXPECT_EQ(gpu.waits, waits);
}

TEST(FrameFences, WaitAllWaitsForEverySlot) {
    FakeGpu gpu;
    FrameFences fences;
    ASSERT_TRUE(fences.create(std::make_unique<FakeOps>(gpu), 2, k_timeout).has_value());
    for (std::uint32_t slot = 0; slot < 2; ++slot) {
        begin_frame(fences, slot);
        ASSERT_TRUE(fences.submit(slot, frame_submit()).has_value());
    }
    ASSERT_TRUE(fences.wait_all().has_value());
    for (const FakeGpu::Fence& f : gpu.fences) EXPECT_TRUE(f.signaled);
    EXPECT_EQ(gpu.last_timeout, k_timeout);
    EXPECT_FALSE(fences.fault().has_value());
}

// The wait before a swapchain recreate: a GPU that hangs during a resize is
// reported as a hang (vkDeviceWaitIdle would block without a timeout).
TEST(FrameFences, WaitAllReportsAHungFrame) {
    FakeGpu gpu;
    FrameFences fences;
    ASSERT_TRUE(fences.create(std::make_unique<FakeOps>(gpu), 2, k_timeout).has_value());
    begin_frame(fences, 1);
    ASSERT_TRUE(fences.submit(1, frame_submit()).has_value());
    gpu.hung = true;
    const auto idle = fences.wait_all();
    ASSERT_FALSE(idle.has_value());
    EXPECT_EQ(idle.error().kind, GpuFaultKind::hang);
    ASSERT_TRUE(fences.fault().has_value());
    EXPECT_EQ(fences.fault()->kind, GpuFaultKind::hang);
    EXPECT_FALSE(gpu.waited_forever);
}

TEST(FrameFences, TheFirstFaultIsKept) {
    FakeGpu gpu;
    FrameFences fences;
    ASSERT_TRUE(fences.create(std::make_unique<FakeOps>(gpu), 2, k_timeout).has_value());
    (void)fences.report(quat::app::classify_gpu_fault(VK_ERROR_DEVICE_LOST, "vkQueuePresentKHR"));
    (void)fences.report(
        quat::app::classify_gpu_fault(VK_ERROR_OUT_OF_DATE_KHR, "vkAcquireNextImageKHR"));
    ASSERT_TRUE(fences.fault().has_value());
    EXPECT_EQ(fences.fault()->kind, GpuFaultKind::device_lost);
    EXPECT_EQ(fences.fault()->call, "vkQueuePresentKHR");
}

// Review of #123: the swapchain acquire is bounded too. With a hung GPU and a
// two-image FIFO swapchain the loop would block in acquire before reaching a
// fence wait; a timeout there is a hang only if the last frame is still on
// the GPU (a hidden window also withholds images, with the GPU idle).
TEST(FrameFences, AcquireTimeoutWithTheLastFrameStillRunningIsAHang) {
    FakeGpu gpu;
    FrameFences fences;
    ASSERT_TRUE(fences.create(std::make_unique<FakeOps>(gpu), 2, k_timeout).has_value());
    begin_frame(fences, 0);
    ASSERT_TRUE(fences.submit(0, frame_submit()).has_value());
    gpu.hung = true;
    EXPECT_EQ(fences.after_acquire(VK_TIMEOUT, 0), quat::app::AcquireVerdict::fault);
    ASSERT_TRUE(fences.fault().has_value());
    EXPECT_EQ(fences.fault()->kind, GpuFaultKind::hang);
    EXPECT_EQ(gpu.last_timeout, k_timeout);
}

TEST(FrameFences, AcquireTimeoutWithTheGpuIdleRetries) {
    FakeGpu gpu;
    FrameFences fences;
    ASSERT_TRUE(fences.create(std::make_unique<FakeOps>(gpu), 2, k_timeout).has_value());
    begin_frame(fences, 0);
    ASSERT_TRUE(fences.submit(0, frame_submit()).has_value()); // finishes normally
    EXPECT_EQ(fences.after_acquire(VK_TIMEOUT, 0), quat::app::AcquireVerdict::retry);
    EXPECT_EQ(fences.after_acquire(VK_NOT_READY, 0), quat::app::AcquireVerdict::retry);
    EXPECT_FALSE(fences.fault().has_value()) << "blocked presentation is not a GPU fault";
    // While blocked, acquires use a short timeout so the loop stays responsive;
    // an acquired image restores the full one.
    EXPECT_EQ(fences.acquire_timeout_ns(), FrameFences::k_blocked_acquire_timeout_ns);
    EXPECT_EQ(fences.after_acquire(VK_SUCCESS, 0), quat::app::AcquireVerdict::ok);
    EXPECT_EQ(fences.acquire_timeout_ns(), k_timeout);
}

TEST(FrameFences, AcquireResultsMapToTheirVerdicts) {
    using quat::app::AcquireVerdict;
    FakeGpu gpu;
    FrameFences fences;
    ASSERT_TRUE(fences.create(std::make_unique<FakeOps>(gpu), 2, k_timeout).has_value());
    EXPECT_EQ(fences.acquire_timeout_ns(), k_timeout);
    EXPECT_EQ(fences.after_acquire(VK_SUCCESS, 1), AcquireVerdict::ok);
    EXPECT_EQ(fences.after_acquire(VK_SUBOPTIMAL_KHR, 1), AcquireVerdict::ok);
    EXPECT_EQ(fences.after_acquire(VK_ERROR_OUT_OF_DATE_KHR, 1), AcquireVerdict::recreate);
    // A lost surface (a window moved to a display MoltenVK cannot keep the
    // layer on, #234) is rebuilt, not a GPU fault.
    EXPECT_EQ(fences.after_acquire(VK_ERROR_SURFACE_LOST_KHR, 1), AcquireVerdict::rebuild_surface);
    EXPECT_FALSE(fences.fault().has_value());
    EXPECT_EQ(fences.after_acquire(VK_ERROR_DEVICE_LOST, 1), AcquireVerdict::fault);
    ASSERT_TRUE(fences.fault().has_value());
    EXPECT_EQ(fences.fault()->kind, GpuFaultKind::device_lost);
    EXPECT_EQ(fences.fault()->call, "vkAcquireNextImageKHR");
    // After a device loss even a timeout is not waited on again.
    const int waits = gpu.waits;
    EXPECT_EQ(fences.after_acquire(VK_TIMEOUT, 1), AcquireVerdict::fault);
    EXPECT_EQ(gpu.waits, waits);
}

TEST(GpuFault, ClassifiesAndDescribesResults) {
    using quat::app::classify_gpu_fault;
    EXPECT_EQ(classify_gpu_fault(VK_ERROR_DEVICE_LOST, "x").kind, GpuFaultKind::device_lost);
    EXPECT_EQ(classify_gpu_fault(VK_TIMEOUT, "x").kind, GpuFaultKind::hang);
    EXPECT_EQ(classify_gpu_fault(VK_ERROR_OUT_OF_HOST_MEMORY, "x").kind,
              GpuFaultKind::sync_failed);
    EXPECT_EQ(
        classify_gpu_fault(VK_ERROR_OUT_OF_HOST_MEMORY, "x", GpuFaultKind::submit_failed).kind,
        GpuFaultKind::submit_failed);
    const std::string line = quat::app::describe_gpu_fault(
        GpuFault{GpuFaultKind::device_lost, VK_ERROR_DEVICE_LOST, "vkQueueSubmit2"});
    EXPECT_NE(line.find("GPU device lost"), std::string::npos) << line;
    EXPECT_NE(line.find("vkQueueSubmit2"), std::string::npos) << line;
    EXPECT_NE(line.find("-4"), std::string::npos) << line;
}

// ---- Present fences (#234) -------------------------------------------------
// A swapchain may only be destroyed once its presents are done; the frame
// fences do not cover presents. Lavapipe presents synchronously, so these
// assert on the wiring with the fake queue: the fence is created, handed to
// the present, and waited (bounded) before a rebuild.

// The fake's presentation engine queues a present that will signal `fence`.
void queue_present(FakeGpu& gpu, VkFence fence) {
    gpu.fences[to_index(fence)].pending = true;
}

TEST(PresentFences, OneUnsignalledFencePerSlotIsHandedToEachPresent) {
    FakeGpu gpu;
    FrameFences fences;
    ASSERT_TRUE(fences.create(std::make_unique<FakeOps>(gpu), 2, k_timeout).has_value());
    ASSERT_TRUE(fences.enable_present_fences(true).has_value());
    EXPECT_TRUE(fences.present_fences_enabled());
    EXPECT_EQ(gpu.created_unsignalled, 2);
    const auto f0 = fences.present_fence(0);
    const auto f1 = fences.present_fence(1);
    ASSERT_TRUE(f0.has_value());
    ASSERT_TRUE(f1.has_value());
    EXPECT_NE(*f0, VK_NULL_HANDLE);
    EXPECT_NE(*f1, VK_NULL_HANDLE);
    EXPECT_NE(*f0, *f1);
    EXPECT_EQ(gpu.waits, 0) << "nothing presented yet: nothing to wait for";
}

TEST(PresentFences, ReusingASlotWaitsItsLastPresentWithTheTimeout) {
    FakeGpu gpu;
    FrameFences fences;
    ASSERT_TRUE(fences.create(std::make_unique<FakeOps>(gpu), 2, k_timeout).has_value());
    ASSERT_TRUE(fences.enable_present_fences(true).has_value());
    const VkFence fence = *fences.present_fence(0);
    queue_present(gpu, fence);
    fences.presented(0, VK_SUCCESS);
    const auto again = fences.present_fence(0);
    ASSERT_TRUE(again.has_value());
    EXPECT_EQ(*again, fence);
    ASSERT_FALSE(gpu.waited.empty());
    EXPECT_EQ(gpu.waited.back(), fence);
    EXPECT_EQ(gpu.last_timeout, k_timeout);
    EXPECT_FALSE(gpu.fences[to_index(fence)].signaled) << "reset for the next present";
}

TEST(PresentFences, DrainWaitsEveryPendingPresentFenceBeforeARebuild) {
    FakeGpu gpu;
    FrameFences fences;
    ASSERT_TRUE(fences.create(std::make_unique<FakeOps>(gpu), 2, k_timeout).has_value());
    ASSERT_TRUE(fences.enable_present_fences(true).has_value());
    const VkFence f0 = *fences.present_fence(0);
    const VkFence f1 = *fences.present_fence(1);
    queue_present(gpu, f0);
    fences.presented(0, VK_SUCCESS);
    queue_present(gpu, f1);
    fences.presented(1, VK_SUBOPTIMAL_KHR); // presented all the same
    gpu.waited.clear();
    ASSERT_TRUE(fences.drain_presents().has_value());
    ASSERT_EQ(gpu.waited.size(), 2U);
    EXPECT_EQ(gpu.waited[0], f0);
    EXPECT_EQ(gpu.waited[1], f1);
    EXPECT_EQ(gpu.queue_idles, 0) << "fenced presents need no queue idle";
    // Drained: a second drain waits for nothing.
    gpu.waited.clear();
    ASSERT_TRUE(fences.drain_presents().has_value());
    EXPECT_TRUE(gpu.waited.empty());
}

TEST(PresentFences, AFailedPresentIsSettledByIdlingThePresentQueue) {
    FakeGpu gpu;
    FrameFences fences;
    ASSERT_TRUE(fences.create(std::make_unique<FakeOps>(gpu), 2, k_timeout).has_value());
    ASSERT_TRUE(fences.enable_present_fences(true).has_value());
    (void)fences.present_fence(0);
    // Out of date / surface lost: whether the fence signals is not known, so
    // it is never waited on (that could block until the timeout).
    fences.presented(0, VK_ERROR_SURFACE_LOST_KHR);
    gpu.waited.clear();
    ASSERT_TRUE(fences.drain_presents().has_value());
    EXPECT_EQ(gpu.queue_idles, 1);
    EXPECT_TRUE(gpu.waited.empty());
    EXPECT_FALSE(gpu.waited_forever);
}

TEST(PresentFences, WithoutTheExtensionTheDrainIdlesThePresentQueue) {
    FakeGpu gpu;
    FrameFences fences;
    ASSERT_TRUE(fences.create(std::make_unique<FakeOps>(gpu), 2, k_timeout).has_value());
    ASSERT_TRUE(fences.enable_present_fences(false).has_value());
    EXPECT_FALSE(fences.present_fences_enabled());
    const auto none = fences.present_fence(0);
    ASSERT_TRUE(none.has_value());
    EXPECT_EQ(*none, VK_NULL_HANDLE);
    fences.presented(0, VK_SUCCESS);
    ASSERT_TRUE(fences.drain_presents().has_value());
    EXPECT_EQ(gpu.queue_idles, 1);
    ASSERT_TRUE(fences.drain_presents().has_value());
    EXPECT_EQ(gpu.queue_idles, 1) << "no present since the last idle";
}

TEST(PresentFences, AHungPresentIsReportedAsAHang) {
    FakeGpu gpu;
    FrameFences fences;
    ASSERT_TRUE(fences.create(std::make_unique<FakeOps>(gpu), 2, k_timeout).has_value());
    ASSERT_TRUE(fences.enable_present_fences(true).has_value());
    const VkFence fence = *fences.present_fence(0);
    queue_present(gpu, fence);
    fences.presented(0, VK_SUCCESS);
    gpu.hung = true;
    const auto drained = fences.drain_presents();
    ASSERT_FALSE(drained.has_value());
    EXPECT_EQ(drained.error().kind, GpuFaultKind::hang);
    ASSERT_TRUE(fences.fault().has_value());
}

TEST(PresentFences, ALostDeviceWhileIdlingThePresentQueueIsReported) {
    FakeGpu gpu;
    FrameFences fences;
    ASSERT_TRUE(fences.create(std::make_unique<FakeOps>(gpu), 2, k_timeout).has_value());
    ASSERT_TRUE(fences.enable_present_fences(false).has_value());
    fences.presented(0, VK_SUCCESS);
    gpu.queue_idle_result = VK_ERROR_DEVICE_LOST;
    const auto drained = fences.drain_presents();
    ASSERT_FALSE(drained.has_value());
    EXPECT_EQ(drained.error().kind, GpuFaultKind::device_lost);
}

} // namespace
