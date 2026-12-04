// FrameRenderer's captures: the QUAT_SCREENSHOT copy recorded into the final
// frame and the PPM written once it finished, and the QUAT_SCREENSHOT_SEQUENCE
// copies (capture_sequence.hpp; split from frame_renderer.cpp),
// and render.pick's answers (pick_readback.hpp).

#include <cstdint>
#include <cstdio>
#include <string>
#include <utility>

#include "app/frame_renderer.hpp"
#include "engine/core/utf8_path.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/present_target.hpp"

namespace quat::app {

std::optional<PickAnswer> FrameRenderer::take_pick(std::uint32_t slot) {
    if (slot >= picks_.size()) return std::nullopt;
    if (const std::optional<std::uint64_t> failed = std::exchange(failed_picks_[slot], std::nullopt)) {
        PickAnswer answer;
        answer.ticket = *failed;
        answer.failed = true;
        return answer;
    }
    return picks_[slot].take();
}

bool FrameRenderer::record_screenshot_copy(VkCommandBuffer cmd) {
    // Screenshot capture on the final frame: the graph leaves the present
    // image in the target's present layout (PRESENT_SRC for a window,
    // TRANSFER_SRC offscreen) — round-trip it through TRANSFER_SRC and copy
    // to a host-visible buffer, written out as PPM after the queue idles.
    const VkExtent2D present_extent = present_target_->extent();
    if (screenshot_buffer_.handle() == VK_NULL_HANDLE) {
        screenshot_buffer_ = create_readback_buffer(*allocator_, present_extent);
    }
    if (screenshot_buffer_.handle() == VK_NULL_HANDLE) return false;
    record_readback_copy(cmd, present_capture_source(), screenshot_buffer_.handle());
    return true;
}

ReadbackSource FrameRenderer::present_capture_source() const {
    // Chained onto by the render-finished signal (see k_present_signal_stage).
    return {present_target_->images()[image_index_], present_target_->format(), present_target_->extent(),
            present_target_->present_layout(), k_present_signal_stage};
}

void FrameRenderer::set_capture_sequence(std::optional<CaptureSequence> sequence) {
    sequence_.reset();
    if (sequence) {
        sequence_ = std::make_unique<CaptureSequenceWriter>(std::move(*sequence),
                                                            k_frames_in_flight);
    }
}

bool FrameRenderer::record_sequence_copy(VkCommandBuffer cmd, std::uint64_t frame) {
    return sequence_ && sequence_->record(cmd, frame_, frame, present_capture_source(),
                                          *allocator_);
}

void FrameRenderer::write_screenshot() const {
    // fs::path all the way: a non-ASCII path (e.g. CJK on Windows) must not go
    // through a narrow fopen.
    const std::string shown = engine::core::path_to_utf8(*screenshot_path_);
    if (auto seen = screenshot_buffer_.invalidate_mapped(); !seen) { // non-coherent memory
        std::fprintf(stderr, "[screenshot] %s\n", seen.error().message.c_str());
        return;
    }
    const auto written = write_ppm(*screenshot_path_, present_target_->extent(),
                                   is_bgra(present_target_->format()),
                                   static_cast<const std::uint8_t*>(screenshot_buffer_.mapped()));
    if (written) {
        std::fprintf(stderr, "[screenshot] wrote %s\n", shown.c_str());
    } else {
        std::fprintf(stderr, "[screenshot] %s\n", written.error().message.c_str());
    }
}

} // namespace quat::app
