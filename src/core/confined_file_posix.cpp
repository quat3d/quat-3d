// POSIX walk of core/confined_file.hpp: every component is opened with
// openat(O_NOFOLLOW) relative to the directory before it, and symlinks are
// followed inside the walk (see the header for the rule and references).

#if !defined(_WIN32)

#include <atomic>
#include <cerrno>
#include <cstring>
#include <deque>
#include <limits>
#include <string>
#include <utility>

#include <fcntl.h>
#include <stdio.h> // renameat2 (glibc) / renameatx_np (Apple)
#include <sys/stat.h>
#include <unistd.h>

#include "confined_file_internal.hpp"
#include "engine/core/path_confine.hpp"
#include "engine/core/utf8_path.hpp"

namespace engine::core {

namespace {

namespace fs = std::filesystem;
using Kind = ConfinedError::Kind;
using confined::fail;

class Fd {
public:
    Fd() = default;
    explicit Fd(int fd) : fd_(fd) {}
    Fd(Fd&& other) noexcept : fd_(std::exchange(other.fd_, -1)) {}
    Fd& operator=(Fd&& other) noexcept {
        if (this != &other) {
            reset();
            fd_ = std::exchange(other.fd_, -1);
        }
        return *this;
    }
    Fd(const Fd&) = delete;
    Fd& operator=(const Fd&) = delete;
    ~Fd() { reset(); }

    [[nodiscard]] int get() const { return fd_; }
    [[nodiscard]] int release() { return std::exchange(fd_, -1); }
    [[nodiscard]] bool valid() const { return fd_ >= 0; }
    // close(2)'s result (writes report late errors there).
    [[nodiscard]] bool close() {
        const int fd = std::exchange(fd_, -1);
        return fd < 0 || ::close(fd) == 0;
    }

private:
    void reset() { (void)close(); }
    int fd_ = -1;
};

[[nodiscard]] std::string errno_text(int err) { return std::strerror(err); }

[[nodiscard]] Kind kind_of(int err) {
    return err == ENOENT || err == ENOTDIR ? Kind::not_found : Kind::io;
}

// O_NOFOLLOW on a symlink: ELOOP (Linux, macOS), EMLINK (FreeBSD).
[[nodiscard]] bool is_link_refusal(int err) { return err == ELOOP || err == EMLINK; }

// Whether a failed O_DIRECTORY | O_NOFOLLOW open of `name` in `dir` (error
// `err`) met a symlink. Linux checks O_DIRECTORY before O_NOFOLLOW and
// returns ENOTDIR for a symlink, so ENOTDIR is ambiguous: look at the name
// again (#434). A folder swapped for a link must read as a link (followed
// inside the root, an escape otherwise), never as "not found".
[[nodiscard]] bool met_a_link(int dir, const fs::path& name, int err) {
    if (is_link_refusal(err)) return true;
    if (err != ENOTDIR) return false;
    struct stat st{};
    return ::fstatat(dir, name.c_str(), &st, AT_SYMLINK_NOFOLLOW) == 0 && S_ISLNK(st.st_mode);
}

[[nodiscard]] bool sync_fd(int fd) {
#if defined(__APPLE__)
    if (::fcntl(fd, F_FULLFSYNC) == 0) return true;
#endif
    while (::fsync(fd) != 0) {
        if (errno != EINTR) return false;
    }
    return true;
}

// `error`, marked as a failure in reaching the base.
[[nodiscard]] std::unexpected<ConfinedError> in_base(ConfinedError error) {
    error.base = true;
    return std::unexpected(std::move(error));
}

// Where a walk ended: the directory holding the target (open) and the
// target's name in it. The target was not a symlink when the walk looked (it
// may not exist).
struct Resolved {
    Fd              root;
    std::vector<Fd> dirs; // below the root; the last one holds the leaf
    fs::path        leaf;

    [[nodiscard]] int dir() const { return dirs.empty() ? root.get() : dirs.back().get(); }
};

// Splices a symlink's target in front of the components still to walk.
// Relative targets continue from the link's directory; absolute ones must
// name something inside the root and restart from it.
[[nodiscard]] std::expected<void, ConfinedError>
follow_link(const fs::path& root, const fs::path& target, Resolved& at, std::deque<fs::path>& todo) {
    fs::path rest = target;
    if (target.is_absolute()) {
        fs::path rel = relative_inside(root, target);
        if (rel.empty()) {
            std::error_code ec;
            const fs::path canon_root = fs::weakly_canonical(root, ec);
            if (!ec) rel = relative_inside(canon_root, target);
        }
        if (rel.empty()) {
            return fail(Kind::escapes, "the path escapes the project root (a symbolic link on it points outside)");
        }
        at.dirs.clear();
        rest = rel;
    }
    std::vector<fs::path> parts;
    for (const fs::path& part : rest) {
        if (!part.empty() && part != ".") parts.push_back(part);
    }
    todo.insert(todo.begin(), parts.begin(), parts.end());
    return {};
}

[[nodiscard]] std::expected<fs::path, ConfinedError> read_link(int dir, const fs::path& name) {
    std::string buf(256, '\0');
    for (;;) {
        const ssize_t n = ::readlinkat(dir, name.c_str(), buf.data(), buf.size());
        if (n < 0) return fail(kind_of(errno), "cannot read a symbolic link: " + errno_text(errno));
        if (static_cast<std::size_t>(n) < buf.size()) {
            buf.resize(static_cast<std::size_t>(n));
            return fs::path(buf);
        }
        if (buf.size() >= 65536) return fail(Kind::io, "a symbolic link target is too long");
        buf.resize(buf.size() * 2);
    }
}

// Walks `relative` from the root. With `create_dirs`, missing directories
// before the leaf are created (mkdirat, inside the walk). With
// `follow_leaf`, a symlink at the leaf is followed (reads); without it the
// walk stops at the link itself (writes and removals replace or delete it).
[[nodiscard]] std::expected<Resolved, ConfinedError>
walk_from(Fd start, const fs::path& root, std::string_view relative, bool create_dirs,
          bool follow_leaf, bool allow_links = true) {
    auto parts = confined::split_relative(relative);
    if (!parts) return std::unexpected(parts.error());

    Resolved at;
    at.root = std::move(start);
    std::deque<fs::path> todo(parts->begin(), parts->end());
    int         hops = 0;
    std::size_t steps = 0;
    while (!todo.empty()) {
        fs::path name = std::move(todo.front());
        todo.pop_front();
        if (name == "..") {
            if (at.dirs.empty()) return fail(Kind::escapes, "the path escapes the project root");
            at.dirs.pop_back();
            continue;
        }
        confined::step(steps++);
        struct stat st{};
        if (::fstatat(at.dir(), name.c_str(), &st, AT_SYMLINK_NOFOLLOW) != 0) {
            const int err = errno;
            if (err != ENOENT) return fail(kind_of(err), "cannot inspect the path: " + errno_text(err));
            if (todo.empty()) {
                at.leaf = std::move(name); // a missing leaf: writes create it
                return at;
            }
            if (!create_dirs) return fail(Kind::not_found, "no such file or directory");
            if (::mkdirat(at.dir(), name.c_str(), 0755) != 0 && errno != EEXIST) {
                return fail(Kind::io, "cannot create a directory: " + errno_text(errno));
            }
            todo.push_front(std::move(name)); // open what is there now
            continue;
        }
        if (S_ISLNK(st.st_mode) && !allow_links) {
            return fail(Kind::escapes, "the path escapes its boundary (a folder on the way to it is a "
                                       "symbolic link)");
        }
        if (S_ISLNK(st.st_mode) && !(todo.empty() && !follow_leaf)) {
            if (++hops > confined::max_link_hops) {
                return fail(Kind::io, "too many levels of symbolic links");
            }
            auto target = read_link(at.dir(), name);
            if (!target) return std::unexpected(target.error());
            if (auto ok = follow_link(root, *target, at, todo); !ok) {
                return std::unexpected(ok.error());
            }
            continue;
        }
        if (todo.empty()) {
            at.leaf = std::move(name);
            return at;
        }
        confined::step(detail::k_step_before_dir_open);
        Fd next(::openat(at.dir(), name.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
        if (!next.valid()) {
            const int err = errno;
            if (met_a_link(at.dir(), name, err)) {
                if (++hops > confined::max_link_hops) {
                    return fail(Kind::io, "too many levels of symbolic links");
                }
                todo.push_front(std::move(name)); // became a link since fstatat: look again
                continue;
            }
            return fail(kind_of(err), "cannot open a directory on the path: " + errno_text(err));
        }
        at.dirs.push_back(std::move(next));
    }
    return fail(Kind::invalid, "expected a file path, not the project root");
}

// Walks `relative` within `at`: the root is opened by path (trusted), the
// base is reached by a confined walk from it, and `relative` is confined to
// the base's directory descriptor.
[[nodiscard]] std::expected<Resolved, ConfinedError>
walk(const ConfinedRoot& at, std::string_view relative, bool create_dirs, bool follow_leaf) {
    Fd root(::open(at.root.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC));
    if (!root.valid()) {
        return fail(kind_of(errno), "cannot open the project root: " + errno_text(errno));
    }
    if (at.base.empty()) return walk_from(std::move(root), at.root, relative, create_dirs, follow_leaf);
    for (int attempt = 0; attempt < confined::max_attempts; ++attempt) {
        Fd again(::dup(root.get()));
        if (!again.valid()) return fail(Kind::io, "cannot duplicate a descriptor: " + errno_text(errno));
        // The base is engine-chosen: reached without following any link, so
        // swapping it (or a folder above it) for a link cannot move the
        // boundary, not even to elsewhere inside the root.
        // Writes create a missing base (and folders above it) inside the walk.
        auto base = walk_from(std::move(again), at.root, at.base, create_dirs,
                              /*follow_leaf=*/false, /*allow_links=*/false);
        if (!base) return in_base(base.error());
        if (create_dirs && ::mkdirat(base->dir(), base->leaf.c_str(), 0755) != 0 && errno != EEXIST) {
            return in_base(ConfinedError{Kind::io, "cannot create '" + at.base + "': " + errno_text(errno)});
        }
        confined::step(detail::k_step_before_dir_open);
        Fd dir(::openat(base->dir(), base->leaf.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
        if (!dir.valid()) {
            const int err = errno;
            // Became a link since the walk: walk again, which refuses it.
            if (met_a_link(base->dir(), base->leaf, err)) continue;
            return in_base(ConfinedError{kind_of(err), "cannot open '" + at.base + "': " + errno_text(err)});
        }
        return walk_from(std::move(dir), at.root / core::path_from_utf8(at.base), relative, create_dirs,
                         follow_leaf);
    }
    return fail(Kind::io, "the path kept changing while it was opened");
}

[[nodiscard]] fs::path temp_name(const fs::path& leaf) {
    static std::atomic<std::uint64_t> counter{0};
    fs::path tmp = leaf;
    tmp += ".tmp-" + std::to_string(static_cast<std::uint64_t>(::getpid())) + "-" +
           std::to_string(counter.fetch_add(1));
    return tmp;
}

} // namespace

std::expected<ConfinedFile, ConfinedError> open_confined(const ConfinedRoot& root,
                                                       std::string_view relative) {
    for (int attempt = 0; attempt < confined::max_attempts; ++attempt) {
        auto at = walk(root, relative, /*create_dirs=*/false, /*follow_leaf=*/true);
        if (!at) return std::unexpected(at.error());
        // O_NONBLOCK: opening a FIFO must not wait for a writer.
        Fd file(::openat(at->dir(), at->leaf.c_str(),
                         O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC));
        if (!file.valid()) {
            const int err = errno;
            if (is_link_refusal(err)) continue; // became a link since the walk: resolve again
            if (err == ENOENT) return fail(Kind::not_found, "no such file");
            return fail(Kind::io, "cannot open: " + errno_text(err));
        }
        struct stat st{};
        if (::fstat(file.get(), &st) != 0) return fail(Kind::io, "cannot stat: " + errno_text(errno));
        if (!S_ISREG(st.st_mode)) return fail(Kind::not_regular, "not a regular file");
        ConfinedFile out;
        out.handle_ = file.release();
        out.size_ = static_cast<std::uint64_t>(st.st_size);
        return out;
    }
    return fail(Kind::io, "the path kept changing while it was opened");
}

std::expected<std::size_t, ConfinedError> ConfinedFile::read(std::span<std::byte> out) {
    if (!is_open()) return fail(Kind::io, "the file is closed");
    if (out.empty() || pos_ > static_cast<std::uint64_t>(std::numeric_limits<off_t>::max())) {
        return std::size_t{0};
    }
    for (;;) {
        const ssize_t n = ::pread(static_cast<int>(handle_), out.data(), out.size(),
                                  static_cast<off_t>(pos_));
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) return fail(Kind::io, "cannot read: " + errno_text(errno));
        pos_ += static_cast<std::uint64_t>(n);
        return static_cast<std::size_t>(n);
    }
}

void ConfinedFile::close() {
    if (handle_ != k_closed) (void)::close(static_cast<int>(std::exchange(handle_, k_closed)));
}

std::expected<void, ConfinedError> write_confined(const ConfinedRoot& root, std::string_view relative,
                                                  std::span<const std::byte> bytes) {
    auto at = walk(root, relative, /*create_dirs=*/true, /*follow_leaf=*/false);
    if (!at) return std::unexpected(at.error());
    confined::step(detail::k_step_after_walk);
    struct stat st{};
    if (::fstatat(at->dir(), at->leaf.c_str(), &st, AT_SYMLINK_NOFOLLOW) == 0 &&
        S_ISDIR(st.st_mode)) {
        return fail(Kind::not_regular, "a directory is in the way");
    }
    // The temporary file and the rename are relative to the walked directory
    // descriptor: whatever happens to the path meanwhile, they stay in it.
    const fs::path tmp = temp_name(at->leaf);
    Fd file(::openat(at->dir(), tmp.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC,
                     0644));
    if (!file.valid()) return fail(Kind::io, "cannot create a temporary file: " + errno_text(errno));
    int         err = 0;
    std::size_t off = 0;
    while (err == 0 && off < bytes.size()) {
        const ssize_t n = ::write(file.get(), bytes.data() + off, bytes.size() - off);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) {
            err = n < 0 ? errno : EIO;
        } else {
            off += static_cast<std::size_t>(n);
        }
    }
    if (err == 0 && !sync_fd(file.get())) err = errno;
    if (!file.close() && err == 0) err = errno;
    if (err == 0 && ::renameat(at->dir(), tmp.c_str(), at->dir(), at->leaf.c_str()) != 0) {
        err = errno;
    }
    if (err != 0) {
        (void)::unlinkat(at->dir(), tmp.c_str(), 0);
        return fail(Kind::io, "cannot write: " + errno_text(err));
    }
    (void)sync_fd(at->dir()); // the rename itself; the data is complete either way
    return {};
}

std::expected<void, ConfinedError> remove_confined(const ConfinedRoot& root, std::string_view relative) {
    auto at = walk(root, relative, /*create_dirs=*/false, /*follow_leaf=*/false);
    if (!at) return std::unexpected(at.error());
    confined::step(detail::k_step_after_walk);
    struct stat st{};
    if (::fstatat(at->dir(), at->leaf.c_str(), &st, AT_SYMLINK_NOFOLLOW) != 0) {
        return fail(kind_of(errno), errno == ENOENT ? "no such file" : "cannot inspect: " + errno_text(errno));
    }
    if (S_ISDIR(st.st_mode)) return fail(Kind::not_regular, "a directory, not a file");
    // Relative to the walked directory: a link swapped in above it changes nothing.
    if (::unlinkat(at->dir(), at->leaf.c_str(), 0) != 0) {
        return fail(kind_of(errno), "cannot delete: " + errno_text(errno));
    }
    return {};
}

std::expected<void, ConfinedError> rename_confined(const ConfinedRoot& root, std::string_view from,
                                                   std::string_view to, bool replace) {
    // Everything about the source is checked before the target walk may create
    // folders, so a refused rename leaves nothing behind.
    auto src = walk(root, from, /*create_dirs=*/false, /*follow_leaf=*/false);
    if (!src) return std::unexpected(src.error());
    struct stat st{};
    if (::fstatat(src->dir(), src->leaf.c_str(), &st, AT_SYMLINK_NOFOLLOW) != 0) {
        return fail(kind_of(errno), errno == ENOENT ? "no such file" : "cannot inspect: " + errno_text(errno));
    }
    if (S_ISDIR(st.st_mode)) return fail(Kind::not_regular, "a directory, not a file");
    auto dst = walk(root, to, /*create_dirs=*/true, /*follow_leaf=*/false);
    if (!dst) return std::unexpected(dst.error());
    confined::step(detail::k_step_after_walk);
    const bool target_exists = ::fstatat(dst->dir(), dst->leaf.c_str(), &st, AT_SYMLINK_NOFOLLOW) == 0;
    if (target_exists && S_ISDIR(st.st_mode)) return fail(Kind::not_regular, "a directory is in the way");
    if (target_exists && !replace) return fail(Kind::io, "the target already exists");
    int rc = 0;
    if (replace) {
        rc = ::renameat(src->dir(), src->leaf.c_str(), dst->dir(), dst->leaf.c_str());
    } else {
#if defined(__linux__) && defined(RENAME_NOREPLACE)
        rc = ::renameat2(src->dir(), src->leaf.c_str(), dst->dir(), dst->leaf.c_str(), RENAME_NOREPLACE);
        if (rc != 0 && (errno == EINVAL || errno == ENOSYS)) { // a file system without the flag
            rc = ::renameat(src->dir(), src->leaf.c_str(), dst->dir(), dst->leaf.c_str());
        }
#elif defined(__APPLE__) && defined(RENAME_EXCL)
        rc = ::renameatx_np(src->dir(), src->leaf.c_str(), dst->dir(), dst->leaf.c_str(), RENAME_EXCL);
#else
        rc = ::renameat(src->dir(), src->leaf.c_str(), dst->dir(), dst->leaf.c_str());
#endif
    }
    if (rc != 0) {
        const int err = errno;
        if (err == EEXIST || err == ENOTEMPTY) return fail(Kind::io, "the target already exists");
        return fail(kind_of(err), "cannot rename: " + errno_text(err));
    }
    (void)sync_fd(dst->dir());
    if (src->dir() != dst->dir()) (void)sync_fd(src->dir());
    return {};
}

} // namespace engine::core

#endif // !_WIN32
