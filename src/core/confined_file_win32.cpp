// Windows side of core/confined_file.hpp. Reads verify the opened handle's
// final path. Writes and removals open every component relative to its
// parent's handle (NtCreateFile with OBJECT_ATTRIBUTES.RootDirectory and
// FILE_OPEN_REPARSE_POINT: no link is followed), keep each directory open
// without FILE_SHARE_DELETE and with a data access right (so the sharing
// check applies and it cannot be renamed or replaced), and create, rename
// and delete relative to the leaf's parent handle, as Go's os.Root does on
// Windows (go.dev/blog/osroot).

#if defined(_WIN32)

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winternl.h>

#include <algorithm>
#include <optional>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <random>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "confined_file_internal.hpp"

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

// Whether `path` is `root` or lies below it. Both come from
// GetFinalPathNameByHandleW(FILE_NAME_NORMALIZED), which returns the on-disk
// case, so the compare is exact: case-insensitively, a folder with
// per-directory case sensitivity could pass for another.
[[nodiscard]] bool inside(const std::wstring& root, const std::wstring& path, bool allow_equal) {
    std::wstring base = root;
    while (!base.empty() && (base.back() == L'\\' || base.back() == L'/')) base.pop_back();
    if (path.size() < base.size()) return false;
    if (CompareStringOrdinal(path.data(), static_cast<int>(base.size()), base.data(),
                             static_cast<int>(base.size()), FALSE) != CSTR_EQUAL) {
        return false;
    }
    if (path.size() == base.size()) return allow_equal;
    return path[base.size()] == L'\\';
}

constexpr DWORD k_share_no_delete = FILE_SHARE_READ | FILE_SHARE_WRITE;
// A data access right: the I/O manager applies the sharing check (and so the
// missing FILE_SHARE_DELETE) only to opens asking for read, write or delete
// access; FILE_READ_ATTRIBUTES alone would pin nothing.
constexpr DWORD k_dir_access = FILE_LIST_DIRECTORY | FILE_TRAVERSE | FILE_READ_ATTRIBUTES | SYNCHRONIZE;

[[nodiscard]] Handle open_dir(const fs::path& dir, DWORD extra_flags) {
    return Handle(CreateFileW(dir.c_str(), k_dir_access, k_share_no_delete, nullptr, OPEN_EXISTING,
                              FILE_FLAG_BACKUP_SEMANTICS | extra_flags, nullptr));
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

namespace {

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

constexpr NTSTATUS k_name_not_found = static_cast<NTSTATUS>(0xC0000034L);
constexpr NTSTATUS k_path_not_found = static_cast<NTSTATUS>(0xC000003AL);
constexpr NTSTATUS k_not_a_directory = static_cast<NTSTATUS>(0xC0000103L);
constexpr NTSTATUS k_is_a_directory = static_cast<NTSTATUS>(0xC00000BAL);

[[nodiscard]] bool nt_ok(NTSTATUS status) { return status >= 0; }

[[nodiscard]] std::string nt_error(NTSTATUS status) { return win_error(RtlNtStatusToDosError(status)); }

// NtCreateFile of the single component `name` relative to the directory
// `dir`. FILE_OPEN_REPARSE_POINT: a symlink or junction there is opened
// itself, never followed.
[[nodiscard]] NTSTATUS open_at(HANDLE dir, const std::wstring& name, ACCESS_MASK access, ULONG share,
                               ULONG disposition, ULONG options, Handle& out) {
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
    const NTSTATUS status = NtCreateFile(&h, access, &oa, &io, nullptr, FILE_ATTRIBUTE_NORMAL, share,
                                         disposition,
                                         options | FILE_OPEN_REPARSE_POINT | FILE_SYNCHRONOUS_IO_NONALERT,
                                         nullptr, 0);
    out = Handle(nt_ok(status) ? h : INVALID_HANDLE_VALUE);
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
                                                                std::string_view relative,
                                                                bool create, bool leaf_is_dir = false) {
    auto parts = confined::split_relative(relative);
    if (!parts) return std::unexpected(parts.error());
    Pinned out;
    out.root = open_dir(root, 0);
    if (!out.root.valid()) {
        const DWORD err = GetLastError();
        return fail(kind_of(err), "cannot open the project root: " + win_error(err));
    }
    const std::size_t dirs = leaf_is_dir ? parts->size() : parts->size() - 1;
    for (std::size_t i = 0; i < dirs; ++i) {
        if ((*parts)[i] == "..") {
            return fail(Kind::invalid, "`..` is not supported in a path written to");
        }
        confined::step(i);
        Handle h(INVALID_HANDLE_VALUE);
        const NTSTATUS status =
            open_at(out.dir(), (*parts)[i].wstring(), k_dir_access, k_share_no_delete,
                    create ? FILE_OPEN_IF : FILE_OPEN, FILE_DIRECTORY_FILE, h);
        if (status == k_not_a_directory) {
            // A file symlink (fs::create_symlink, mklink without /d) to a
            // directory is not a directory to NtCreateFile when its reparse
            // point is opened: report it as the link it is, so a missing
            // base is never mistaken for a missing file below it (#434).
            Handle probe(INVALID_HANDLE_VALUE);
            BY_HANDLE_FILE_INFORMATION probed{};
            if (nt_ok(open_at(out.dir(), (*parts)[i].wstring(), FILE_READ_ATTRIBUTES | SYNCHRONIZE,
                              FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, FILE_OPEN, 0,
                              probe)) &&
                GetFileInformationByHandle(probe.get(), &probed) != 0 &&
                (probed.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
                return fail(Kind::escapes, "the path escapes the project root (a directory on it is a "
                                           "link, which writes do not follow)");
            }
            return fail(Kind::not_found, "a file is in the way of a directory");
        }
        if (status == k_name_not_found || status == k_path_not_found) {
            return fail(Kind::not_found, "no such file or directory");
        }
        if (!nt_ok(status)) return fail(Kind::io, "cannot open a directory on the path: " + nt_error(status));
        BY_HANDLE_FILE_INFORMATION info{};
        if (GetFileInformationByHandle(h.get(), &info) == 0) {
            return fail(Kind::io, "cannot inspect a directory on the path: " + win_error(GetLastError()));
        }
        if ((info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
            return fail(Kind::escapes, "the path escapes the project root (a directory on it is a "
                                       "link, which writes do not follow)");
        }
        out.dirs.push_back(std::move(h));
    }
    if (parts->back() == "..") return fail(Kind::invalid, "expected a file path");
    out.leaf = parts->back().wstring();
    return out;
}

// `relative` below `at.base`, each validated on its own (`relative` may not
// climb out of the base), as one path below the root. Nothing on it is
// followed as a link, so lexical containment is real.
[[nodiscard]] std::expected<std::string, ConfinedError> joined(const ConfinedRoot& at,
                                                               std::string_view relative) {
    if (auto parts = confined::split_relative(relative); !parts) return std::unexpected(parts.error());
    if (at.base.empty()) return std::string(relative);
    if (auto base = confined::split_relative(at.base); !base) return std::unexpected(base.error());
    return at.base + "/" + std::string(relative);
}

// Unpredictable, so a link planted at the name in advance is unlikely to
// exist (and FILE_CREATE + FILE_OPEN_REPARSE_POINT refuse one anyway).
[[nodiscard]] std::wstring temp_name(const std::wstring& leaf) {
    static std::atomic<std::uint64_t> counter{0};
    std::random_device rd;
    const std::uint64_t r = (std::uint64_t{rd()} << 32U) ^ rd() ^ counter.fetch_add(1);
    return leaf + L".tmp-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(r);
}

// NtSetInformationFile, looked up in ntdll (winternl.h does not declare it
// everywhere). The kernel32 wrapper SetFileInformationByHandle(FileRenameInfo)
// rejects a non-null RootDirectory with ERROR_INVALID_PARAMETER (it rewrites
// the name as a DOS path), so the handle-relative rename has to go to the
// native call, as Go's os.Root does on Windows.
using NtSetInformationFileFn = NTSTATUS(NTAPI*)(HANDLE, PIO_STATUS_BLOCK, PVOID, ULONG, ULONG);
constexpr ULONG k_file_rename_information = 10; // FILE_INFORMATION_CLASS::FileRenameInformation

[[nodiscard]] NtSetInformationFileFn nt_set_information_file() {
    static const auto fn = reinterpret_cast<NtSetInformationFileFn>(
        reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtSetInformationFile")));
    return fn;
}

// Renames the open file `h` to `name` in the directory `dir` (replacing what
// is there; a link at the name is replaced, not followed). FILE_RENAME_INFO
// has FILE_RENAME_INFORMATION's layout.
[[nodiscard]] NTSTATUS rename_at(HANDLE h, HANDLE dir, const std::wstring& name) {
    const NtSetInformationFileFn set_information = nt_set_information_file();
    if (set_information == nullptr) return static_cast<NTSTATUS>(0xC0000002L); // STATUS_NOT_IMPLEMENTED
    const std::size_t name_bytes = name.size() * sizeof(wchar_t);
    std::vector<std::uint64_t> buf((offsetof(FILE_RENAME_INFO, FileName) + name_bytes + sizeof(wchar_t) +
                                    sizeof(std::uint64_t) - 1) /
                                   sizeof(std::uint64_t));
    auto* info = reinterpret_cast<FILE_RENAME_INFO*>(buf.data());
    info->ReplaceIfExists = TRUE;
    info->RootDirectory = dir;
    info->FileNameLength = static_cast<DWORD>(name_bytes);
    std::copy(name.begin(), name.end(), info->FileName);
    IO_STATUS_BLOCK io{};
    return set_information(h, &io, info, static_cast<ULONG>(buf.size() * sizeof(std::uint64_t)),
                           k_file_rename_information);
}

[[nodiscard]] bool delete_open(HANDLE h) {
    FILE_DISPOSITION_INFO info{};
    info.DeleteFile = TRUE;
    return SetFileInformationByHandle(h, FileDispositionInfo, &info, sizeof(info)) != 0;
}

} // namespace

std::expected<ConfinedFile, ConfinedError> open_confined(const ConfinedRoot& at,
                                                       std::string_view relative) {
    auto parts = confined::split_relative(relative);
    if (!parts) return std::unexpected(parts.error());
    fs::path dir = at.root;
    if (!at.base.empty()) {
        auto base = confined::split_relative(at.base);
        if (!base) return std::unexpected(base.error());
        for (const fs::path& part : *base) dir /= part;
    }
    fs::path file_path = dir;
    for (const fs::path& part : *parts) file_path /= part;

    Handle root_handle(INVALID_HANDLE_VALUE);
    auto canon_root = root_final_path(at.root, root_handle);
    if (!canon_root) return std::unexpected(canon_root.error());
    // The boundary: the base, reached component by component relative to
    // each parent handle with no link followed (a reparse point on the way
    // is refused), and pinned (data access, no FILE_SHARE_DELETE) while the
    // file is opened and checked against it.
    std::optional<Pinned> base_pin;
    if (!at.base.empty()) {
        auto pinned = pin_parents(at.root, at.base, /*create=*/false, /*leaf_is_dir=*/true);
        if (!pinned) return std::unexpected(pinned.error());
        base_pin.emplace(std::move(*pinned));
        std::wstring canon_base = final_path(base_pin->dir());
        if (canon_base.empty()) return fail(Kind::io, "cannot resolve '" + at.base + "'");
        *canon_root = std::move(canon_base);
    }

    confined::step(0);
    // Reads open by path and check the final path afterwards, so the open
    // itself may follow a link to a named pipe (\\.\pipe\x) or a share.
    // Identification-level security quality of service keeps a pipe server
    // from impersonating this process (#479). Walking reads by handle, as
    // writes do, is the full fix; #479 tracks it.
    constexpr DWORD k_no_impersonation = SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION;
    Handle file(CreateFileW(file_path.c_str(), GENERIC_READ,
                            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                            OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | k_no_impersonation, nullptr));
    if (!file.valid()) {
        const DWORD err = GetLastError();
        if (kind_of(err) == Kind::not_found) return fail(Kind::not_found, "no such file");
        // A directory cannot be opened without FILE_FLAG_BACKUP_SEMANTICS.
        // Open the path a second time with it (by path, like the read above)
        // and decide from that handle (#434): its final path is checked
        // against the boundary, so a directory outside the root reads as an
        // escape, never as "not a regular file". It only classifies; nothing
        // is read through it.
        if (err == ERROR_ACCESS_DENIED) {
            const Handle probe(CreateFileW(file_path.c_str(), FILE_READ_ATTRIBUTES,
                                           FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                           nullptr, OPEN_EXISTING,
                                           FILE_FLAG_BACKUP_SEMANTICS | k_no_impersonation, nullptr));
            BY_HANDLE_FILE_INFORMATION probed{};
            if (probe.valid() && GetFileInformationByHandle(probe.get(), &probed) != 0 &&
                (probed.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
                if (!inside(*canon_root, final_path(probe.get()), /*allow_equal=*/true)) {
                    return fail(Kind::escapes,
                                "the path escapes the project root (it resolves outside it)");
                }
                return fail(Kind::not_regular, "not a regular file");
            }
        }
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

std::expected<void, ConfinedError> write_confined(const ConfinedRoot& at, std::string_view relative,
                                                  std::span<const std::byte> bytes) {
    auto path = joined(at, relative);
    if (!path) return std::unexpected(path.error());
    auto pinned = pin_parents(at.root, *path, /*create=*/true);
    if (!pinned) return std::unexpected(pinned.error());
    confined::step(detail::k_step_after_walk);

    // A directory at the target is refused up front (the rename would fail
    // with a less useful error).
    Handle existing(INVALID_HANDLE_VALUE);
    if (nt_ok(open_at(pinned->dir(), pinned->leaf, FILE_READ_ATTRIBUTES | SYNCHRONIZE,
                      FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, FILE_OPEN, 0, existing))) {
        BY_HANDLE_FILE_INFORMATION info{};
        if (GetFileInformationByHandle(existing.get(), &info) != 0 &&
            (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0 &&
            (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) == 0) {
            return fail(Kind::not_regular, "a directory is in the way");
        }
    }
    existing = Handle(INVALID_HANDLE_VALUE);

    // Temporary file, write, flush, rename over the target: all relative to
    // the pinned parent (the durable-replace sequence of durable_file.hpp).
    const std::wstring tmp_name = temp_name(pinned->leaf);
    Handle tmp(INVALID_HANDLE_VALUE);
    const NTSTATUS status = open_at(pinned->dir(), tmp_name, GENERIC_WRITE | DELETE | SYNCHRONIZE, 0,
                                    FILE_CREATE, FILE_NON_DIRECTORY_FILE, tmp);
    if (!nt_ok(status)) return fail(Kind::io, "cannot create a temporary file: " + nt_error(status));
    const auto give_up = [&tmp](std::string what) {
        (void)delete_open(tmp.get());
        return fail(Kind::io, std::move(what));
    };
    std::size_t off = 0;
    while (off < bytes.size()) {
        const auto chunk = static_cast<DWORD>(std::min<std::size_t>(bytes.size() - off, 1U << 20U));
        DWORD      written = 0;
        if (WriteFile(tmp.get(), bytes.data() + off, chunk, &written, nullptr) == 0 || written == 0) {
            const DWORD err = GetLastError();
            return give_up("cannot write the temporary file: " + win_error(err == 0 ? ERROR_WRITE_FAULT : err));
        }
        off += written;
    }
    if (FlushFileBuffers(tmp.get()) == 0) {
        return give_up("cannot flush the temporary file: " + win_error(GetLastError()));
    }
    if (const NTSTATUS renamed = rename_at(tmp.get(), pinned->dir(), pinned->leaf); !nt_ok(renamed)) {
        return give_up("cannot replace the file: " + nt_error(renamed));
    }
    // The rename itself, as MOVEFILE_WRITE_THROUGH did for the by-path write
    // (#434): flushing the renamed file's handle commits its new directory
    // entry. Best effort, like the POSIX directory fsync: the data is
    // complete either way.
    (void)FlushFileBuffers(tmp.get());
    return {};
}

std::expected<void, ConfinedError> remove_confined(const ConfinedRoot& at, std::string_view relative) {
    auto path = joined(at, relative);
    if (!path) return std::unexpected(path.error());
    auto pinned = pin_parents(at.root, *path, /*create=*/false);
    if (!pinned) return std::unexpected(pinned.error());
    confined::step(detail::k_step_after_walk);
    // Opened relative to the pinned parent; a link is deleted itself.
    Handle leaf(INVALID_HANDLE_VALUE);
    const NTSTATUS status =
        open_at(pinned->dir(), pinned->leaf, DELETE | FILE_READ_ATTRIBUTES | SYNCHRONIZE,
                FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, FILE_OPEN, FILE_NON_DIRECTORY_FILE, leaf);
    if (status == k_name_not_found || status == k_path_not_found) return fail(Kind::not_found, "no such file");
    if (status == k_is_a_directory) return fail(Kind::not_regular, "a directory, not a file");
    if (!nt_ok(status)) return fail(Kind::io, "cannot open for deletion: " + nt_error(status));
    if (!delete_open(leaf.get())) return fail(Kind::io, "cannot delete: " + win_error(GetLastError()));
    return {};
}

} // namespace engine::core

#endif // _WIN32
