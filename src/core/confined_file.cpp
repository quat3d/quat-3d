// Platform-independent part of core/confined_file.hpp: path validation and the
// test hook. The walks are in confined_file_posix.cpp / confined_file_win32.cpp.

#include <cstddef>
#include <cwctype>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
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
read_confined(const ConfinedRoot& at, std::string_view relative, std::uint64_t max_bytes) {
    auto file = open_confined(at, relative);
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

#if defined(_WIN32)
// `:` names an alternate data stream (scene.json:x), DOS device names open a
// device in any folder and with any extension (NUL, COM1.json, CONIN$), and
// Win32 strips a trailing dot or space, so `data.` would name `data`.
[[nodiscard]] bool reserved_on_windows(const std::filesystem::path& part) {
    const std::wstring name = part.native();
    if (name.find(L':') != std::wstring::npos) return true;
    if (!name.empty() && (name.back() == L'.' || name.back() == L' ')) return true;
    std::wstring stem = name.substr(0, name.find(L'.'));
    while (!stem.empty() && stem.back() == L' ') stem.pop_back();
    for (wchar_t& c : stem) c = static_cast<wchar_t>(std::towupper(c));
    static constexpr std::wstring_view k_devices[] = {L"CON", L"PRN", L"AUX", L"NUL", L"CONIN$", L"CONOUT$"};
    for (const std::wstring_view d : k_devices) {
        if (stem == d) return true;
    }
    // COM0-9 / LPT0-9, also with the superscript digits Windows accepts.
    if (stem.size() == 4 && (stem.starts_with(L"COM") || stem.starts_with(L"LPT"))) {
        const wchar_t d = stem[3];
        return (d >= L'0' && d <= L'9') || d == L'\u00B9' || d == L'\u00B2' || d == L'\u00B3';
    }
    return false;
}
#endif


namespace {
[[nodiscard]] bool starts_with_nocase(std::wstring_view s, std::wstring_view prefix) {
    if (s.size() < prefix.size()) return false;
    for (std::size_t i = 0; i < prefix.size(); ++i) {
        if (std::towupper(s[i]) != std::towupper(prefix[i])) return false;
    }
    return true;
}
[[nodiscard]] LinkTarget refuse(std::string why) {
    LinkTarget t;
    t.why = std::move(why);
    return t;
}
} // namespace

LinkTarget classify_link_target(std::wstring_view s, bool relative_flag) {
    if (s.empty()) return refuse("an empty target");
    const auto is_sep = [](wchar_t c) { return c == L'\\' || c == L'/'; };
    const auto is_drive = [&](std::wstring_view v) {
        return v.size() >= 2 && v[1] == L':' && ((v[0] >= L'a' && v[0] <= L'z') || (v[0] >= L'A' && v[0] <= L'Z'));
    };
    if (relative_flag) {
        if (is_sep(s.front()) || (s.size() >= 2 && s[1] == L':')) {
            return refuse("a path relative to a drive or the volume root");
        }
        return LinkTarget{LinkTarget::Kind::relative, std::wstring(s), {}};
    }
    // The NT form (\??\C:\x, \??\UNC\host\share) or its Win32 spelling.
    if (starts_with_nocase(s, L"\\??\\") || starts_with_nocase(s, L"\\\\?\\")) {
        s.remove_prefix(4);
    } else if (starts_with_nocase(s, L"\\\\.\\")) {
        return refuse("a device");
    } else if (s.size() >= 2 && is_sep(s[0]) && is_sep(s[1])) {
        return refuse("a network share");
    } else if (is_sep(s[0])) {
        return refuse("a device");
    }
    if (starts_with_nocase(s, L"UNC\\")) return refuse("a network share");
    if (is_drive(s) && (s.size() == 2 || is_sep(s[2]))) {
        return LinkTarget{LinkTarget::Kind::absolute, std::wstring(s), {}};
    }
    if (is_drive(s)) return refuse("a path relative to a drive");
    return refuse("a device, volume or pipe");
}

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
#if defined(_WIN32)
        if (part != ".." && reserved_on_windows(part)) {
            return fail(Kind::invalid, "'" + path_to_utf8(part) +
                                           "' is not a usable file name on Windows (a device name, a "
                                           "`:` stream, or a trailing dot or space)");
        }
#endif
        parts.push_back(part);
    }
    if (parts.empty()) return fail(Kind::invalid, "expected a file path, not the project root");
    return parts;
}

} // namespace confined

} // namespace engine::core
