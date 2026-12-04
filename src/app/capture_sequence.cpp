#include "app/capture_sequence.hpp"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <cstdio>
#include <format>
#include <fstream>
#include <utility>

#include "engine/core/confined_file.hpp"
#include "engine/core/utf8_path.hpp"

namespace quat::app {

namespace {

using engine::core::Error;
using engine::core::make_error;

// Decimal digits only (no sign, no spaces): QUAT_SCREENSHOT_SEQUENCE is typed
// by people and scripts, so "-1" and " 5" are errors, not surprises.
std::expected<std::uint64_t, Error> parse_index(std::string_view text, std::string_view which) {
    if (text.empty()) {
        return std::unexpected(
            make_error(std::format("QUAT_SCREENSHOT_SEQUENCE: the {} frame is missing "
                                   "(expected <first>:<last>, e.g. 60:179)",
                                   which)));
    }
    std::uint64_t value = 0;
    for (const char c : text) {
        if (c < '0' || c > '9') {
            return std::unexpected(make_error(
                std::format("QUAT_SCREENSHOT_SEQUENCE: the {} frame '{}' is not a whole number "
                            "(expected <first>:<last>, e.g. 60:179)",
                            which, text)));
        }
        value = value * 10 + static_cast<std::uint64_t>(c - '0');
        if (value > k_max_sequence_index) {
            return std::unexpected(make_error(
                std::format("QUAT_SCREENSHOT_SEQUENCE: the {} frame '{}' is above the limit of {}",
                            which, text, k_max_sequence_index)));
        }
    }
    return value;
}

} // namespace

std::expected<CaptureSequence, Error> CaptureSequence::parse(std::string_view range,
                                                             const std::filesystem::path& pattern) {
    const std::size_t colon = range.find(':');
    if (colon == std::string_view::npos) {
        return std::unexpected(make_error(
            std::format("QUAT_SCREENSHOT_SEQUENCE='{}': expected <first>:<last> (inclusive frame "
                        "indices, e.g. 60:179)",
                        range)));
    }
    auto first = parse_index(range.substr(0, colon), "first");
    if (!first) return std::unexpected(first.error());
    auto last = parse_index(range.substr(colon + 1), "last");
    if (!last) return std::unexpected(last.error());
    if (*last < *first) {
        return std::unexpected(make_error(std::format(
            "QUAT_SCREENSHOT_SEQUENCE='{}': the last frame {} is before the first frame {}",
            range, *last, *first)));
    }
    const std::uint64_t count = *last - *first + 1;
    if (count > k_max_sequence_frames) {
        return std::unexpected(make_error(
            std::format("QUAT_SCREENSHOT_SEQUENCE='{}': {} frames is more than the limit of {} "
                        "per run; split the range over several runs",
                        range, count, k_max_sequence_frames)));
    }

    const std::string text = engine::core::path_to_utf8(pattern);
    const std::string shown = "QUAT_SCREENSHOT='" + text + "'";
    if (pattern.empty() || !pattern.has_filename()) {
        return std::unexpected(make_error(
            shown + ": a sequence needs a file-name pattern such as out/frame_%05d.ppm"));
    }
    const std::size_t percent = text.find('%');
    if (percent == std::string::npos) {
        return std::unexpected(make_error(
            shown + ": a sequence needs a frame number in the file name: exactly one %0<N>d "
                    "(N = 1..9 digits), such as out/frame_%05d.ppm"));
    }
    // %0<N>d: one digit 1..9 between the 0 and the d.
    if (text.size() < percent + 4 || text[percent + 1] != '0' || text[percent + 2] < '1' ||
        text[percent + 2] > '9' || text[percent + 3] != 'd') {
        return std::unexpected(make_error(
            shown + ": the frame number must be written %0<N>d with N from 1 to 9 (such as "
                    "%05d)"));
    }
    if (text.find('%', percent + 1) != std::string::npos) {
        return std::unexpected(
            make_error(shown + ": only one % is allowed, the single %0<N>d frame number"));
    }
    if (text.find_last_of("/\\") != std::string::npos && text.find_last_of("/\\") > percent) {
        return std::unexpected(make_error(
            shown + ": the frame number belongs in the file name, not in a directory name"));
    }

    CaptureSequence seq;
    seq.first_ = *first;
    seq.last_ = *last;
    seq.number_base_ = *first; // the frame index numbers the file
    seq.directory_ = pattern.parent_path();
    seq.prefix_ = text.substr(0, percent);
    seq.width_ = static_cast<std::uint32_t>(text[percent + 2] - '0');
    seq.suffix_ = text.substr(percent + 4);
    return seq;
}

std::string_view capture_extension(CaptureFormat format) {
    return format == CaptureFormat::png ? "png" : "ppm";
}

CaptureSequence CaptureSequence::make(std::uint64_t first, std::uint64_t count,
                                      std::uint64_t stride, const std::filesystem::path& root,
                                      std::string_view directory, std::string_view prefix,
                                      CaptureFormat format) {
    CaptureSequence seq;
    seq.first_ = first;
    seq.stride_ = stride;
    seq.last_ = first + (count - 1) * stride;
    seq.number_base_ = 0;
    seq.format_ = format;
    seq.confine_root_ = root;
    seq.directory_ = engine::core::path_from_utf8(directory);
    seq.prefix_ = std::string(directory) + "/" + std::string(prefix);
    seq.width_ = 5;
    seq.suffix_ = "." + std::string(capture_extension(format));
    return seq;
}

std::filesystem::path CaptureSequence::path_for(std::uint64_t frame) const {
    const std::uint64_t number = number_base_ + (frame - first_) / stride_;
    return engine::core::path_from_utf8(
        std::format("{}{:0{}}{}", prefix_, number, static_cast<std::size_t>(width_), suffix_));
}

bool is_bgra(VkFormat format) {
    return format == VK_FORMAT_B8G8R8A8_SRGB || format == VK_FORMAT_B8G8R8A8_UNORM;
}

engine::rhi::GpuBuffer create_readback_buffer(engine::rhi::GpuAllocator& allocator,
                                              VkExtent2D extent) {
    auto buf = allocator.create_buffer(readback_bytes(extent), VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                       VMA_MEMORY_USAGE_AUTO,
                                       VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT |
                                           VMA_ALLOCATION_CREATE_MAPPED_BIT);
    if (!buf) return {};
    return std::move(*buf);
}

void record_readback_copy(VkCommandBuffer cmd, const ReadbackSource& src, VkBuffer buffer) {
    VkImageMemoryBarrier2 to_src{};
    to_src.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
    to_src.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    to_src.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
    to_src.dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    to_src.dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
    to_src.oldLayout = src.layout;
    to_src.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    to_src.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    to_src.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    to_src.image = src.image;
    to_src.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    VkDependencyInfo dep{};
    dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dep.imageMemoryBarrierCount = 1;
    dep.pImageMemoryBarriers = &to_src;
    vkCmdPipelineBarrier2(cmd, &dep);

    VkBufferImageCopy region{};
    region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    region.imageExtent = {src.extent.width, src.extent.height, 1};
    vkCmdCopyImageToBuffer(cmd, src.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buffer, 1,
                           &region);

    VkImageMemoryBarrier2 restore = to_src;
    restore.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    restore.srcAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
    restore.dstStageMask = src.restore_stage;
    restore.dstAccessMask = 0;
    restore.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    restore.newLayout = src.layout;
    dep.pImageMemoryBarriers = &restore;
    vkCmdPipelineBarrier2(cmd, &dep);
}

namespace {

// The bytes write_ppm writes.
std::vector<std::byte> ppm_bytes(VkExtent2D extent, bool bgra, const std::uint8_t* texels) {
    const std::string header = std::format("P6\n{} {}\n255\n", extent.width, extent.height);
    const std::size_t pixels = static_cast<std::size_t>(extent.width) * extent.height;
    std::vector<std::byte> out(header.size() + pixels * 3);
    std::memcpy(out.data(), header.data(), header.size());
    std::byte* dst = out.data() + header.size();
    for (std::size_t i = 0; i < pixels; ++i) {
        const std::uint8_t* p = texels + i * 4;
        dst[i * 3 + 0] = static_cast<std::byte>(bgra ? p[2] : p[0]);
        dst[i * 3 + 1] = static_cast<std::byte>(p[1]);
        dst[i * 3 + 2] = static_cast<std::byte>(bgra ? p[0] : p[2]);
    }
    return out;
}

} // namespace

std::expected<void, Error> write_ppm(const std::filesystem::path& path, VkExtent2D extent,
                                     bool bgra, const std::uint8_t* texels) {
    // fs::path all the way: a non-ASCII path (e.g. CJK on Windows) must not go
    // through a narrow fopen.
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        return std::unexpected(
            make_error("could not open " + engine::core::path_to_utf8(path) + " for writing"));
    }
    out << "P6\n" << extent.width << ' ' << extent.height << "\n255\n";
    std::vector<std::uint8_t> row(static_cast<std::size_t>(extent.width) * 3);
    for (std::uint32_t y = 0; y < extent.height; ++y) {
        const std::uint8_t* line = texels + static_cast<std::size_t>(y) * extent.width * 4;
        for (std::uint32_t x = 0; x < extent.width; ++x) {
            const std::uint8_t* p = line + static_cast<std::size_t>(x) * 4;
            row[x * 3 + 0] = bgra ? p[2] : p[0];
            row[x * 3 + 1] = p[1];
            row[x * 3 + 2] = bgra ? p[0] : p[2];
        }
        out.write(reinterpret_cast<const char*>(row.data()),
                  static_cast<std::streamsize>(row.size()));
    }
    out.close();
    if (!out) {
        return std::unexpected(make_error("write failed for " + engine::core::path_to_utf8(path)));
    }
    return {};
}

CaptureSequenceWriter::CaptureSequenceWriter(CaptureSequence sequence, std::uint32_t slots)
    : sequence_(std::move(sequence)), slots_(slots) {}

CaptureSequenceWriter::~CaptureSequenceWriter() { reap(0); }

bool CaptureSequenceWriter::record(VkCommandBuffer cmd, std::uint32_t slot, std::uint64_t frame,
                                   const ReadbackSource& src,
                                   engine::rhi::GpuAllocator& allocator) {
    if (!sequence_.contains(frame) || slot >= slots_.size()) return false;
    if (sequence_.format() == CaptureFormat::png && !png_encoder_) {
        std::fprintf(stderr, "[screenshot] frame %llu: no PNG writer is set\n",
                     static_cast<unsigned long long>(frame));
        ++failed_;
        return false;
    }
    Slot& s = slots_[slot];
    if (s.pending) {
        // The slot's previous frame was never collected: its fence was not
        // waited before reuse. Better a dropped frame than a torn one.
        std::fprintf(stderr, "[screenshot] frame %llu dropped: its readback slot is still busy\n",
                     static_cast<unsigned long long>(*s.pending));
        s.pending.reset();
        ++failed_;
    }
    if (s.buffer.handle() == VK_NULL_HANDLE || s.buffer.size() < readback_bytes(src.extent)) {
        s.buffer = create_readback_buffer(allocator, src.extent); // first use, or grown by a resize
    }
    if (s.buffer.handle() == VK_NULL_HANDLE || s.buffer.mapped() == nullptr) {
        std::fprintf(stderr, "[screenshot] frame %llu: could not allocate the readback buffer\n",
                     static_cast<unsigned long long>(frame));
        ++failed_;
        return false;
    }
    record_readback_copy(cmd, src, s.buffer.handle());
    s.extent = src.extent;
    extent_ = src.extent;
    s.bgra = is_bgra(src.format);
    s.pending = frame;
    return true;
}

void CaptureSequenceWriter::reap(std::size_t keep) {
    while (writes_.size() > keep) {
        const auto done = writes_.front().get();
        writes_.erase(writes_.begin());
        if (done) {
            ++written_;
        } else {
            ++failed_;
            std::fprintf(stderr, "[screenshot] %s\n", done.error().message.c_str());
        }
    }
}

void CaptureSequenceWriter::reap_ready() {
    while (!writes_.empty() &&
           writes_.front().wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        reap(writes_.size() - 1);
    }
}

void CaptureSequenceWriter::on_slot_complete(std::uint32_t slot) {
    if (slot >= slots_.size() || !slots_[slot].pending) return;
    Slot& s = slots_[slot];
    const std::uint64_t frame = *s.pending;
    s.pending.reset();
    if (auto seen = s.buffer.invalidate_mapped(); !seen) {
        ++failed_;
        std::fprintf(stderr, "[screenshot] frame %llu: %s\n", static_cast<unsigned long long>(frame),
                     seen.error().message.c_str());
        return;
    }
    // The buffer is reused by the slot's next frame two frames from now: take
    // the pixels, and convert and write them off the main thread.
    const std::size_t bytes = static_cast<std::size_t>(readback_bytes(s.extent));
    const auto*       px = static_cast<const std::uint8_t*>(s.buffer.mapped());
    std::vector<std::uint8_t> texels(px, px + bytes);
    constexpr std::size_t     k_writes_in_flight = 4;
    reap(k_writes_in_flight - 1); // a run that outpaces the disk waits here, not in memory
    writes_.push_back(std::async(
        std::launch::async,
        [path = sequence_.path_for(frame), root = sequence_.confine_root(), extent = s.extent,
         bgra = s.bgra,
         png = sequence_.format() == CaptureFormat::png ? png_encoder_ : ImageEncodeFn{},
         texels = std::move(texels)]() -> std::expected<void, Error> {
            if (root.empty()) return write_ppm(path, extent, bgra, texels.data());
            // A confined sequence: the walk from the root refuses a link out of
            // it and never opens by a path that was checked earlier (#385).
            std::vector<std::byte> bytes;
            if (png) {
                auto encoded = png(extent, bgra, texels.data());
                if (!encoded) return std::unexpected(encoded.error());
                bytes = std::move(*encoded);
            } else {
                bytes = ppm_bytes(extent, bgra, texels.data());
            }
            const std::string relative = engine::core::path_to_generic_utf8(path);
            if (auto ok = engine::core::write_confined(root, relative, bytes); !ok) {
                return std::unexpected(
                    make_error("could not write " + relative + ": " + ok.error().message));
            }
            return {};
        }));
}

void CaptureSequenceWriter::flush() {
    for (std::uint32_t slot = 0; slot < slots_.size(); ++slot) on_slot_complete(slot);
    reap(0);
}

} // namespace quat::app
