#pragma once

// Frame-sequence capture: QUAT_SCREENSHOT_SEQUENCE=<first>:<last> with
// QUAT_SCREENSHOT=<dir>/frame_%05d.ppm writes every presented frame of the
// range as its own numbered image (ROADMAP S; first user: the foliage-wind
// video of #455). The frame index is the same one QUAT_MAX_FRAMES counts:
// frame k of a sequence is the frame QUAT_MAX_FRAMES=k+1 captures alone, and
// under QUAT_FIXED_DT it is the same image.
//
// Window-free on purpose (no SDL, no swapchain): it copies whatever present
// image the frame ends in, a window's or QUAT_HEADLESS's offscreen ring. The
// application layer drives it from FrameRenderer, and the GPU tests drive it
// on a surface-less device.
//
// The readback never stalls the GPU per frame. Each frame-in-flight slot owns
// a host-visible buffer (a ring); record() adds a copy to the frame's command
// buffer, and the slot's pixels are taken only after its fence has signalled
// anyway (on_slot_complete(), the same wait the frame loop already makes
// before reusing the slot). Converting and writing the file runs on a worker
// thread, with a few in flight at most; flush() joins them. Only the final
// frame waits for the GPU, as the single capture does.

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <future>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"
#include "engine/rhi/gpu_allocator.hpp"

namespace quat::app {

// Most frames one run may write (a minute of 60 fps video).
inline constexpr std::uint64_t k_max_sequence_frames = 3600;
// Highest frame index a sequence may name (QUAT_MAX_FRAMES-sized runs).
inline constexpr std::uint64_t k_max_sequence_index = 1'000'000'000;

// An inclusive range of frame indices and the file-name pattern they go to.
class CaptureSequence {
public:
    // The pattern is a path whose file name holds exactly one `%0<N>d`
    // (N in 1..9): `out/frame_%05d.ppm`. The directory part has no `%`.
    [[nodiscard]] static std::expected<CaptureSequence, engine::core::Error>
    parse(std::string_view range, const std::filesystem::path& pattern);

    [[nodiscard]] std::uint64_t first() const { return first_; }
    [[nodiscard]] std::uint64_t last() const { return last_; }
    [[nodiscard]] std::uint64_t count() const { return last_ - first_ + 1; }
    [[nodiscard]] bool contains(std::uint64_t frame) const {
        return frame >= first_ && frame <= last_;
    }
    // The directory the files go to (empty: the working directory). Parsing
    // does not look at the file system; the caller checks it exists.
    [[nodiscard]] const std::filesystem::path& directory() const { return directory_; }
    // The file frame `frame` is written to (the frame index, not its position
    // in the range, numbers the file).
    [[nodiscard]] std::filesystem::path path_for(std::uint64_t frame) const;

private:
    std::uint64_t first_ = 0;
    std::uint64_t last_ = 0;
    std::filesystem::path directory_;
    std::string   prefix_; // the pattern around its conversion, UTF-8
    std::string   suffix_;
    std::uint32_t width_ = 0;
};

// The image a capture copies and how the frame leaves it.
struct ReadbackSource {
    VkImage       image = VK_NULL_HANDLE;
    VkFormat      format = VK_FORMAT_UNDEFINED;
    VkExtent2D    extent{0, 0};
    VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED; // before and after the copy
    // The second scope of the barrier that puts `layout` back (the present
    // signal's stage for a swapchain image).
    VkPipelineStageFlags2 restore_stage = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
};

// Texel bytes of a readback buffer: 4 per pixel, tightly packed.
[[nodiscard]] constexpr VkDeviceSize readback_bytes(VkExtent2D extent) {
    return static_cast<VkDeviceSize>(extent.width) * extent.height * 4;
}
// A host-visible buffer for readback_bytes(extent), or an empty one on failure.
[[nodiscard]] engine::rhi::GpuBuffer create_readback_buffer(engine::rhi::GpuAllocator& allocator,
                                                            VkExtent2D extent);
// Records `src` -> `buffer` (TRANSFER_SRC round trip back to src.layout). The
// one copy both the single QUAT_SCREENSHOT and the sequence use.
void record_readback_copy(VkCommandBuffer cmd, const ReadbackSource& src, VkBuffer buffer);
// Writes tightly packed 4-byte texels (BGRA when `bgra`) as a binary PPM.
[[nodiscard]] std::expected<void, engine::core::Error>
write_ppm(const std::filesystem::path& path, VkExtent2D extent, bool bgra,
          const std::uint8_t* texels);
[[nodiscard]] bool is_bgra(VkFormat format);

class CaptureSequenceWriter {
public:
    CaptureSequenceWriter(CaptureSequence sequence, std::uint32_t slots);
    ~CaptureSequenceWriter(); // joins the workers (their files finish writing)
    CaptureSequenceWriter(const CaptureSequenceWriter&) = delete;
    CaptureSequenceWriter& operator=(const CaptureSequenceWriter&) = delete;

    [[nodiscard]] const CaptureSequence& sequence() const { return sequence_; }

    // Adds the copy of frame `frame` (when it is in the range) to `cmd`, which
    // runs on frame slot `slot`. False when the frame is outside the range or
    // the readback buffer could not be made (logged).
    [[nodiscard]] bool record(VkCommandBuffer cmd, std::uint32_t slot, std::uint64_t frame,
                              const ReadbackSource& src, engine::rhi::GpuAllocator& allocator);
    // After `slot`'s fence has signalled: starts writing the frame its last
    // submission copied.
    void on_slot_complete(std::uint32_t slot);
    // After every slot's fence has signalled: starts the writes still waiting
    // and joins all of them.
    void flush();

    [[nodiscard]] std::uint64_t written() const { return written_; }
    [[nodiscard]] std::uint64_t failed() const { return failed_; }

private:
    struct Slot {
        engine::rhi::GpuBuffer buffer;
        VkExtent2D             extent{0, 0}; // of the pending copy
        bool                   bgra = false;
        std::optional<std::uint64_t> pending; // frame index copied into `buffer`
    };
    void reap(std::size_t keep);

    CaptureSequence                                           sequence_;
    std::vector<Slot>                                         slots_;
    std::vector<std::future<std::expected<void, engine::core::Error>>> writes_;
    std::uint64_t                                             written_ = 0;
    std::uint64_t                                             failed_ = 0;
};

} // namespace quat::app
