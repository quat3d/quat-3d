#pragma once

// Reading and writing files under a root without a check-then-use race
// (#385). core::confine_to_root decides on the resolved path and hands back
// another (unresolved) one to open; a directory swapped for a symlink in
// between escapes the root. These functions never open by a path that was
// checked earlier: what they open is what they confine.
//
// POSIX: the path is walked one component at a time from a descriptor of the
// root, each component opened with openat(..., O_NOFOLLOW) relative to the
// directory opened before it. Symbolic links met on the way are read
// (readlinkat) and followed inside the same walk, so a link that stays in the
// root works and one that leaves it (an absolute target outside, or `..`
// above the root) is refused; `..` pops the walk's own directory stack and
// never asks the file system for a parent. This is the user-space form of
// openat2(2)'s RESOLVE_BENEATH, as Go's os.Root does it
// (go.dev/blog/osroot, Go 1.24).
//
// Windows: every operation opens each component relative to its parent's
// handle (NtCreateFile with a RootDirectory and FILE_OPEN_REPARSE_POINT), keeps
// each directory open with a data access right and without FILE_SHARE_DELETE
// (so it cannot be renamed or replaced meanwhile), and creates the temporary
// file, renames and deletes relative to the leaf's parent handle, as Go's
// os.Root does. Writes and removals follow no link. Reads read a link's
// target from its reparse data and follow it inside the same walk, as the
// POSIX walk does: a target that stays in the root works; one that leaves it,
// or names a share, a device or a pipe (\\host\share, \\.\pipe\x), is
// refused without being opened, so nothing outside the root is ever
// contacted. Only name surrogates (symbolic links, junctions) are links: a
// file or directory with another reparse tag (OneDrive placeholders, dedup,
// WOF compression) is opened normally.
// Component names Win32 would reinterpret (`:` streams, DOS device names,
// a trailing dot or space) are refused.
//
// Limits (as Go documents for os.Root): a hard link inside the root to a
// file outside it is read like any file in the root (writes replace the link
// by rename, never write through it); and a directory the walk holds open
// that is moved out of the root while an operation runs is still used
// (openat keeps working in it). Both need local write access to the tree.
//
// `relative` follows confine_to_root's rules (UTF-8, not empty, not absolute,
// no `..` that leaves the root). The root itself is trusted (an operator or
// the engine chose it), symlinks in its own path included.

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "engine/core/error.hpp"

namespace engine::core {

struct ConfinedError {
    enum class Kind : std::uint8_t {
        invalid,     // the path itself is malformed (empty, absolute, NUL, ...)
        escapes,     // it leaves the root (`..`, or a symlink pointing out)
        not_found,   // a component does not exist
        not_regular, // the target is a directory, device, FIFO, ...
        too_large,   // over the caller's byte limit
        io,          // anything else the OS reported
    };
    Kind        kind = Kind::io;
    std::string message; // what is wrong, without the path (callers add it)
    // The failure is in reaching ConfinedRoot::base (it, or a folder above it,
    // is missing or a link), not in the path below it. Callers that name the
    // file in their message use this to name the folder instead.
    bool base = false;

    [[nodiscard]] Error error() const { return Error{message}; }
};

// A confinement boundary below a trusted root: `base` (generic, relative to
// `root`, may be empty; engine-chosen, e.g. assets/data/ for remote data
// files) is reached from `root` without following any link — a symlink or
// junction on the way to it, or the base itself being one, is refused — and
// every path is then confined to it. Swapping the base, a folder above it or
// anything below it for a link after a check cannot move the boundary.
struct ConfinedRoot {
    std::filesystem::path root;
    std::string           base;
};

// A regular file opened read-only through the confined walk (#385): a
// handle, so streaming readers (audio) never re-open it by name. Reads are
// positional (pread / ReadFile at an offset), seek only moves the position.
class ConfinedFile {
public:
    ConfinedFile() = default;
    ConfinedFile(ConfinedFile&& other) noexcept;
    ConfinedFile& operator=(ConfinedFile&& other) noexcept;
    ConfinedFile(const ConfinedFile&) = delete;
    ConfinedFile& operator=(const ConfinedFile&) = delete;
    ~ConfinedFile();

    [[nodiscard]] bool is_open() const { return handle_ != k_closed; }
    // Size when it was opened.
    [[nodiscard]] std::uint64_t size() const { return size_; }
    [[nodiscard]] std::uint64_t tell() const { return pos_; }
    // Moves the read position (past the end is allowed: reads return 0).
    void seek(std::uint64_t offset) { pos_ = offset; }
    // Reads up to out.size() bytes at the position and advances it; 0 at the
    // end of the file.
    [[nodiscard]] std::expected<std::size_t, ConfinedError> read(std::span<std::byte> out);

private:
    friend std::expected<ConfinedFile, ConfinedError> open_confined(const ConfinedRoot& at,
                                                                    std::string_view relative);
    static constexpr std::intptr_t k_closed = -1;
    void close();

    std::intptr_t handle_ = k_closed; // fd (POSIX) or HANDLE (Windows)
    std::uint64_t size_ = 0;
    std::uint64_t pos_ = 0;
};

// Opens the regular file `relative` under `root` for reading.
[[nodiscard]] std::expected<ConfinedFile, ConfinedError>
open_confined(const ConfinedRoot& at, std::string_view relative);
[[nodiscard]] inline std::expected<ConfinedFile, ConfinedError>
open_confined(const std::filesystem::path& root, std::string_view relative) {
    return open_confined(ConfinedRoot{root, {}}, relative);
}

// The whole regular file `relative` under `root`, if at most `max_bytes`.
[[nodiscard]] std::expected<std::vector<std::byte>, ConfinedError>
read_confined(const ConfinedRoot& at, std::string_view relative, std::uint64_t max_bytes);
[[nodiscard]] inline std::expected<std::vector<std::byte>, ConfinedError>
read_confined(const std::filesystem::path& root, std::string_view relative, std::uint64_t max_bytes) {
    return read_confined(ConfinedRoot{root, {}}, relative, max_bytes);
}

// Replaces (or creates) `relative` under `root` with `bytes` crash-safely, as
// write_file_durably does (temporary file in the same directory, flushed,
// renamed over the target). Missing directories inside the root are created.
// A symlink at the target itself is replaced, never written through.
[[nodiscard]] std::expected<void, ConfinedError>
write_confined(const ConfinedRoot& at, std::string_view relative, std::span<const std::byte> bytes);
[[nodiscard]] inline std::expected<void, ConfinedError>
write_confined(const std::filesystem::path& root, std::string_view relative,
               std::span<const std::byte> bytes) {
    return write_confined(ConfinedRoot{root, {}}, relative, bytes);
}

// Deletes the file (or symlink) `relative` under `root`; a symlink is
// removed itself, never followed. Directories are refused.
[[nodiscard]] std::expected<void, ConfinedError>
remove_confined(const ConfinedRoot& at, std::string_view relative);
[[nodiscard]] inline std::expected<void, ConfinedError>
remove_confined(const std::filesystem::path& root, std::string_view relative) {
    return remove_confined(ConfinedRoot{root, {}}, relative);
}

// Renames the file (or symlink, never followed) `from` to `to`, both confined
// to the same root: each is walked as write_confined / remove_confined walk
// theirs, and the rename is relative to the two walked directories, so
// neither path can be swapped for a link between the walk and the rename.
// Missing directories above `to` are created. A target that exists is
// refused (message "the target already exists") unless `replace`; a
// directory source or target is refused (`not_regular`). The refusal is
// atomic where the OS has a no-replace rename (renameat2 RENAME_NOREPLACE,
// renameatx_np RENAME_EXCL, NtSetInformationFile without ReplaceIfExists).
// Used by the asset database to move a file and its `.meta`.
[[nodiscard]] std::expected<void, ConfinedError>
rename_confined(const ConfinedRoot& at, std::string_view from, std::string_view to, bool replace = false);
[[nodiscard]] inline std::expected<void, ConfinedError>
rename_confined(const std::filesystem::path& root, std::string_view from, std::string_view to,
                bool replace = false) {
    return rename_confined(ConfinedRoot{root, {}}, from, to, replace);
}

namespace detail {
// Test hook: called with a step counter before each component is opened, so
// a test can swap a directory for a symlink between the steps. Not
// thread-safe; set it only in tests and reset it to nullptr afterwards.
using ConfineStepHook = void (*)(void* user, std::size_t step);
// The step writes and removals report after the walk, right before the
// file is created, renamed or deleted in the walked directory.
inline constexpr std::size_t k_step_after_walk = ~std::size_t{0};
// The step POSIX walks report right before a directory on the path (the
// base included) is opened, after it was inspected: the window in which a
// folder can turn into a symlink between fstatat and openat (#434).
inline constexpr std::size_t k_step_before_dir_open = ~std::size_t{0} - 1;
void set_confine_step_hook(ConfineStepHook hook, void* user);
} // namespace detail

} // namespace engine::core
