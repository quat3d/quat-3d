// Platform-independent part of core/confined_file.hpp: path validation and the
// test hook. The walks are in confined_file_posix.cpp / confined_file_win32.cpp.

#include <span>
#include <string>
#include <utility>

#include "confined_file_internal.hpp"
#include "engine/core/utf8_path.hpp"

namespace engine::core {

namespace {
detail::ConfineStepHook g_hook = nullptr;
void*                   g_hook_user = nullptr;
} // namespace

void detail::set_confine_step_hook(ConfineStepHook hook, void* user) {
    g_hook = hook;
    g_hook_user = user;
}

ConfinedFile::ConfinedFile(ConfinedFile&& other) noexcept
    : handle_(std::exchange(other.handle_, k_closed)), size_(other.size_), pos_(other.pos_) {}

ConfinedFile& ConfinedFile::operator=(ConfinedFile&& other) noexcept {
    if (this != &other) {
        close();
        handle_ = std::exchange(other.handle_, k_closed);
        size_ = other.size_;
        pos_ = other.pos_;
    }
    return *this;
}

ConfinedFile::~ConfinedFile() { close(); }

std::expected<std::vector<std::byte>, ConfinedError>
read_confined(const std::filesystem::path& root, std::string_view relative, std::uint64_t max_bytes) {
    auto file = open_confined(root, relative);
    if (!file) return std::unexpected(file.error());
    if (file->size() > max_bytes) {
        return confined::fail(ConfinedError::Kind::too_large,
                              std::to_string(file->size()) + " bytes, over the " +
                                  std::to_string(max_bytes) + "-byte limit");
    }
    std::vector<std::byte> bytes(static_cast<std::size_t>(file->size()));
    std::size_t            off = 0;
    while (off < bytes.size()) {
        auto n = file->read(std::span<std::byte>(bytes).subspan(off));
        if (!n) return std::unexpected(n.error());
        if (*n == 0) break; // shrank meanwhile
        off += *n;
    }
    bytes.resize(off);
    return bytes;
}

namespace confined {

void step(std::size_t index) {
    if (g_hook != nullptr) g_hook(g_hook_user, index);
}

std::expected<std::vector<std::filesystem::path>, ConfinedError>
split_relative(std::string_view relative) {
    using Kind = ConfinedError::Kind;
    if (relative.empty()) return fail(Kind::invalid, "expected a path relative to the project root");
    if (relative.find('\0') != std::string_view::npos) {
        return fail(Kind::invalid, "path contains a NUL byte");
    }
    const std::filesystem::path p = path_from_utf8(relative);
    if (p.is_absolute() || p.has_root_name() || p.has_root_directory()) {
        return fail(Kind::invalid,
                    "absolute paths are not allowed; give a path relative to the project root");
    }
    const std::filesystem::path norm = p.lexically_normal();
    if (norm.empty() || norm == ".") {
        return fail(Kind::invalid, "expected a file path, not the project root");
    }
    std::vector<std::filesystem::path> parts;
    for (const std::filesystem::path& part : norm) {
        if (part.empty() || part == ".") continue;
        if (part == ".." && parts.empty()) {
            return fail(Kind::escapes, "the path escapes the project root");
        }
        parts.push_back(part);
    }
    if (parts.empty()) return fail(Kind::invalid, "expected a file path, not the project root");
    return parts;
}

} // namespace confined

} // namespace engine::core
