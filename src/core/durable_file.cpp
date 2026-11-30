// Crash-safe file replacement — see include/engine/core/durable_file.hpp.

#include "engine/core/durable_file.hpp"

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstdint>
#include <cstring>
#include <string>
#include <system_error>
#include <utility>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

#include "engine/core/utf8_path.hpp"

namespace engine::core {

namespace {

namespace fs = std::filesystem;

[[nodiscard]] std::unexpected<Error> fail(std::string what) {
    return std::unexpected(Error{std::move(what)});
}

[[nodiscard]] std::string temp_prefix(const fs::path& path) {
    return core::path_to_utf8(path.filename()) + ".tmp-";
}

[[nodiscard]] std::uint64_t process_id() {
#if defined(_WIN32)
    return GetCurrentProcessId();
#else
    return static_cast<std::uint64_t>(::getpid());
#endif
}

// Unique across processes (the pid) and across writes in this process.
[[nodiscard]] fs::path temp_path_for(const fs::path& path) {
    static std::atomic<std::uint64_t> counter{0};
    fs::path tmp = path;
    tmp += ".tmp-" + std::to_string(process_id()) + "-" + std::to_string(counter.fetch_add(1));
    return tmp;
}

#if defined(_WIN32)

[[nodiscard]] std::string win_error(DWORD err) {
    return std::system_category().message(static_cast<int>(err));
}

struct OwnedHandle {
    HANDLE h = INVALID_HANDLE_VALUE;
    explicit OwnedHandle(HANDLE handle) : h(handle) {}
    OwnedHandle(const OwnedHandle&) = delete;
    OwnedHandle& operator=(const OwnedHandle&) = delete;
    ~OwnedHandle() { (void)close(); }
    [[nodiscard]] bool close() {
        const bool ok = h == INVALID_HANDLE_VALUE || CloseHandle(h) != 0;
        h = INVALID_HANDLE_VALUE;
        return ok;
    }
};

[[nodiscard]] std::expected<void, Error> write_and_replace(const fs::path& tmp,
                                                           const fs::path& path,
                                                           std::span<const std::byte> bytes) {
    OwnedHandle file(CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                 FILE_ATTRIBUTE_NORMAL, nullptr));
    if (file.h == INVALID_HANDLE_VALUE) {
        return fail("cannot create " + path_to_utf8(tmp) + ": " + win_error(GetLastError()));
    }
    std::size_t off = 0;
    DWORD       err = 0;
    while (err == 0 && off < bytes.size()) {
        const auto chunk = static_cast<DWORD>(std::min<std::size_t>(bytes.size() - off, 1U << 20U));
        DWORD written = 0;
        if (WriteFile(file.h, bytes.data() + off, chunk, &written, nullptr) == 0 || written == 0) {
            err = GetLastError();
            if (err == 0) err = ERROR_WRITE_FAULT; // a zero-byte write must still end the loop
        }
        off += written;
    }
    if (err == 0 && FlushFileBuffers(file.h) == 0) err = GetLastError();
    if (!file.close() && err == 0) err = GetLastError();
    if (err != 0) {
        (void)DeleteFileW(tmp.c_str());
        return fail("cannot write " + path_to_utf8(tmp) + ": " + win_error(err));
    }
    if (MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) ==
        0) {
        err = GetLastError();
        (void)DeleteFileW(tmp.c_str());
        return fail("cannot replace " + path_to_utf8(path) + ": " + win_error(err));
    }
    return {};
}

#else

[[nodiscard]] std::string errno_text(int err) { return std::strerror(err); }

// fsync, or F_FULLFSYNC where fsync does not reach stable storage (macOS;
// falls back to fsync on file systems that refuse it).
[[nodiscard]] bool sync_fd(int fd) {
#if defined(__APPLE__)
    if (::fcntl(fd, F_FULLFSYNC) == 0) return true;
#endif
    while (::fsync(fd) != 0) {
        if (errno != EINTR) return false;
    }
    return true;
}

[[nodiscard]] std::expected<void, Error> write_and_replace(const fs::path& tmp,
                                                           const fs::path& path,
                                                           std::span<const std::byte> bytes) {
    const int fd = ::open(tmp.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0644);
    if (fd < 0) return fail("cannot create " + path_to_utf8(tmp) + ": " + errno_text(errno));
    int         err = 0;
    std::size_t off = 0;
    while (err == 0 && off < bytes.size()) {
        const ssize_t n = ::write(fd, bytes.data() + off, bytes.size() - off);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) {
            err = n < 0 ? errno : EIO;
        } else {
            off += static_cast<std::size_t>(n);
        }
    }
    if (err == 0 && !sync_fd(fd)) err = errno;
    if (::close(fd) != 0 && err == 0) err = errno;
    if (err != 0) {
        (void)::unlink(tmp.c_str());
        return fail("cannot write " + path_to_utf8(tmp) + ": " + errno_text(err));
    }
    if (::rename(tmp.c_str(), path.c_str()) != 0) {
        err = errno;
        (void)::unlink(tmp.c_str());
        return fail("cannot replace " + path_to_utf8(path) + ": " + errno_text(err));
    }
    // Make the rename durable. The new contents are already on disk, so a
    // failure here leaves a complete file either way: not an error.
    const fs::path dir = path.has_parent_path() ? path.parent_path() : fs::path(".");
    if (const int dfd = ::open(dir.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC); dfd >= 0) {
        (void)sync_fd(dfd);
        (void)::close(dfd);
    }
    return {};
}

#endif

} // namespace

std::expected<void, Error> write_file_durably(const fs::path& path,
                                              std::span<const std::byte> bytes) {
    std::error_code ec;
    if (path.has_parent_path()) {
        fs::create_directories(path.parent_path(), ec);
        if (ec) {
            return fail("cannot create " + path_to_utf8(path.parent_path()) + ": " + ec.message());
        }
    }
    return write_and_replace(temp_path_for(path), path, bytes);
}

std::size_t remove_stale_temp_files(const fs::path& path, std::chrono::seconds min_age) {
    const fs::path    dir = path.has_parent_path() ? path.parent_path() : fs::path(".");
    const std::string prefix = temp_prefix(path);
    const auto        now = fs::file_time_type::clock::now();
    std::size_t       removed = 0;
    std::error_code   ec;
    fs::directory_iterator it(dir, ec);
    if (ec) return 0;
    for (const fs::directory_iterator end; it != end; it.increment(ec)) {
        if (ec) break;
        const fs::directory_entry& entry = *it;
        if (!path_to_utf8(entry.path().filename()).starts_with(prefix)) continue;
        std::error_code entry_ec;
        if (!entry.is_regular_file(entry_ec) || entry_ec) continue;
        const auto written = entry.last_write_time(entry_ec);
        if (entry_ec || now - written < min_age) continue;
        if (fs::remove(entry.path(), entry_ec) && !entry_ec) ++removed;
    }
    return removed;
}

} // namespace engine::core
