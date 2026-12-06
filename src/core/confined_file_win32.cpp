// Windows side of core/confined_file.hpp: writes and removals (the read walk
// is in confined_file_win32_read.cpp). Every component is opened relative to
// its parent's handle (NtCreateFile with OBJECT_ATTRIBUTES.RootDirectory and
// FILE_OPEN_REPARSE_POINT: no link is followed), each directory is kept open
// without FILE_SHARE_DELETE and with a data access right (so the sharing
// check applies and it cannot be renamed or replaced), and the temporary
// file is created, renamed and deleted relative to the leaf's parent handle,
// as Go's os.Root does on Windows (go.dev/blog/osroot).

#if defined(_WIN32)

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <random>
#include <string>

#include "confined_file_win32.hpp"

namespace engine::core {

namespace winfs {

std::expected<Pinned, ConfinedError> pin_parents(const fs::path& root, std::string_view relative,
                                                 bool create, bool leaf_is_dir) {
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
        const std::wstring name = (*parts)[i].wstring();
        const NTSTATUS status = open_at(out.dir(), name, k_dir_access, k_share_no_delete,
                                        create ? FILE_OPEN_IF : FILE_OPEN, FILE_DIRECTORY_FILE, h);
        if (status == k_not_a_directory) {
            // A file symlink (fs::create_symlink, mklink without /d) to a
            // directory is not a directory to NtCreateFile when its reparse
            // point is opened: report it as the link it is, so a missing
            // base is never mistaken for a missing file below it (#434).
            Handle probe(INVALID_HANDLE_VALUE);
            if (nt_ok(open_at(out.dir(), name, FILE_READ_ATTRIBUTES | SYNCHRONIZE, k_share_all, FILE_OPEN, 0,
                              probe))) {
                const auto info = reparse_info(probe.get());
                if (info && info->name_surrogate()) {
                    return fail(Kind::escapes, "the path escapes the project root (a directory on it is a "
                                               "link, which writes do not follow)");
                }
            }
            return fail(Kind::not_found, "a file is in the way of a directory");
        }
        if (status == k_name_not_found || status == k_path_not_found) {
            return fail(Kind::not_found, "no such file or directory");
        }
        if (!nt_ok(status)) return fail(Kind::io, "cannot open a directory on the path: " + nt_error(status));
        const auto info = reparse_info(h.get());
        if (!info) {
            return fail(Kind::io, "cannot inspect a directory on the path: " + win_error(GetLastError()));
        }
        if (info->name_surrogate()) {
            return fail(Kind::escapes, "the path escapes the project root (a directory on it is a "
                                       "link, which writes do not follow)");
        }
        if (info->reparse()) {
            // Not a link (a OneDrive placeholder, ...): its handler serves it.
            Handle served(INVALID_HANDLE_VALUE);
            if (const NTSTATUS st = open_through_tag(out.dir(), name, k_dir_access, k_share_no_delete,
                                                     FILE_DIRECTORY_FILE, served);
                !nt_ok(st)) {
                return fail(Kind::io, "cannot open a directory on the path: " + nt_error(st));
            }
            h = std::move(served);
        }
        out.dirs.push_back(std::move(h));
    }
    if (parts->back() == "..") return fail(Kind::invalid, "expected a file path");
    out.leaf = parts->back().wstring();
    return out;
}

} // namespace winfs

namespace {

using namespace winfs;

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
[[nodiscard]] NTSTATUS rename_at(HANDLE h, HANDLE dir, const std::wstring& name, bool replace = true) {
    const NtSetInformationFileFn set_information = nt_set_information_file();
    if (set_information == nullptr) return static_cast<NTSTATUS>(0xC0000002L); // STATUS_NOT_IMPLEMENTED
    const std::size_t name_bytes = name.size() * sizeof(wchar_t);
    std::vector<std::uint64_t> buf((offsetof(FILE_RENAME_INFO, FileName) + name_bytes + sizeof(wchar_t) +
                                    sizeof(std::uint64_t) - 1) /
                                   sizeof(std::uint64_t));
    auto* info = reinterpret_cast<FILE_RENAME_INFO*>(buf.data());
    info->ReplaceIfExists = replace ? TRUE : FALSE;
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
        // A link (even to a directory) is replaced by the rename; a directory
        // with another reparse tag (a placeholder) is a directory.
        const auto info = reparse_info(existing.get());
        if (info && info->directory() && !info->name_surrogate()) {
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

std::expected<void, ConfinedError> rename_confined(const ConfinedRoot& at, std::string_view from,
                                                   std::string_view to, bool replace) {
    auto from_path = joined(at, from);
    if (!from_path) return std::unexpected(from_path.error());
    auto to_path = joined(at, to);
    if (!to_path) return std::unexpected(to_path.error());
    auto src = pin_parents(at.root, *from_path, /*create=*/false);
    if (!src) return std::unexpected(src.error());
    // The source is checked before the target walk may create folders.
    // The source is opened relative to its pinned parent (a link is renamed
    // itself) and renamed into the target's pinned parent.
    Handle leaf(INVALID_HANDLE_VALUE);
    const NTSTATUS status =
        open_at(src->dir(), src->leaf, DELETE | FILE_READ_ATTRIBUTES | SYNCHRONIZE,
                FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, FILE_OPEN, FILE_NON_DIRECTORY_FILE, leaf);
    if (status == k_name_not_found || status == k_path_not_found) return fail(Kind::not_found, "no such file");
    if (status == k_is_a_directory) return fail(Kind::not_regular, "a directory, not a file");
    if (!nt_ok(status)) return fail(Kind::io, "cannot open for renaming: " + nt_error(status));
    auto dst = pin_parents(at.root, *to_path, /*create=*/true);
    if (!dst) return std::unexpected(dst.error());
    confined::step(detail::k_step_after_walk);
    // A directory at the target is refused; an existing file only with `replace`.
    Handle existing(INVALID_HANDLE_VALUE);
    if (nt_ok(open_at(dst->dir(), dst->leaf, FILE_READ_ATTRIBUTES | SYNCHRONIZE,
                      FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, FILE_OPEN, 0, existing))) {
        const auto info = reparse_info(existing.get());
        if (info && info->directory() && !info->name_surrogate()) {
            return fail(Kind::not_regular, "a directory is in the way");
        }
        if (!replace) return fail(Kind::io, "the target already exists");
    }
    existing = Handle(INVALID_HANDLE_VALUE);
    // ReplaceIfExists = FALSE makes the refusal atomic.
    if (const NTSTATUS renamed = rename_at(leaf.get(), dst->dir(), dst->leaf, replace); !nt_ok(renamed)) {
        return fail(Kind::io, "cannot rename: " + nt_error(renamed));
    }
    return {};
}

} // namespace engine::core

#endif // _WIN32
