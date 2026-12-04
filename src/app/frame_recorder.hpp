#pragma once

// FrameRecorder — the application side of the remote `view.record` method
// (ROADMAP A14, #545): records a bounded run of the frames the viewport
// renders as numbered image files.
//
// A recording spans frames, so the reply is deferred (like render.screenshot's
// and debug.step's): request() parks the Responder, the frame loop adds a copy
// to each captured frame (record()), and the reply goes out once the last
// file is on disk (service()). One recording runs at a time; a second request
// is refused at once. It reuses CaptureSequenceWriter (capture_sequence.hpp),
// so it has the same ring of per-slot readback buffers and worker-thread file
// writes as QUAT_SCREENSHOT_SEQUENCE and never stalls the GPU: the last frame
// is collected when the frames after it wait their slots' fences, which the
// frame loop does anyway, and the reply waits for the last file writes by
// polling them once per frame, not by joining them (a recording's end is not
// a hitch of the frame that ends it).
//
// Unlike QUAT_SCREENSHOT_SEQUENCE the frames are live, interactive ones (own
// pacing, pause / step / time scale apply): the n-th captured frame is the
// n-th viewport frame after the recording started. Frames rendered for a
// screenshot's own camera are not viewport frames and are neither captured
// nor counted (the caller skips them).
//
// Window-free and Vulkan-instance-free in its logic (it needs a command buffer
// and an allocator only to record copies), so the GPU tests drive it with a
// small frame loop on a surface-less device.
//
// A recording never wedges the endpoint: it ends with an error reply when no
// viewport frame arrives for k_stall_timeout (a minimised window, a stalled
// loop), when it outlives its overall deadline, when the requesting client
// disconnects (nobody is waiting; no reply is sent), when the view is resized
// (the files would differ in size), when a file cannot be written, or when
// cancel() is called (view.record_cancel).

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <vulkan/vulkan.h>

#include "app/capture_sequence.hpp"
#include "engine/remote/rpc_server.hpp"
#include "engine/remote/world_commands.hpp" // RecordRequest
#include "engine/rhi/gpu_allocator.hpp"

namespace quat::app {

class FrameRecorder {
public:
    using Clock = std::chrono::steady_clock;
    // How long a recording may go without a viewport frame.
    static constexpr std::chrono::seconds k_stall_timeout{10};
    // The overall deadline: this plus a second per rendered frame it spans.
    static constexpr std::chrono::seconds k_deadline_base{30};

    // Bytes free on the volume holding `path` (an existing folder), or nullopt
    // when that cannot be told.
    using FreeSpaceFn = std::function<std::optional<std::uint64_t>(const std::filesystem::path&)>;

    // `slots`: frames in flight (sizes the readback ring). `now` is the clock
    // the deadlines use, `free_space` the disk-space query of arm() and
    // `png_encoder` the PNG writer of the files (tests pass their own).
    explicit FrameRecorder(std::uint32_t slots, std::function<Clock::time_point()> now = {},
                           FreeSpaceFn free_space = {}, ImageEncodeFn png_encoder = {});
    // Answers a recording still running with an error.
    ~FrameRecorder();
    FrameRecorder(const FrameRecorder&) = delete;
    FrameRecorder& operator=(const FrameRecorder&) = delete;

    // Starts a recording on the next viewport frame; replies at once with an
    // error when one is already waiting or running.
    void request(const engine::remote::RecordRequest& request, engine::remote::Responder responder);

    // For every viewport frame, after its graph is recorded into `cmd` (frame
    // slot `slot`): arms a waiting request, then adds the copy when this frame
    // is one of the recording's. `frame` is the frame counter (reported as the
    // recording's first_frame).
    void record(VkCommandBuffer cmd, std::uint32_t slot, std::uint64_t frame,
                const ReadbackSource& src, engine::rhi::GpuAllocator& allocator);
    // The frame loop's hook (RemoteBridge::record_capture): record() for a
    // viewport frame. A frame rendered for a screenshot's own camera or
    // overlays (`renders_for_request`) is not one: it is neither captured nor
    // counted. Nothing is recorded without a frame counter.
    void record_viewport_frame(VkCommandBuffer cmd, std::uint32_t slot,
                               const std::uint64_t* frame_counter, bool renders_for_request,
                               const ReadbackSource& src, engine::rhi::GpuAllocator& allocator);
    // After `slot`'s fence has signalled: starts writing the frame it copied.
    void on_slot_complete(std::uint32_t slot);
    // Once per frame (also when no frame rendered): replies for a recording
    // whose last frame has landed, and ends one that stalled, ran past its
    // deadline or lost its client.
    void service();
    // Ends the waiting or running recording with a "cancelled" error reply;
    // false when there was none. Frames already written stay.
    bool cancel();

    // True from request() until the reply.
    [[nodiscard]] bool busy() const { return waiting_.has_value() || active_.has_value(); }

private:
    struct Waiting {
        engine::remote::RecordRequest request;
        engine::remote::Responder     responder;
        Clock::time_point             since;
    };
    struct Active {
        engine::remote::RecordRequest request;
        engine::remote::Responder     responder;
        std::uint64_t                 first_frame = 0; // the frame counter at the start
        std::uint64_t                 seen = 0;        // viewport frames since the start
        bool                          last_recorded = false; // nothing more is captured
        VkExtent2D                    extent{0, 0};          // of the first frame
        Clock::time_point             deadline;
        std::chrono::seconds          budget{0}; // the deadline's length, for the message
        std::string                   abort; // why it ends early (empty: it does not)
    };

    // Starts the waiting request on a frame of `src`; false (and the request
    // answered) when it cannot run.
    [[nodiscard]] bool arm(std::uint64_t frame, const ReadbackSource& src);
    void finish();
    // Ends the recording now with `why` as the error (an empty `why` for a
    // client that went away: no reply). Captured copies still in flight are
    // collected by the frames that follow.
    void abort_active(const std::string& why);

    std::function<Clock::time_point()>     now_;
    FreeSpaceFn                            free_space_;
    ImageEncodeFn                          png_encoder_;
    Clock::time_point                      last_frame_;
    std::uint32_t                          slots_;
    std::optional<Waiting>                 waiting_;
    std::optional<Active>                  active_;
    std::unique_ptr<CaptureSequenceWriter> writer_;
    // A writer whose recording ended while copies were still in flight: kept
    // until its slots are collected (the GPU may still write their buffers).
    std::vector<std::unique_ptr<CaptureSequenceWriter>> drains_;
};

} // namespace quat::app
