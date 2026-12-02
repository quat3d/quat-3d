// Platform-independent part of core/confined_file.hpp: path validation and the
// test hook. The walks are in confined_file_posix.cpp / confined_file_win32.cpp.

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
