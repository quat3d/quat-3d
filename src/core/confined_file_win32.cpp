// Windows side of core/confined_file.hpp: reads verify the opened handle's
// final path; writes pin every directory on the way (no FILE_SHARE_DELETE, no
// reparse points) before the durable write.

#if defined(_WIN32)

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <string>
#include <system_error>
#include <utility>

#include "confined_file_internal.hpp"
#include "engine/core/durable_file.hpp"

namespace engine::core {

namespace {

namespace fs = std::filesystem;
using Kind = ConfinedError::Kind;
using confined::fail;

class Handle {
public:
    explicit Handle(HANDLE h) : h_(h) {}
    Handle(Handle&& other) noexcept : h_(std::exchange(other.h_, INVALID_HANDLE_VALUE)) {}
    Handle& operator=(Handle&& other) noexcept {
        if (this != &other) {
            if (valid()) (void)CloseHandle(h_);
            h_ = std::exchange(other.h_, INVALID_HANDLE_VALUE);
        }
        return *this;
    }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    ~Handle() {
        if (valid()) (void)CloseHandle(h_);
    }
    [[nodiscard]] HANDLE get() const { return h_; }
    [[nodiscard]] HANDLE release() { return std::exchange(h_, INVALID_HANDLE_VALUE); }
    [[nodiscard]] bool valid() const { return h_ != INVALID_HANDLE_VALUE; }

private:
    HANDLE h_ = INVALID_HANDLE_VALUE;
};

[[nodiscard]] std::string win_error(DWORD err) {
    return std::system_category().message(static_cast<int>(err));
}

[[nodiscard]] Kind kind_of(DWORD err) {
    return err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND ? Kind::not_found : Kind::io;
}

// The handle's resolved path (links, junctions and 8.3 names resolved).
[[nodiscard]] std::wstring final_path(HANDLE h) {
    std::wstring buf(MAX_PATH, L'\0');
    for (;;) {
        const DWORD n = GetFinalPathNameByHandleW(h, buf.data(), static_cast<DWORD>(buf.size()),
                                                  FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
        if (n == 0) return {};
        if (n < buf.size()) {
            buf.resize(n);
            return buf;
        }
        buf.resize(static_cast<std::size_t>(n) + 1);
    }
}

// Whether `path` is `root` or lies below it (case-insensitively, as NTFS
// names compare by default).
[[nodiscard]] bool inside(const std::wstring& root, const std::wstring& path, bool allow_equal) {
    std::wstring base = root;
    while (!base.empty() && (base.back() == L'\\' || base.back() == L'/')) base.pop_back();
    if (path.size() < base.size()) return false;
    if (CompareStringOrdinal(path.data(), static_cast<int>(base.size()), base.data(),
                             static_cast<int>(base.size()), TRUE) != CSTR_EQUAL) {
        return false;
    }
    if (path.size() == base.size()) return allow_equal;
    return path[base.size()] == L'\\';
}

constexpr DWORD k_share_no_delete = FILE_SHARE_READ | FILE_SHARE_WRITE;

[[nodiscard]] Handle open_dir(const fs::path& dir, DWORD extra_flags) {
    return Handle(CreateFileW(dir.c_str(), FILE_READ_ATTRIBUTES, k_share_no_delete, nullptr,
                              OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | extra_flags, nullptr));
}

[[nodiscard]] std::expected<std::wstring, ConfinedError> root_final_path(const fs::path& root,
                                                                         Handle& out) {
    out = open_dir(root, 0);
    if (!out.valid()) {
        const DWORD err = GetLastError();
        return fail(kind_of(err), "cannot open the project root: " + win_error(err));
    }
    std::wstring path = final_path(out.get());
    if (path.empty()) return fail(Kind::io, "cannot resolve the project root");
    return path;
}

} // namespace

std::expected<ConfinedFile, ConfinedError> open_confined(const fs::path& root,
                                                       std::string_view relative) {
    auto parts = confined::split_relative(relative);
    if (!parts) return std::unexpected(parts.error());
    fs::path file_path = root;
    for (const fs::path& part : *parts) file_path /= part;

    Handle root_handle(INVALID_HANDLE_VALUE);
    auto canon_root = root_final_path(root, root_handle);
    if (!canon_root) return std::unexpected(canon_root.error());

    confined::step(0);
    Handle file(CreateFileW(file_path.c_str(), GENERIC_READ,
                            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                            OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
    if (!file.valid()) {
        const DWORD err = GetLastError();
        if (kind_of(err) == Kind::not_found) return fail(Kind::not_found, "no such file");
        return fail(Kind::io, "cannot open: " + win_error(err));
    }
    // What was opened, wherever links led, must be inside the root.
    if (!inside(*canon_root, final_path(file.get()), /*allow_equal=*/false)) {
        return fail(Kind::escapes, "the path escapes the project root (it resolves outside it)");
    }
    BY_HANDLE_FILE_INFORMATION info{};
    if (GetFileType(file.get()) != FILE_TYPE_DISK ||
        GetFileInformationByHandle(file.get(), &info) == 0 ||
        (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
        return fail(Kind::not_regular, "not a regular file");
    }
    LARGE_INTEGER size{};
    if (GetFileSizeEx(file.get(), &size) == 0 || size.QuadPart < 0) {
        return fail(Kind::io, "cannot read its size: " + win_error(GetLastError()));
    }
    ConfinedFile out;
    out.handle_ = reinterpret_cast<std::intptr_t>(file.release());
    out.size_ = static_cast<std::uint64_t>(size.QuadPart);
    return out;
}

std::expected<std::size_t, ConfinedError> ConfinedFile::read(std::span<std::byte> out) {
    if (!is_open()) return fail(Kind::io, "the file is closed");
    if (out.empty()) return std::size_t{0};
    OVERLAPPED at{};
    at.Offset = static_cast<DWORD>(pos_ & 0xFFFFFFFFULL);
    at.OffsetHigh = static_cast<DWORD>(pos_ >> 32U);
    const auto chunk = static_cast<DWORD>(std::min<std::size_t>(out.size(), 1U << 30U));
    DWORD      got = 0;
    if (ReadFile(reinterpret_cast<HANDLE>(handle_), out.data(), chunk, &got, &at) == 0) {
        const DWORD err = GetLastError();
        if (err == ERROR_HANDLE_EOF) return std::size_t{0};
        return fail(Kind::io, "cannot read: " + win_error(err));
    }
    pos_ += got;
    return static_cast<std::size_t>(got);
}

void ConfinedFile::close() {
    if (handle_ != k_closed) {
        (void)CloseHandle(reinterpret_cast<HANDLE>(std::exchange(handle_, k_closed)));
    }
}

namespace {

// The directories of `relative` below the root, each opened without
// FILE_SHARE_DELETE (so it cannot be renamed, deleted or replaced while the
// handle is open) and refused when it is a reparse point (symlink,
// junction) or resolves outside the root. With `create`, missing ones are
// created first. Returns the leaf's full path.
struct Pinned {
    Handle              root{INVALID_HANDLE_VALUE};
    std::vector<Handle> dirs;
    fs::path            leaf;
};

[[nodiscard]] std::expected<Pinned, ConfinedError> pin_parents(const fs::path& root,
                                                                std::string_view relative,
                                                                bool create) {
    auto parts = confined::split_relative(relative);
    if (!parts) return std::unexpected(parts.error());
    Pinned out;
    auto canon_root = root_final_path(root, out.root);
    if (!canon_root) return std::unexpected(canon_root.error());
    fs::path dir = root;
    for (std::size_t i = 0; i + 1 < parts->size(); ++i) {
        if ((*parts)[i] == "..") {
            return fail(Kind::invalid, "`..` is not supported in a path written to");
        }
        dir /= (*parts)[i];
        confined::step(i);
        if (create && CreateDirectoryW(dir.c_str(), nullptr) == 0 &&
            GetLastError() != ERROR_ALREADY_EXISTS) {
            return fail(Kind::io, "cannot create a directory: " + win_error(GetLastError()));
        }
        Handle h = open_dir(dir, FILE_FLAG_OPEN_REPARSE_POINT);
        if (!h.valid()) {
            const DWORD err = GetLastError();
            return fail(kind_of(err), "cannot open a directory on the path: " + win_error(err));
        }
        BY_HANDLE_FILE_INFORMATION info{};
        if (GetFileInformationByHandle(h.get(), &info) == 0 ||
            (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
            return fail(Kind::not_found, "a file is in the way of a directory");
        }
        if ((info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
            return fail(Kind::escapes, "the path escapes the project root (a directory on it is a "
                                       "link, which writes do not follow)");
        }
        if (!inside(*canon_root, final_path(h.get()), /*allow_equal=*/false)) {
            return fail(Kind::escapes, "the path escapes the project root (it resolves outside it)");
        }
        out.dirs.push_back(std::move(h));
    }
    if (parts->back() == "..") return fail(Kind::invalid, "expected a file path");
    out.leaf = dir / parts->back();
    return out;
}

} // namespace

std::expected<void, ConfinedError> write_confined(const fs::path& root, std::string_view relative,
                                                  std::span<const std::byte> bytes) {
    auto pinned = pin_parents(root, relative, /*create=*/true);
    if (!pinned) return std::unexpected(pinned.error());
    // write_file_durably's temporary file and MoveFileExW stay in the pinned
    // directory; MoveFileExW replaces a link at the target instead of
    // following it.
    if (auto ok = write_file_durably(pinned->leaf, bytes); !ok) {
        return fail(Kind::io, ok.error().message);
    }
    return {};
}

std::expected<void, ConfinedError> remove_confined(const fs::path& root, std::string_view relative) {
    auto pinned = pin_parents(root, relative, /*create=*/false);
    if (!pinned) return std::unexpected(pinned.error());
    // DeleteFileW removes a symlink itself, never its target.
    if (DeleteFileW(pinned->leaf.c_str()) == 0) {
        const DWORD err = GetLastError();
        if (kind_of(err) == Kind::not_found) return fail(Kind::not_found, "no such file");
        if (err == ERROR_ACCESS_DENIED) return fail(Kind::not_regular, "cannot delete (a directory?)");
        return fail(Kind::io, "cannot delete: " + win_error(err));
    }
    return {};
}

} // namespace engine::core

#endif // _WIN32
