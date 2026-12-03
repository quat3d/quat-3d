// Windows read walk of core/confined_file.hpp (#479). Every component is
// opened relative to its parent's handle with FILE_OPEN_REPARSE_POINT, so no
// link is followed by the file system. A link met on the way (a name
// surrogate: symbolic link or junction) is read from its reparse data and
// followed in user space, as the POSIX walk does with readlinkat: a relative
// target continues from the link's directory, an absolute one must name
// something inside the root, and one that names a share, a device, a pipe or
// anything else outside is refused without being opened. Nothing outside the
// root is ever contacted (no SMB connection with the user's credentials, no
// pipe whose server could impersonate the client).
// References: go.dev/blog/osroot (Go 1.24's os.Root on Windows) and
// Microsoft's reparse point documentation (IsReparseTagNameSurrogate).

#if defined(_WIN32)

#include <cstddef>
#include <cstring>
#include <deque>
#include <string>

#include "confined_file_win32.hpp"

#include <winioctl.h> // after windows.h (in the header above)
#include "engine/core/path_confine.hpp"
#include "engine/core/utf8_path.hpp"

namespace engine::core {

namespace {

using namespace winfs;

constexpr DWORD k_tag_symlink = 0xA000000CU;     // IO_REPARSE_TAG_SYMLINK
constexpr DWORD k_tag_mount_point = 0xA0000003U; // IO_REPARSE_TAG_MOUNT_POINT (junctions)
constexpr DWORD k_symlink_flag_relative = 0x1U;
constexpr DWORD k_max_reparse_bytes = 16U * 1024U;

struct StoredLink {
    std::wstring substitute;
    bool         relative = false;
};

[[nodiscard]] std::uint16_t u16_at(const std::vector<std::byte>& b, std::size_t off) {
    std::uint16_t v = 0;
    std::memcpy(&v, b.data() + off, sizeof(v));
    return v;
}

// The target of the link `h` (opened with FILE_OPEN_REPARSE_POINT), from its
// reparse data: header (tag, data length, reserved), then
// {SubstituteNameOffset, SubstituteNameLength, PrintNameOffset,
// PrintNameLength}, for symlinks a flags word, then the name buffer.
[[nodiscard]] std::expected<StoredLink, ConfinedError> read_link(HANDLE h, DWORD tag) {
    if (tag != k_tag_symlink && tag != k_tag_mount_point) {
        return fail(Kind::escapes, "the path escapes the project root (a link on it is of a kind that is "
                                   "not followed)");
    }
    std::vector<std::byte> buf(k_max_reparse_bytes);
    DWORD                  got = 0;
    if (DeviceIoControl(h, FSCTL_GET_REPARSE_POINT, nullptr, 0, buf.data(), static_cast<DWORD>(buf.size()),
                        &got, nullptr) == 0) {
        return fail(Kind::io, "cannot read a link: " + win_error(GetLastError()));
    }
    const std::size_t fixed = tag == k_tag_symlink ? 12 : 8;
    const std::size_t names = 8 + fixed; // where the name buffer starts
    if (got < names) return fail(Kind::io, "a link's reparse data is truncated");
    const std::size_t sub_off = u16_at(buf, 8);
    const std::size_t sub_len = u16_at(buf, 10);
    if (sub_off % 2 != 0 || sub_len % 2 != 0 || names + sub_off + sub_len > got) {
        return fail(Kind::io, "a link's reparse data is malformed");
    }
    StoredLink out;
    out.substitute.resize(sub_len / 2);
    std::memcpy(out.substitute.data(), buf.data() + names + sub_off, sub_len);
    if (tag == k_tag_symlink) {
        DWORD flags = 0;
        std::memcpy(&flags, buf.data() + 16, sizeof(flags));
        out.relative = (flags & k_symlink_flag_relative) != 0;
    }
    return out;
}

// `\\?\C:\dir` as `C:\dir`, the form links and callers spell.
[[nodiscard]] std::wstring dos_form(std::wstring path) {
    if (path.starts_with(L"\\\\?\\") && path.size() > 6 && path[5] == L':') path.erase(0, 4);
    return path;
}

// Splices a link's target in front of the components still to walk. Relative
// targets continue from the link's directory (the walk's current one);
// absolute ones must name something inside `starts` (the folder the walk
// began in, as spelled by the caller and as resolved) and restart from it.
[[nodiscard]] std::expected<void, ConfinedError> splice_link(const StoredLink& link, const std::vector<fs::path>& starts,
                                                             std::vector<Handle>& dirs,
                                                             std::deque<fs::path>& todo) {
    const confined::LinkTarget target = confined::classify_link_target(link.substitute, link.relative);
    if (target.kind == confined::LinkTarget::Kind::refused) {
        return fail(Kind::escapes, "the path escapes the project root (a link on it points at " + target.why +
                                       ", which is never opened)");
    }
    fs::path rest(target.path);
    if (target.kind == confined::LinkTarget::Kind::absolute) {
        fs::path rel;
        for (const fs::path& start : starts) {
            rel = relative_inside(start, rest);
            if (!rel.empty()) break;
        }
        if (rel.empty()) {
            return fail(Kind::escapes, "the path escapes the project root (a symbolic link on it points outside)");
        }
        dirs.clear();
        rest = rel;
    }
    std::vector<fs::path> parts;
    for (const fs::path& part : rest) {
        if (part.empty() || part == ".") continue;
        if (part != ".." && confined::reserved_on_windows(part)) {
            return fail(Kind::invalid, "a link on the path names '" + path_to_utf8(part) +
                                           "', which is not a usable file name on Windows");
        }
        parts.push_back(part);
    }
    todo.insert(todo.begin(), parts.begin(), parts.end());
    return {};
}

} // namespace

std::expected<ConfinedFile, ConfinedError> open_confined(const ConfinedRoot& at, std::string_view relative) {
    auto parts = confined::split_relative(relative);
    if (!parts) return std::unexpected(parts.error());

    Handle root(open_dir(at.root, 0));
    if (!root.valid()) {
        const DWORD err = GetLastError();
        return fail(kind_of(err), "cannot open the project root: " + win_error(err));
    }
    // The boundary: the base, reached component by component relative to
    // each parent handle with no link followed (a reparse point that is a
    // link is refused), and pinned while the file is opened.
    std::optional<Pinned> base_pin;
    fs::path              start_path = at.root;
    if (!at.base.empty()) {
        auto pinned = pin_parents(at.root, at.base, /*create=*/false, /*leaf_is_dir=*/true);
        if (!pinned) {
            ConfinedError err = pinned.error();
            err.base = true;
            return std::unexpected(std::move(err));
        }
        base_pin.emplace(std::move(*pinned));
        start_path /= path_from_utf8(at.base);
    }
    const HANDLE start = base_pin ? base_pin->dir() : root.get();
    std::vector<fs::path> starts{start_path};
    if (const std::wstring resolved = dos_form(final_path(start)); !resolved.empty()) starts.emplace_back(resolved);

    std::deque<fs::path> todo(parts->begin(), parts->end());
    std::vector<Handle>  dirs; // below `start`
    int                  hops = 0;
    std::size_t          steps = 0;
    const auto           parent = [&] { return dirs.empty() ? start : dirs.back().get(); };
    const auto           too_many = [&] { return ++hops > confined::max_link_hops; };
    while (!todo.empty()) {
        fs::path name_path = std::move(todo.front());
        todo.pop_front();
        if (name_path == "..") {
            if (dirs.empty()) return fail(Kind::escapes, "the path escapes the project root");
            dirs.pop_back();
            continue;
        }
        const std::wstring name = name_path.native();
        const bool         leaf = todo.empty();
        confined::step(steps++);

        // Look at the entry itself first: a link is followed in user space,
        // a directory and a file are opened for what they are.
        Handle probe(INVALID_HANDLE_VALUE);
        if (const NTSTATUS st = open_at(parent(), name, FILE_READ_ATTRIBUTES | SYNCHRONIZE, k_share_all, FILE_OPEN, 0, probe);
            !nt_ok(st)) {
            if (st == k_name_not_found || st == k_path_not_found) {
                return fail(Kind::not_found, leaf ? "no such file" : "no such file or directory");
            }
            return fail(Kind::io, "cannot inspect the path: " + nt_error(st));
        }
        const auto info = reparse_info(probe.get());
        if (!info) return fail(Kind::io, "cannot inspect the path: " + win_error(GetLastError()));
        if (info->name_surrogate()) {
            if (too_many()) return fail(Kind::io, "too many levels of symbolic links");
            auto stored = read_link(probe.get(), info->tag);
            if (!stored) return std::unexpected(stored.error());
            if (auto ok = splice_link(*stored, starts, dirs, todo); !ok) return std::unexpected(ok.error());
            continue;
        }
        probe = Handle(INVALID_HANDLE_VALUE);
        if (leaf && info->directory()) return fail(Kind::not_regular, "not a regular file");
        if (!leaf && !info->directory()) return fail(Kind::not_found, "a file is in the way of a directory");

        // Opened for real. A non-link reparse point (OneDrive placeholder,
        // dedup, WOF) is served by its handler; the open must stay in place.
        const ACCESS_MASK access = leaf ? FILE_GENERIC_READ : k_dir_access;
        const ULONG       share = leaf ? k_share_all : k_share_no_delete;
        const ULONG       options = leaf ? FILE_NON_DIRECTORY_FILE : FILE_DIRECTORY_FILE;
        Handle            next(INVALID_HANDLE_VALUE);
        const NTSTATUS    st = info->reparse() ? open_through_tag(parent(), name, access, share, options, next)
                                               : open_at(parent(), name, access, share, FILE_OPEN, options, next);
        if (st == k_not_a_directory || st == k_is_a_directory) {
            // Became another kind of entry (a link, a file, a folder) since
            // the look: look again.
            if (too_many()) return fail(Kind::io, "the path kept changing while it was opened");
            todo.push_front(std::move(name_path));
            continue;
        }
        if (st == k_name_not_found || st == k_path_not_found) {
            return fail(Kind::not_found, leaf ? "no such file" : "no such file or directory");
        }
        if (!nt_ok(st)) return fail(Kind::io, "cannot open: " + nt_error(st));
        if (!info->reparse()) {
            const auto again = reparse_info(next.get());
            if (!again) return fail(Kind::io, "cannot inspect the path: " + win_error(GetLastError()));
            if (again->reparse()) { // turned into a link since the look
                if (too_many()) return fail(Kind::io, "the path kept changing while it was opened");
                todo.push_front(std::move(name_path));
                continue;
            }
        }
        if (!leaf) {
            dirs.push_back(std::move(next));
            continue;
        }
        if (GetFileType(next.get()) != FILE_TYPE_DISK) return fail(Kind::not_regular, "not a regular file");
        LARGE_INTEGER size{};
        if (GetFileSizeEx(next.get(), &size) == 0 || size.QuadPart < 0) {
            return fail(Kind::io, "cannot read its size: " + win_error(GetLastError()));
        }
        ConfinedFile out;
        out.handle_ = reinterpret_cast<std::intptr_t>(next.release());
        out.size_ = static_cast<std::uint64_t>(size.QuadPart);
        return out;
    }
    return fail(Kind::invalid, "expected a file path, not the project root");
}

} // namespace engine::core

#endif // _WIN32
