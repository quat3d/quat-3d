// view.record (A14, #545): a numbered image sequence of the rendered view,
// the remote counterpart of QUAT_SCREENSHOT_SEQUENCE (src/app/capture_sequence.hpp).
//
// The handler validates and confines the request; the application layer
// (src/app/frame_recorder.cpp) captures the frames. The reply is deferred: a
// recording spans frames, so it parks its Responder like render.screenshot and
// debug.step do, and answers once the last file is on disk. One recording runs
// at a time; a second request is refused at once.

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <string>
#include <system_error>
#include <utility>

#include "engine/core/json_fields.hpp"
#include "engine/core/utf8_path.hpp"
#include "internal.hpp"

namespace engine::remote::world {
namespace {

constexpr std::size_t k_max_prefix = 64;

// A file-name fragment: letters, digits, '_', '-' and '.', not starting with
// '.', so a prefix can never name a directory, an absolute path or a hidden
// file, and holds no '%' (the file-name pattern's own character).
[[nodiscard]] bool valid_prefix(const std::string& prefix) {
    if (prefix.empty() || prefix.size() > k_max_prefix || prefix.front() == '.') return false;
    return std::ranges::all_of(prefix, [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
               c == '_' || c == '-' || c == '.';
    });
}

void view_record(Context& ctx, const Json& params, Responder responder) {
    constexpr core::EnumName<RecordFormat> formats[] = {
        {"png", RecordFormat::png},
        {"ppm", RecordFormat::ppm},
    };
    core::JsonFields f(params, "");
    RecordRequest request;
    std::int64_t count = 0;
    std::string  relative;
    f.integer("count", count, 1, k_max_record_frames)
        .integer("stride", request.stride, 1, k_max_record_stride)
        .string("prefix", request.prefix, k_max_prefix + 1)
        .enumeration("format", request.format, formats);
    // An absent (or null) count leaves 0: the field is required.
    if (count == 0 && f.ok()) {
        f.fail("count", "required (how many frames to record, 1.." +
                            std::to_string(k_max_record_frames) + ")");
    }
    // project_path reads `directory`, confines it to the project root (no
    // absolute path, no `..`, no symlink out) and normalises it.
    auto directory = project_path(ctx, f, "directory", relative);
    if (!directory) {
        RpcError error = directory.error();
        // confine_to_root words this for files; here it names a folder.
        if (error.message.find("project root") != std::string::npos &&
            error.message.find("not the project root") != std::string::npos) {
            error.message = "directory: name a folder below the project root (e.g. \"captures\"); "
                            "the project root itself is not allowed";
        }
        responder.reply(std::unexpected(std::move(error)));
        return;
    }
    if (auto ok = finish(f); !ok) {
        responder.reply(std::unexpected(ok.error()));
        return;
    }
    request.count = static_cast<std::uint32_t>(count);
    if (!valid_prefix(request.prefix)) {
        responder.reply(bad_params(
            "prefix: expected 1.." + std::to_string(k_max_prefix) +
            " characters from [A-Za-z0-9_.-] that do not start with '.' (a file-name start, "
            "not a path)"));
        return;
    }
    if (static_cast<std::uint64_t>(request.count) * request.stride > k_max_record_span) {
        responder.reply(bad_params("count * stride: " + std::to_string(request.count) + " x " +
                                   std::to_string(request.stride) + " spans more than " +
                                   std::to_string(k_max_record_span) +
                                   " rendered frames (an hour at 60 fps); lower count or stride"));
        return;
    }
    std::error_code ec;
    if (std::filesystem::exists(*directory, ec) && !std::filesystem::is_directory(*directory, ec)) {
        responder.reply(bad_params("directory: '" + relative + "' exists and is not a directory"));
        return;
    }
    request.project_root = ctx.services.project_root();
    request.directory = std::move(*directory);
    request.directory_relative = std::move(relative);
    if (!ctx.services.record_frames) {
        responder.reply(unavailable("rendering (view.record)"));
        return;
    }
    ctx.services.record_frames(request, std::move(responder));
}

RpcResult view_record_cancel(Context& ctx, const Json& params) {
    core::JsonFields f(params, "");
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    if (!ctx.services.cancel_record) return unavailable("rendering (view.record)");
    return Json{{"cancelled", ctx.services.cancel_record()}};
}

} // namespace

void register_view_record_commands(RpcServer& server, const ContextPtr& ctx) {
    server.add_deferred_method(
        "view.record",
        "Record rendered frames as numbered images: {count (1..3600), stride?=1 (every nth "
        "rendered frame, 1..600), directory (relative to the project root; created if missing), "
        "prefix?=\"frame_\", format?=\"png\"|\"ppm\"} -> {directory, files:[\"<directory>/"
        "<prefix>00000.png\", ...], count, stride, first_frame, width, height, format, bytes}. "
        "The scene view without editor UI; replies once the last file is written, so a "
        "recording takes count x stride frames. One recording at a time (the second is refused). "
        "Pair with debug.pause / debug.step for deterministic frames.",
        [ctx](const Json& p, Responder r) { view_record(*ctx, p, std::move(r)); });
    server.add_method("view.record_cancel",
                      "Stop the running (or waiting) view.record: {} -> {cancelled}. The "
                      "recording's own request answers with an error; files already written stay.",
                      [ctx](const Json& p) { return view_record_cancel(*ctx, p); });
}

} // namespace engine::remote::world
