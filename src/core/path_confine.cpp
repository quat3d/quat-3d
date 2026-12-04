#include "engine/core/path_confine.hpp"

#include <string>
#include <system_error>
#include <utility>

#include "engine/core/utf8_path.hpp"

namespace engine::core {

namespace fs = std::filesystem;

std::expected<fs::path, Error> confine_to_root(const fs::path& root, std::string_view relative) {
    const auto fail = [](std::string what) { return std::unexpected(Error{std::move(what)}); };
    if (relative.empty()) return fail("expected a path relative to the project root");
    if (relative.find('\0') != std::string_view::npos) return fail("path contains a NUL byte");
    const fs::path p = path_from_utf8(relative); // file / request JSON is UTF-8
    if (p.is_absolute() || p.has_root_name() || p.has_root_directory()) {
        return fail("absolute paths are not allowed; give a path relative to the project root");
    }
    const fs::path norm = p.lexically_normal();
    if (norm.empty() || norm == ".") return fail("expected a file path, not the project root");
    if (*norm.begin() == "..") return fail("the path escapes the project root");

    // Symlinks inside the project could still point outside: compare the
    // resolved forms of the existing prefixes too.
    std::error_code ec;
    const fs::path canon_root = fs::weakly_canonical(root, ec);
    if (ec) return fail("cannot resolve the project root: " + ec.message());
    const fs::path canon = fs::weakly_canonical(root / norm, ec);
    if (ec) return fail("cannot resolve the path: " + ec.message());
    const fs::path rel = canon.lexically_relative(canon_root);
    if (rel.empty() || *rel.begin() == "..") return fail("the path escapes the project root");
    return root / norm;
}

std::expected<FoundFile, FindFileError> find_file_in_roots(const fs::path& project,
                                                            const fs::path& fallback,
                                                            std::string_view relative) {
    const auto invalid = [](std::string what) {
        return std::unexpected(FindFileError{FindFileError::Kind::invalid_path, Error{std::move(what)}});
    };
    if (project.empty()) return invalid("there is no project root to look in");
    if (relative.find(':') != std::string_view::npos) {
        return invalid("the path contains ':' (not a portable file name)");
    }
    auto own = confine_to_root(project, relative);
    if (!own) return std::unexpected(FindFileError{FindFileError::Kind::invalid_path, own.error()});
    std::error_code ec;
    if (fs::is_regular_file(*own, ec)) return FoundFile{project, std::move(*own)};
    if (!fallback.empty()) {
        if (auto builtin = confine_to_root(fallback, relative);
            builtin && fs::is_regular_file(*builtin, ec)) {
            return FoundFile{fallback, std::move(*builtin)};
        }
    }
    return std::unexpected(
        FindFileError{FindFileError::Kind::not_found, Error{"no such file in the project"}});
}

std::expected<ProjectPath, Error> resolve_project_path(const fs::path& root,
                                                       std::string_view written) {
    const auto fail = [](std::string what) { return std::unexpected(Error{std::move(what)}); };
    if (written.empty()) return fail("expected a path relative to the project root");
    if (written.find('\0') != std::string_view::npos) return fail("path contains a NUL byte");
    ProjectPath out;
    std::string relative(written);
    if (const fs::path p = path_from_utf8(written);
        p.is_absolute() || p.has_root_name() || p.has_root_directory()) {
        out.was_absolute = true;
        fs::path rel = relative_inside(root, p);
        if (rel.empty()) {
            // Resolved forms: a symlinked root, or another spelling of it.
            std::error_code ec;
            const fs::path canon_root = fs::weakly_canonical(root, ec);
            const fs::path canon = ec ? fs::path() : fs::weakly_canonical(p, ec);
            if (!ec) rel = relative_inside(canon_root, canon);
        }
        if (rel.empty()) {
            return fail("an absolute path outside the project root; copy the file into the "
                        "project and reference it by a project-relative path");
        }
        relative = path_to_generic_utf8(rel);
    }
    auto confined = confine_to_root(root, relative);
    if (!confined) return std::unexpected(confined.error());
    out.absolute = std::move(*confined);
    out.relative = path_from_utf8(relative).lexically_normal();
    return out;
}

fs::path root_if_inside(const fs::path& root, const fs::path& file) {
    if (root.empty()) return {};
    std::error_code ec;
    const fs::path abs = fs::absolute(file, ec);
    if (ec) return {};
    return resolve_project_path(root, path_to_utf8(abs)) ? root : fs::path();
}

fs::path relative_inside(const fs::path& root, const fs::path& path) {
    std::error_code ec;
    const fs::path abs_root = fs::absolute(root, ec).lexically_normal();
    if (ec) return {};
    const fs::path abs_path = fs::absolute(path, ec).lexically_normal();
    if (ec) return {};
    fs::path rel = abs_path.lexically_relative(abs_root);
    if (rel.empty() || rel == "." || *rel.begin() == "..") return {};
    return rel;
}

} // namespace engine::core
