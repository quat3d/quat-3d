// Q1 and Q2 of docs/design/asset-db.md §12 live here; see meta_layout.hpp.

#include "engine/asset_db/meta_layout.hpp"

#include <cstddef>
#include <vector>

namespace engine::asset_db {

namespace {
constexpr std::string_view k_meta_suffix = ".meta";
}

// ---- Q1: where a meta lives --------------------------------------------------

std::string meta_path_for(std::string_view asset_path) {
    return std::string(asset_path) + std::string(k_meta_suffix);
}

bool is_meta_path(std::string_view path) {
    return path.size() > k_meta_suffix.size() && path.ends_with(k_meta_suffix) &&
           path[path.size() - k_meta_suffix.size() - 1] != '/';
}

std::string asset_path_of_meta(std::string_view meta_path) {
    if (!is_meta_path(meta_path)) return {};
    return std::string(meta_path.substr(0, meta_path.size() - k_meta_suffix.size()));
}

// ---- Q2: which folders are assets ---------------------------------------------

bool is_asset_folder(std::string_view folder_path, const FileExists& has_meta) {
    return has_meta(meta_path_for(folder_path));
}

// ---- Paths ----------------------------------------------------------------------

bool is_hidden_path(std::string_view path) {
    std::size_t start = 0;
    while (start < path.size()) {
        std::size_t end = path.find('/', start);
        if (end == std::string_view::npos) end = path.size();
        if (end > start && path[start] == '.') return true;
        start = end + 1;
    }
    return false;
}

std::expected<std::string, std::string> normalize_asset_path(std::string_view path) {
    if (path.empty()) return std::unexpected("the path is empty");
    std::string text(path);
    for (char& c : text) {
        if (c == '\\') c = '/';
        if (c == '\0') return std::unexpected("the path contains a NUL");
        if (c == ':') return std::unexpected("the path contains ':' (a drive or stream)");
    }
    if (text.front() == '/') return std::unexpected("the path is absolute; use a project-relative path");
    std::vector<std::string_view> parts;
    std::size_t                   start = 0;
    while (start <= text.size()) {
        std::size_t end = text.find('/', start);
        if (end == std::string::npos) end = text.size();
        const std::string_view part = std::string_view(text).substr(start, end - start);
        if (part == "..") {
            if (parts.empty()) return std::unexpected("the path leaves the project root");
            parts.pop_back();
        } else if (!part.empty() && part != ".") {
            parts.push_back(part);
        }
        start = end + 1;
    }
    if (parts.empty()) return std::unexpected("the path is empty");
    std::string out;
    for (const std::string_view part : parts) {
        if (!out.empty()) out += '/';
        out += part;
    }
    return out;
}

std::string path_key(std::string_view path) {
    std::string out(path);
    for (char& c : out) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return out;
}

} // namespace engine::asset_db
