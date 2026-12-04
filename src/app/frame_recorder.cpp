#include "app/frame_recorder.hpp"

#include <algorithm>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "engine/core/utf8_path.hpp"
#include "engine/remote/image_encode.hpp"

namespace quat::app {

namespace {

namespace fs = std::filesystem;
using engine::core::Error;
namespace remote = engine::remote;

static_assert(remote::k_max_record_frames == k_max_sequence_frames,
              "view.record and QUAT_SCREENSHOT_SEQUENCE share the per-run frame limit");

[[nodiscard]] CaptureFormat capture_format(remote::RecordFormat format) {
    return format == remote::RecordFormat::png ? CaptureFormat::png : CaptureFormat::ppm;
}

// What the readback understands: 4-byte BGRA / RGBA texels.
[[nodiscard]] bool readable(VkFormat format) {
    switch (format) {
    case VK_FORMAT_B8G8R8A8_SRGB:
    case VK_FORMAT_B8G8R8A8_UNORM:
    case VK_FORMAT_R8G8B8A8_SRGB:
    case VK_FORMAT_R8G8B8A8_UNORM: return true;
    default: return false;
    }
}

[[nodiscard]] std::expected<std::vector<std::byte>, Error>
encode_png_bytes(VkExtent2D extent, bool bgra, const std::uint8_t* texels) {
    remote::RgbImage image;
    image.width = extent.width;
    image.height = extent.height;
    const std::size_t pixels = static_cast<std::size_t>(extent.width) * extent.height;
    image.pixels.resize(pixels * 3);
    for (std::size_t i = 0; i < pixels; ++i) {
        const std::uint8_t* p = texels + i * 4;
        image.pixels[i * 3 + 0] = bgra ? p[2] : p[0];
        image.pixels[i * 3 + 1] = p[1];
        image.pixels[i * 3 + 2] = bgra ? p[0] : p[2];
    }
    auto png = remote::encode_png(image);
    if (!png) return std::unexpected(png.error());
    const auto* first = reinterpret_cast<const std::byte*>(png->data());
    return std::vector<std::byte>(first, first + png->size());
}

[[nodiscard]] remote::RpcResult fail(std::string message) {
    return remote::rpc_fail(remote::rpc_code::failed, std::move(message));
}

// The nearest ancestor of `path` that exists (for a free-space query before
// the directory is created).
[[nodiscard]] fs::path existing_ancestor(fs::path path) {
    std::error_code ec;
    while (!path.empty() && !fs::exists(path, ec)) {
        const fs::path parent = path.parent_path();
        if (parent == path) break;
        path = parent;
    }
    return path;
}

} // namespace

FrameRecorder::FrameRecorder(std::uint32_t slots, std::function<Clock::time_point()> now,
                             FreeSpaceFn free_space, ImageEncodeFn png_encoder)
    : now_(now ? std::move(now) : [] { return Clock::now(); }),
      free_space_(free_space ? std::move(free_space)
                             : FreeSpaceFn([](const fs::path& path) -> std::optional<std::uint64_t> {
                                   std::error_code ec;
                                   const fs::space_info space = fs::space(path, ec);
                                   if (ec) return std::nullopt;
                                   return static_cast<std::uint64_t>(space.available);
                               })),
      png_encoder_(png_encoder ? std::move(png_encoder) : ImageEncodeFn(encode_png_bytes)),
      slots_(slots) {
    last_frame_ = now_();
}

FrameRecorder::~FrameRecorder() {
    const char* why = "view.record: the engine shut down before the recording finished";
    if (waiting_) waiting_->responder.reply(fail(why));
    if (active_) active_->responder.reply(fail(why));
    // The writers join their file writes; their readback buffers are freed with them.
}

void FrameRecorder::request(const remote::RecordRequest& request, remote::Responder responder) {
    if (busy()) {
        responder.reply(fail("view.record: a recording is already running (it replies when its "
                             "last frame is written); retry after it finishes, or call "
                             "view.record_cancel"));
        return;
    }
    waiting_ = Waiting{request, std::move(responder), now_()};
}

bool FrameRecorder::cancel() {
    if (waiting_) {
        waiting_->responder.reply(fail("view.record: cancelled by view.record_cancel before the "
                                       "first frame"));
        waiting_.reset();
        return true;
    }
    if (active_) {
        abort_active(std::format("view.record: cancelled by view.record_cancel after {} frames of "
                                 "the view; the files already written stay",
                                 active_->seen));
        return true;
    }
    return false;
}

bool FrameRecorder::arm(std::uint64_t frame, const ReadbackSource& src) {
    Waiting w = std::move(*waiting_);
    waiting_.reset();
    const remote::RecordRequest& req = w.request;
    if (!readable(src.format) || src.image == VK_NULL_HANDLE || src.extent.width == 0 ||
        src.extent.height == 0) {
        w.responder.reply(fail("view.record: the frame's colour format is not 8-bit RGBA/BGRA"));
        return false;
    }
    // Worst case a frame is its raw 3 bytes per pixel (a PPM; a noisy PNG is no
    // smaller): refuse a recording the disk cannot hold rather than fail halfway.
    // The view cannot change size mid-recording (record() ends it), so the first
    // frame's size holds for all of them. The directory is created by the first
    // confined write, so ask about the nearest folder that exists.
    const std::uint64_t per_frame =
        static_cast<std::uint64_t>(src.extent.width) * src.extent.height * 3 + 64;
    const std::uint64_t needed = per_frame * req.count;
    const std::optional<std::uint64_t> available = free_space_(existing_ancestor(req.directory));
    if (available && *available < needed) {
        w.responder.reply(fail(std::format(
            "view.record: {} frames of {}x{} need up to {} MiB, but only {} MiB are free in "
            "'{}'; record fewer frames or free disk space",
            req.count, src.extent.width, src.extent.height, needed >> 20, *available >> 20,
            req.directory_relative)));
        return false;
    }
    // Frames are numbered by their position among the viewport frames since the
    // start (0, 1, 2...), every stride-th one captured.
    CaptureSequence sequence = CaptureSequence::make(0, req.count, req.stride, req.project_root,
                                                     req.directory_relative, req.prefix,
                                                     capture_format(req.format));
    writer_ = std::make_unique<CaptureSequenceWriter>(std::move(sequence), slots_);
    writer_->set_png_encoder(png_encoder_);
    Active a;
    a.request = req;
    a.responder = std::move(w.responder);
    a.first_frame = frame;
    a.extent = src.extent;
    a.budget = k_deadline_base +
               std::chrono::seconds(static_cast<std::int64_t>(req.count) * req.stride);
    a.deadline = now_() + a.budget;
    active_ = std::move(a);
    return true;
}

void FrameRecorder::record(VkCommandBuffer cmd, std::uint32_t slot, std::uint64_t frame,
                           const ReadbackSource& src, engine::rhi::GpuAllocator& allocator) {
    last_frame_ = now_();
    if (waiting_ && !active_ && !arm(frame, src)) return;
    if (!active_ || active_->last_recorded) return;
    Active& a = *active_;
    if (src.extent.width != a.extent.width || src.extent.height != a.extent.height) {
        abort_active(std::format("view.record: the view was resized from {}x{} to {}x{} during the "
                                 "recording; the frames would differ in size. Record again without "
                                 "resizing",
                                 a.extent.width, a.extent.height, src.extent.width,
                                 src.extent.height));
        return;
    }
    writer_->reap_ready();
    if (writer_->failed() != 0) { // a write failed: no point capturing more
        a.last_recorded = true;
        return;
    }
    const std::uint64_t index = a.seen++;
    if (!writer_->sequence().contains(index)) return; // between strides
    (void)writer_->record(cmd, slot, index, src, allocator); // failures are counted
    if (index == writer_->sequence().last()) a.last_recorded = true;
}

void FrameRecorder::record_viewport_frame(VkCommandBuffer cmd, std::uint32_t slot,
                                          const std::uint64_t* frame_counter,
                                          bool renders_for_request, const ReadbackSource& src,
                                          engine::rhi::GpuAllocator& allocator) {
    if (renders_for_request || frame_counter == nullptr) return;
    record(cmd, slot, *frame_counter, src, allocator);
}

void FrameRecorder::on_slot_complete(std::uint32_t slot) {
    if (writer_) writer_->on_slot_complete(slot);
    for (auto& drain : drains_) drain->on_slot_complete(slot);
}

void FrameRecorder::abort_active(const std::string& why) {
    Active a = std::move(*active_);
    active_.reset();
    // Copies still in flight write into the writer's buffers until their slot
    // fences signal, and file writes may still run: keep it until service()
    // finds both done (the frames that follow collect the copies), instead of
    // joining the writes here.
    drains_.push_back(std::move(writer_));
    a.responder.reply(fail(why));
}

void FrameRecorder::service() {
    std::erase_if(drains_, [](const std::unique_ptr<CaptureSequenceWriter>& w) {
        if (!w->idle()) return false;
        w->reap_ready();
        return !w->writes_pending();
    });
    const Clock::time_point now = now_();
    if (waiting_) {
        if (!waiting_->responder.client_connected()) {
            waiting_.reset(); // nobody is waiting for it
        } else if (now - waiting_->since > k_stall_timeout) {
            waiting_->responder.reply(fail(std::format(
                "view.record: no frame was rendered within {} s (is the window minimised or the "
                "frame loop stalled?); the recording did not start",
                k_stall_timeout.count())));
            waiting_.reset();
        }
    }
    if (!active_) return;
    if (active_->last_recorded && writer_->idle()) {
        // Every copy is collected and its write started. Reply once the writes
        // are done, polling them (the next service() looks again) instead of
        // joining them here: the frame that ends a recording does not hitch.
        writer_->reap_ready();
        if (!writer_->writes_pending()) {
            finish();
            return;
        }
    }
    if (!active_->responder.client_connected()) {
        // The client went away: stop capturing and let the copies in flight
        // drain. There is no one to reply to.
        abort_active("view.record: the client disconnected");
    } else if (now - last_frame_ > k_stall_timeout) {
        abort_active(std::format("view.record: no frame was rendered for {} s during the recording "
                                 "(is the window minimised or the frame loop stalled?); the files "
                                 "already written stay",
                                 k_stall_timeout.count()));
    } else if (now > active_->deadline) {
        abort_active(std::format("view.record: the recording did not finish within its {} s "
                                 "deadline (the engine renders too slowly for count x stride = "
                                 "{} frames); the files already written stay; record fewer frames",
                                 active_->budget.count(),
                                 static_cast<std::uint64_t>(active_->request.count) *
                                     active_->request.stride));
    }
}

void FrameRecorder::finish() {
    Active a = std::move(*active_);
    active_.reset();
    writer_->flush(); // service() ended every write: nothing is left to join
    const CaptureSequence& seq = writer_->sequence();
    const std::uint64_t total = seq.count();
    const std::uint64_t written = writer_->written();
    const std::uint64_t failed = writer_->failed();
    const VkExtent2D extent = writer_->extent();

    remote::Json files = remote::Json::array();
    std::uint64_t bytes = 0;
    for (std::uint64_t k = 0; k < total; ++k) {
        const fs::path relative = seq.path_for(k * seq.stride());
        std::error_code ec;
        const std::uintmax_t size = fs::file_size(seq.confine_root() / relative, ec);
        if (ec) continue; // a frame that failed to write has no file
        bytes += size;
        files.push_back(engine::core::path_to_generic_utf8(relative));
    }
    const std::string format(capture_extension(seq.format()));
    writer_.reset(); // `seq` is gone with it
    if (failed != 0 || written != total) {
        a.responder.reply(fail(std::format(
            "view.record: {} of {} frames could not be written ({} written to '{}'); the log has "
            "the reasons (disk full? a link in the directory? a reserved file name?)",
            total - written, total, written, a.request.directory_relative)));
        return;
    }
    a.responder.reply(remote::Json{{"directory", a.request.directory_relative},
                                   {"files", std::move(files)},
                                   {"count", total},
                                   {"stride", a.request.stride},
                                   {"first_frame", a.first_frame},
                                   {"width", extent.width},
                                   {"height", extent.height},
                                   {"format", format},
                                   {"bytes", bytes}});
}

} // namespace quat::app
