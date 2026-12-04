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
// frame loop does anyway.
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

#include <cstdint>
#include <memory>

#include <vulkan/vulkan.h>

#include "app/capture_sequence.hpp"
#include "engine/remote/rpc_server.hpp"
#include "engine/remote/world_commands.hpp" // RecordRequest
#include "engine/rhi/gpu_allocator.hpp"

namespace quat::app {

class FrameRecorder {
public:
    // `slots`: frames in flight (sizes the readback ring).
    explicit FrameRecorder(std::uint32_t slots);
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
    // After `slot`'s fence has signalled: starts writing the frame it copied.
    void on_slot_complete(std::uint32_t slot);
    // Once per frame: replies for a recording whose last frame has landed.
    void service();

    // True from request() until the reply.
    [[nodiscard]] bool busy() const { return waiting_.has_value() || writer_ != nullptr; }

private:
    struct Waiting {
        engine::remote::RecordRequest request;
        engine::remote::Responder     responder;
    };
    struct Active {
        engine::remote::RecordRequest request;
        engine::remote::Responder     responder;
        std::uint64_t                 first_frame = 0; // the frame counter at the start
        std::uint64_t                 seen = 0;        // viewport frames since the start
        bool                          last_recorded = false;
    };

    // Starts the waiting request on a frame of `src`; false (and the request
    // answered) when it cannot run.
    [[nodiscard]] bool arm(std::uint64_t frame, const ReadbackSource& src);
    void finish();

    std::uint32_t                          slots_;
    std::optional<Waiting>                 waiting_;
    std::optional<Active>                  active_;
    std::unique_ptr<CaptureSequenceWriter> writer_;
};

} // namespace quat::app
