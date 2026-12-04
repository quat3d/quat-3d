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
#include <functional>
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

// The image file format a sequence writes.
enum class CaptureFormat : std::uint8_t {
    ppm, // binary P6, what QUAT_SCREENSHOT writes
    png, // 8-bit RGB, lossless (view.record's default: models and browsers read it)
};
// The file extension of `format`, without the dot.
[[nodiscard]] std::string_view capture_extension(CaptureFormat format);

// An inclusive range of frame indices and the file-name pattern they go to.
class CaptureSequence {
public:
    // The pattern is a path whose file name holds exactly one `%0<N>d`
    // (N in 1..9): `out/frame_%05d.ppm`. The directory part has no `%`.
    [[nodiscard]] static std::expected<CaptureSequence, engine::core::Error>
    parse(std::string_view range, const std::filesystem::path& pattern);

    // A runtime recording (view.record): `count` frames from frame `first`,
    // every `stride`th one, written to `<root>/<directory>/<prefix>NNNNN.<ext>`
    // numbered 0, 1, 2... by position (not by frame index). `directory` is
    // relative to `root` (the project root). Every file is written through
    // core::write_confined, which walks from `root` without following a link
    // out of it, so a directory swapped for a symlink after the request was
    // checked is refused at write time (#385). The caller has validated the
    // arguments (count 1..k_max_sequence_frames, stride >= 1, a prefix that
    // is a plain file-name fragment).
    [[nodiscard]] static CaptureSequence make(std::uint64_t first, std::uint64_t count,
                                              std::uint64_t stride,
                                              const std::filesystem::path& root,
                                              std::string_view directory, std::string_view prefix,
                                              CaptureFormat format);
    // The root the files are confined to (empty: paths are plain, as for
    // QUAT_SCREENSHOT_SEQUENCE). path_for() is then relative to it.
    [[nodiscard]] const std::filesystem::path& confine_root() const { return confine_root_; }

    [[nodiscard]] std::uint64_t first() const { return first_; }
    // The last captured frame (the range's end for a stride of 1).
    [[nodiscard]] std::uint64_t last() const { return last_; }
    [[nodiscard]] std::uint64_t stride() const { return stride_; }
    [[nodiscard]] std::uint64_t count() const { return (last_ - first_) / stride_ + 1; }
    [[nodiscard]] bool contains(std::uint64_t frame) const {
        return frame >= first_ && frame <= last_ && (frame - first_) % stride_ == 0;
    }
    [[nodiscard]] CaptureFormat format() const { return format_; }
    // The directory the files go to (empty: the working directory). Parsing
    // does not look at the file system; the caller checks it exists.
    [[nodiscard]] const std::filesystem::path& directory() const { return directory_; }
    // The file frame `frame` is written to. A QUAT_SCREENSHOT_SEQUENCE run
    // numbers it by frame index; a make()d recording by position in the
    // recording.
    [[nodiscard]] std::filesystem::path path_for(std::uint64_t frame) const;

private:
    std::uint64_t first_ = 0;
    std::uint64_t last_ = 0;
    std::uint64_t stride_ = 1;
    std::uint64_t number_base_ = 0; // file number of the first frame (0: by position)
    CaptureFormat format_ = CaptureFormat::ppm;
    std::filesystem::path directory_;
    std::filesystem::path confine_root_;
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

// Encodes tightly packed 4-byte texels (BGRA when `bgra`) as an image file's
// bytes. Called on a worker thread.
using ImageEncodeFn = std::function<std::expected<std::vector<std::byte>, engine::core::Error>(
    VkExtent2D extent, bool bgra, const std::uint8_t* texels)>;

class CaptureSequenceWriter {
public:
    CaptureSequenceWriter(CaptureSequence sequence, std::uint32_t slots);
    ~CaptureSequenceWriter(); // joins the workers (their files finish writing)
    CaptureSequenceWriter(const CaptureSequenceWriter&) = delete;
    CaptureSequenceWriter& operator=(const CaptureSequenceWriter&) = delete;

    [[nodiscard]] const CaptureSequence& sequence() const { return sequence_; }
    // The encoder a CaptureFormat::png sequence writes with. It lives with the
    // remote-control code (engine_remote's PNG encoder), which the shipping
    // player does not link; PPM needs none.
    void set_png_encoder(ImageEncodeFn encoder) { png_encoder_ = std::move(encoder); }
    // Collects the file writes that have already finished, without waiting
    // (a write that failed shows in failed() at once, not when flush() joins).
    void reap_ready();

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

    // True when no slot holds a copy that on_slot_complete() has not taken.
    [[nodiscard]] bool idle() const {
        for (const Slot& s : slots_) {
            if (s.pending) return false;
        }
        return true;
    }
    // True while a file write has been started and not yet collected
    // (reap_ready() collects the finished ones without waiting).
    [[nodiscard]] bool writes_pending() const { return !writes_.empty(); }
    [[nodiscard]] std::uint64_t written() const { return written_; }
    // Size of the last frame recorded (0x0 before the first).
    [[nodiscard]] VkExtent2D extent() const { return extent_; }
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
    VkExtent2D                                                extent_{0, 0};
    ImageEncodeFn                                             png_encoder_;
};

} // namespace quat::app
