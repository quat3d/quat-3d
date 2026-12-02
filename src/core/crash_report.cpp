// Crash reports — see engine/core/crash_report.hpp. This file holds the
// platform-independent parts: the configuration, the lock-free log tail and
// the report's header and footer.

#include "engine/core/crash_report.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>
#include <string>
#include <system_error>
#include <vector>

#include "crash_report_internal.hpp"
#include "engine/core/utf8_path.hpp"
#include "engine/version.hpp"

namespace engine::core {

namespace crash_detail {

namespace {

std::array<PathChar, k_max_path> g_directory{};
std::array<char, 256>            g_build_id{};
std::atomic<bool>                g_installed{false};

// ---- the log tail ------------------------------------------------------------
//
// A writer claims a slot by sequence number, marks it busy (stamp 0), copies
// its text and publishes it with stamp = sequence + 1. The handler copies a
// slot only when the stamp it reads before and after the copy is the one it
// expects, so a line being rewritten at the moment of the crash is skipped,
// never torn.

constexpr std::size_t k_tail_lines = 48;
constexpr std::size_t k_tail_bytes = 240;

struct TailSlot {
    std::atomic<std::uint64_t> stamp{0};
    std::atomic<std::uint32_t> size{0};
    std::array<char, k_tail_bytes> text{};
};

std::array<TailSlot, k_tail_lines> g_tail;
std::atomic<std::uint64_t>         g_tail_next{0};

void append(char* buf, std::size_t& n, std::string_view s) {
    const std::size_t take = utf8_prefix(s.data(), s.size(), k_tail_bytes - n);
    std::memcpy(buf + n, s.data(), take);
    n += take;
}

thread_local int t_thread_depth = 0; // crash_thread_enter nesting

// Copies tail line `seq` into `out` (k_tail_bytes); returns its size, or -1
// when the slot no longer holds it.
long read_tail(std::uint64_t seq, char* out) {
    TailSlot& slot = g_tail[seq % k_tail_lines];
    if (slot.stamp.load(std::memory_order_acquire) != seq + 1) return -1;
    const std::uint32_t size = std::min<std::uint32_t>(slot.size.load(std::memory_order_relaxed),
                                                       static_cast<std::uint32_t>(k_tail_bytes));
    std::memcpy(out, slot.text.data(), size);
    std::atomic_thread_fence(std::memory_order_acquire);
    if (slot.stamp.load(std::memory_order_relaxed) != seq + 1) return -1;
    return static_cast<long>(size);
}

} // namespace

std::size_t utf8_prefix(const char* s, std::size_t size, std::size_t max) {
    if (size <= max) return size;
    std::size_t n = max;
    // s[n] is the first byte left out: when it continues a character
    // (10xxxxxx), that character started at or before n - 1; drop it whole.
    while (n > 0 && (static_cast<unsigned char>(s[n]) & 0xC0U) == 0x80U) --n;
    return n;
}

const PathChar* directory() { return g_directory.data(); }
const char*     build_id() { return g_build_id.data(); }

char* format_u64(std::uint64_t value, char* end) {
    char* p = end;
    do {
        *--p = static_cast<char>('0' + value % 10);
        value /= 10;
    } while (value != 0);
    return p;
}

char* format_hex(std::uint64_t value, char* end) {
    char* p = end;
    do {
        *--p = "0123456789abcdef"[value & 15];
        value >>= 4;
    } while (value != 0);
    *--p = 'x';
    *--p = '0';
    return p;
}

bool report_path(std::uint64_t seconds, std::uint64_t pid, PathChar* out, const char* suffix) {
    std::size_t n = 0;
    const auto put = [&](const char* s) {
        for (; *s != '\0'; ++s) {
            if (n + 1 >= k_max_path) return false;
            out[n++] = static_cast<PathChar>(*s);
        }
        return true;
    };
    for (const PathChar* d = g_directory.data(); *d != 0; ++d) {
        if (n + 1 >= k_max_path) return false;
        out[n++] = *d;
    }
    char digits[24];
    char* const end = digits + sizeof(digits) - 1;
    *end = '\0';
    bool ok = put("/crash-") && put(format_u64(seconds, end)) && put("-");
    ok = ok && put(format_u64(pid, end)) && put(suffix);
    out[ok ? n : 0] = 0;
    return ok;
}

void emit_text(Emit emit, void* sink, const char* text) { emit(sink, text, std::strlen(text)); }

void emit_u64(Emit emit, void* sink, std::uint64_t value) {
    char digits[24];
    char* const end = digits + sizeof(digits);
    const char* first = format_u64(value, end);
    emit(sink, first, static_cast<std::size_t>(end - first));
}

void emit_hex(Emit emit, void* sink, std::uint64_t value) {
    char digits[24];
    char* const end = digits + sizeof(digits);
    const char* first = format_hex(value, end);
    emit(sink, first, static_cast<std::size_t>(end - first));
}

void emit_header(Emit emit, void* sink, std::uint64_t seconds, std::uint64_t pid) {
    emit_text(emit, sink, "quat-3d crash report\ntime: ");
    emit_u64(emit, sink, seconds);
    emit_text(emit, sink, "\npid: ");
    emit_u64(emit, sink, pid);
    emit_text(emit, sink, "\nbuild: ");
    emit_text(emit, sink, build_id());
    emit_text(emit, sink, "\n");
}

void emit_tail_and_end(Emit emit, void* sink) {
    const std::uint64_t next = g_tail_next.load(std::memory_order_acquire);
    const std::uint64_t first = next > k_tail_lines ? next - k_tail_lines : 0;
    emit_text(emit, sink, "--- log (last ");
    emit_u64(emit, sink, next - first);
    emit_text(emit, sink, " lines) ---\n");
    char line[k_tail_bytes];
    for (std::uint64_t seq = first; seq < next; ++seq) {
        const long size = read_tail(seq, line);
        if (size < 0) continue;
        emit(sink, line, static_cast<std::size_t>(size));
        emit_text(emit, sink, "\n");
    }
    emit_text(emit, sink, "--- end ---\n");
}

} // namespace crash_detail

void crash_tail_note(std::string_view category, std::string_view level, std::string_view message) {
    using namespace crash_detail;
    const std::uint64_t seq = g_tail_next.fetch_add(1, std::memory_order_relaxed);
    TailSlot& slot = g_tail[seq % k_tail_lines];
    slot.stamp.store(0, std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_release);
    std::size_t n = 0;
    append(slot.text.data(), n, "[");
    append(slot.text.data(), n, category);
    append(slot.text.data(), n, "]");
    if (!level.empty()) {
        append(slot.text.data(), n, "[");
        append(slot.text.data(), n, level);
        append(slot.text.data(), n, "]");
    }
    append(slot.text.data(), n, " ");
    // One line per entry: a newline inside the message ends it.
    const std::size_t nl = message.find('\n');
    append(slot.text.data(), n, message.substr(0, nl));
    slot.size.store(static_cast<std::uint32_t>(n), std::memory_order_relaxed);
    slot.stamp.store(seq + 1, std::memory_order_release);
}

namespace detail {

std::string crash_tail_text(std::size_t max_lines) {
    std::string out;
    crash_detail::emit_tail_and_end(
        [](void* sink, const char* data, std::size_t size) { static_cast<std::string*>(sink)->append(data, size); },
        &out);
    // Keep only the lines themselves, newest `max_lines`.
    const std::size_t body = out.find('\n') + 1;
    const std::size_t end = out.rfind("--- end ---");
    std::vector<std::string> lines;
    for (std::size_t at = body; at < end;) {
        const std::size_t nl = out.find('\n', at);
        lines.push_back(out.substr(at, nl - at));
        at = nl + 1;
    }
    const std::size_t from = lines.size() > max_lines ? lines.size() - max_lines : 0;
    std::string joined;
    for (std::size_t i = from; i < lines.size(); ++i) joined += (joined.empty() ? "" : "\n") + lines[i];
    return joined;
}

} // namespace detail

std::string default_build_id() {
    std::string id = std::string("quat3d ") + quat3d::version_string();
#if defined(__clang__)
    id += " clang " + std::to_string(__clang_major__) + "." + std::to_string(__clang_minor__);
#elif defined(_MSC_VER)
    id += " msvc " + std::to_string(_MSC_VER);
#elif defined(__GNUC__)
    id += " gcc " + std::to_string(__GNUC__) + "." + std::to_string(__GNUC_MINOR__);
#endif
#if defined(NDEBUG)
    id += " release";
#else
    id += " debug";
#endif
    return id;
}

namespace {

// Deletes all but the newest `keep - 1` reports (the next crash makes `keep`).
void prune(const std::filesystem::path& dir, std::size_t keep) {
    std::error_code ec;
    std::vector<std::filesystem::path> reports;
    for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string name = path_to_utf8(it->path().filename());
        if (!name.starts_with("crash-")) continue;
        if (name.ends_with(".txt")) {
            reports.push_back(it->path());
        } else if (name.ends_with(".txt.partial")) {
            std::filesystem::remove(it->path(), ec); // a handler that did not finish
            ec.clear();
        }
    }
    if (reports.size() < keep) return;
    // crash-<seconds>-<pid>.txt: name order is time order while seconds have
    // ten digits (until 2286).
    std::ranges::sort(reports);
    for (std::size_t i = 0; i + keep <= reports.size(); ++i) std::filesystem::remove(reports[i], ec);
}

} // namespace

std::expected<void, Error> install_crash_handler(const CrashReportConfig& config) {
    using namespace crash_detail;
    std::error_code ec;
    std::filesystem::create_directories(config.directory, ec);
    if (ec) {
        return std::unexpected(Error{"crash reports: cannot create " + path_to_utf8(config.directory) + ": " +
                                     ec.message()});
    }
    std::filesystem::path dir = std::filesystem::absolute(config.directory, ec);
    if (ec) dir = config.directory;
    const auto& native = dir.native();
    std::size_t len = native.size();
    while (len > 1 && (native[len - 1] == '/' || native[len - 1] == '\\')) --len;
    if (len + 40 >= k_max_path) {
        return std::unexpected(Error{"crash reports: directory path too long: " + path_to_utf8(dir)});
    }
    std::copy_n(native.data(), len, g_directory.data());
    g_directory[len] = 0;
    const std::size_t id_len = std::min(config.build_id.size(), g_build_id.size() - 1);
    std::copy_n(config.build_id.data(), id_len, g_build_id.data());
    g_build_id[id_len] = '\0';
    if (config.keep > 0) prune(dir, config.keep);
    if (auto ok = install_platform(); !ok) return ok;
    g_installed.store(true, std::memory_order_release);
    return {};
}

bool crash_handler_installed() { return crash_detail::g_installed.load(std::memory_order_acquire); }

void crash_thread_enter() {
    if (crash_detail::t_thread_depth++ == 0) crash_detail::thread_enter_platform();
}

void crash_thread_exit() {
    if (crash_detail::t_thread_depth > 0 && --crash_detail::t_thread_depth == 0) {
        crash_detail::thread_exit_platform();
    }
}

std::filesystem::path crash_report_directory() {
    if (!crash_handler_installed()) return {};
    return std::filesystem::path(crash_detail::directory());
}

} // namespace engine::core
