#include "app/frame_recorder.hpp"

#include <filesystem>
#include <format>
#include <fstream>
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
using engine::core::make_error;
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

[[nodiscard]] std::expected<void, Error> write_png_file(const fs::path& path, VkExtent2D extent,
                                                        bool bgra, const std::uint8_t* texels) {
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
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        return std::unexpected(
            make_error("could not open " + engine::core::path_to_utf8(path) + " for writing"));
    }
    out.write(reinterpret_cast<const char*>(png->data()),
              static_cast<std::streamsize>(png->size()));
    out.close();
    if (!out) {
        return std::unexpected(make_error("write failed for " + engine::core::path_to_utf8(path)));
    }
    return {};
}

[[nodiscard]] remote::RpcResult fail(std::string message) {
    return remote::rpc_fail(remote::rpc_code::failed, std::move(message));
}

} // namespace

FrameRecorder::FrameRecorder(std::uint32_t slots) : slots_(slots) {}

FrameRecorder::~FrameRecorder() {
    const char* why = "view.record: the engine shut down before the recording finished";
    if (waiting_) waiting_->responder.reply(fail(why));
    if (active_) active_->responder.reply(fail(why));
    // writer_ joins its file writes; its readback buffers are freed with it.
}

void FrameRecorder::request(const remote::RecordRequest& request, remote::Responder responder) {
    if (busy()) {
        responder.reply(fail("view.record: a recording is already running (it replies when its "
                             "last frame is written); retry after it finishes"));
        return;
    }
    waiting_ = Waiting{request, std::move(responder)};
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
    std::error_code ec;
    fs::create_directories(req.directory, ec);
    if (ec || !fs::is_directory(req.directory, ec)) {
        w.responder.reply(fail("view.record: could not create the directory '" +
                               req.directory_relative + "'" + (ec ? ": " + ec.message() : "")));
        return false;
    }
    // Worst case a frame is its raw 3 bytes per pixel (a PPM; a noisy PNG is no
    // smaller): refuse a recording the disk cannot hold rather than fail halfway.
    const std::uint64_t per_frame =
        static_cast<std::uint64_t>(src.extent.width) * src.extent.height * 3 + 64;
    const std::uint64_t needed = per_frame * req.count;
    const fs::space_info space = fs::space(req.directory, ec);
    if (!ec && space.available < needed) {
        w.responder.reply(fail(std::format(
            "view.record: {} frames of {}x{} need up to {} MiB, but only {} MiB are free in "
            "'{}'; record fewer frames or free disk space",
            req.count, src.extent.width, src.extent.height, needed >> 20,
            static_cast<std::uint64_t>(space.available) >> 20, req.directory_relative)));
        return false;
    }
    // Frames are numbered by their position among the viewport frames since the
    // start (0, 1, 2...), every stride-th one captured.
    CaptureSequence sequence =
        CaptureSequence::make(0, req.count, req.stride, req.directory, req.prefix,
                              capture_format(req.format));
    writer_ = std::make_unique<CaptureSequenceWriter>(std::move(sequence), slots_);
    writer_->set_png_writer(write_png_file);
    active_ = Active{req, std::move(w.responder), frame, 0, false};
    return true;
}

void FrameRecorder::record(VkCommandBuffer cmd, std::uint32_t slot, std::uint64_t frame,
                           const ReadbackSource& src, engine::rhi::GpuAllocator& allocator) {
    if (waiting_ && !active_ && !arm(frame, src)) return;
    if (!active_ || active_->last_recorded) return;
    Active& a = *active_;
    const std::uint64_t index = a.seen++;
    if (!writer_->sequence().contains(index)) return; // between strides
    (void)writer_->record(cmd, slot, index, src, allocator); // failures are counted
    if (index == writer_->sequence().last()) a.last_recorded = true;
}

void FrameRecorder::on_slot_complete(std::uint32_t slot) {
    if (writer_) writer_->on_slot_complete(slot);
}

void FrameRecorder::service() {
    if (active_ && active_->last_recorded && writer_ && writer_->idle()) finish();
}

void FrameRecorder::finish() {
    Active a = std::move(*active_);
    active_.reset();
    writer_->flush(); // joins the file writes; the last copies were taken already
    const CaptureSequence& seq = writer_->sequence();
    const std::uint64_t total = seq.count();
    const std::uint64_t written = writer_->written();
    const std::uint64_t failed = writer_->failed();
    const VkExtent2D extent = writer_->extent();

    remote::Json files = remote::Json::array();
    std::uint64_t bytes = 0;
    for (std::uint64_t k = 0; k < total; ++k) {
        const fs::path file = seq.path_for(k * seq.stride());
        std::error_code ec;
        const std::uintmax_t size = fs::file_size(file, ec);
        if (ec) continue; // a frame that failed to write has no file
        bytes += size;
        files.push_back(a.request.directory_relative + "/" +
                        engine::core::path_to_utf8(file.filename()));
    }
    const std::string format(capture_extension(seq.format()));
    writer_.reset(); // `seq` is gone with it
    if (failed != 0 || written != total) {
        a.responder.reply(fail(std::format(
            "view.record: {} of {} frames could not be written ({} written to '{}'); the log has "
            "the reasons (disk full? files locked?)",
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
