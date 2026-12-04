#pragma once

// Windows helpers shared by confined_file_win32.cpp (writes, removals) and
// confined_file_win32_read.cpp (the read walk): handle-relative opens, reparse
// point classification, and the pinned parent walk.

#if defined(_WIN32)

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winternl.h>

#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "confined_file_internal.hpp"

namespace engine::core::winfs {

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

[[nodiscard]] inline std::string win_error(DWORD err) {
    return std::system_category().message(static_cast<int>(err));
}

[[nodiscard]] inline Kind kind_of(DWORD err) {
    return err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND ? Kind::not_found : Kind::io;
}

// The handle's resolved path (links, junctions and 8.3 names resolved).
[[nodiscard]] inline std::wstring final_path(HANDLE h) {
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

// Whether `path` is the directory `parent` plus the component `name` (both
// final paths; the on-disk case of `name` may differ from the one asked for).
[[nodiscard]] inline bool is_child_named(const std::wstring& parent, const std::wstring& path,
                                         const std::wstring& name) {
    std::wstring want = parent;
    while (!want.empty() && want.back() == L'\\') want.pop_back();
    want += L'\\';
    want += name;
    if (path.size() != want.size()) return false;
    return CompareStringOrdinal(path.data(), static_cast<int>(path.size()), want.data(),
                                static_cast<int>(want.size()), TRUE) == CSTR_EQUAL;
}

inline constexpr DWORD k_share_all = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;
inline constexpr DWORD k_share_no_delete = FILE_SHARE_READ | FILE_SHARE_WRITE;
// A data access right: the I/O manager applies the sharing check (and so the
// missing FILE_SHARE_DELETE) only to opens asking for read, write or delete
// access; FILE_READ_ATTRIBUTES alone would pin nothing.
inline constexpr DWORD k_dir_access = FILE_LIST_DIRECTORY | FILE_TRAVERSE | FILE_READ_ATTRIBUTES | SYNCHRONIZE;

[[nodiscard]] inline Handle open_dir(const fs::path& dir, DWORD extra_flags) {
    return Handle(CreateFileW(dir.c_str(), k_dir_access, k_share_no_delete, nullptr, OPEN_EXISTING,
                              FILE_FLAG_BACKUP_SEMANTICS | extra_flags, nullptr));
}

#ifndef FILE_OPEN_REPARSE_POINT
#define FILE_OPEN_REPARSE_POINT 0x00200000
#endif
#ifndef FILE_OPEN
#define FILE_OPEN 0x00000001
#endif
#ifndef FILE_CREATE
#define FILE_CREATE 0x00000002
#endif
#ifndef FILE_OPEN_IF
#define FILE_OPEN_IF 0x00000003
#endif
#ifndef FILE_DIRECTORY_FILE
#define FILE_DIRECTORY_FILE 0x00000001
#endif
#ifndef FILE_NON_DIRECTORY_FILE
#define FILE_NON_DIRECTORY_FILE 0x00000040
#endif
#ifndef FILE_SYNCHRONOUS_IO_NONALERT
#define FILE_SYNCHRONOUS_IO_NONALERT 0x00000020
#endif

inline constexpr NTSTATUS k_name_not_found = static_cast<NTSTATUS>(0xC0000034L);
inline constexpr NTSTATUS k_path_not_found = static_cast<NTSTATUS>(0xC000003AL);
inline constexpr NTSTATUS k_not_a_directory = static_cast<NTSTATUS>(0xC0000103L);
inline constexpr NTSTATUS k_is_a_directory = static_cast<NTSTATUS>(0xC00000BAL);
inline constexpr NTSTATUS k_not_resolved = static_cast<NTSTATUS>(0xC0000280L); // STATUS_REPARSE_POINT_NOT_RESOLVED

[[nodiscard]] inline bool nt_ok(NTSTATUS status) { return status >= 0; }

[[nodiscard]] inline std::string nt_error(NTSTATUS status) {
    return win_error(RtlNtStatusToDosError(status));
}

// NtCreateFile of the single component `name` relative to the directory
// `dir`. With `open_link_itself` (the default), FILE_OPEN_REPARSE_POINT: a
// symlink or junction there is opened itself, never followed.
[[nodiscard]] inline NTSTATUS open_at(HANDLE dir, const std::wstring& name, ACCESS_MASK access, ULONG share,
                                      ULONG disposition, ULONG options, Handle& out,
                                      bool open_link_itself = true) {
    if (name.size() * sizeof(wchar_t) > 0xFFF0U) return k_name_not_found;
    UNICODE_STRING us{};
    us.Buffer = const_cast<PWSTR>(name.c_str());
    us.Length = static_cast<USHORT>(name.size() * sizeof(wchar_t));
    us.MaximumLength = us.Length;
    OBJECT_ATTRIBUTES oa{};
    oa.Length = sizeof(oa);
    oa.RootDirectory = dir;
    oa.ObjectName = &us;
    oa.Attributes = OBJ_CASE_INSENSITIVE;
    IO_STATUS_BLOCK io{};
    HANDLE h = nullptr;
    const ULONG flags = options | FILE_SYNCHRONOUS_IO_NONALERT | (open_link_itself ? FILE_OPEN_REPARSE_POINT : 0U);
    const NTSTATUS status = NtCreateFile(&h, access, &oa, &io, nullptr, FILE_ATTRIBUTE_NORMAL, share,
                                         disposition, flags, nullptr, 0);
    out = Handle(nt_ok(status) ? h : INVALID_HANDLE_VALUE);
    return status;
}

// What a handle opened with FILE_OPEN_REPARSE_POINT is. Only name surrogates
// (symbolic links, junctions: IO_REPARSE_TAG_* with bit 29) are links.
// Cloud Files placeholders (OneDrive), dedup and WOF-compressed files carry a
// reparse tag too, but a file system filter serves them in place.
struct ReparseInfo {
    DWORD attributes = 0;
    DWORD tag = 0;

    [[nodiscard]] bool reparse() const { return (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0; }
    [[nodiscard]] bool name_surrogate() const { return reparse() && (tag & 0x20000000U) != 0; }
    [[nodiscard]] bool directory() const { return (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0; }
};

[[nodiscard]] inline std::optional<ReparseInfo> reparse_info(HANDLE h) {
    FILE_ATTRIBUTE_TAG_INFO info{};
    if (GetFileInformationByHandleEx(h, FileAttributeTagInfo, &info, sizeof(info)) == 0) return std::nullopt;
    return ReparseInfo{info.FileAttributes, info.ReparseTag};
}

// Opens `name` in `dir` like open_at but lets a non-link reparse point's
// handler serve it (what a normal open does). Afterwards the handle must
// still sit directly in `dir`: if a link was swapped in meanwhile, the open
// followed it, and this refuses the result.
[[nodiscard]] inline NTSTATUS open_through_tag(HANDLE dir, const std::wstring& name, ACCESS_MASK access,
                                               ULONG share, ULONG options, Handle& out) {
    const NTSTATUS status = open_at(dir, name, access, share, FILE_OPEN, options, out, /*open_link_itself=*/false);
    if (!nt_ok(status)) return status;
    if (!is_child_named(final_path(dir), final_path(out.get()), name)) {
        out = Handle(INVALID_HANDLE_VALUE);
        return k_not_resolved;
    }
    return status;
}

// The parent directories of `relative` below the root, each opened relative
// to the one before it (no link followed, none may be a link), kept open
// with a data access right and without FILE_SHARE_DELETE so none can be
// renamed, deleted or replaced until the operation is done. With `create`,
// missing ones are created inside the walk.
struct Pinned {
    Handle              root{INVALID_HANDLE_VALUE};
    std::vector<Handle> dirs;
    std::wstring        leaf;

    [[nodiscard]] HANDLE dir() const { return dirs.empty() ? root.get() : dirs.back().get(); }
};

[[nodiscard]] std::expected<Pinned, ConfinedError> pin_parents(const fs::path& root,
                                                                std::string_view relative, bool create,
                                                                bool leaf_is_dir = false);

} // namespace engine::core::winfs

#endif // _WIN32
