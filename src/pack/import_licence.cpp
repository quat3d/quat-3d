#include "engine/pack/import_licence.hpp"

#include <array>
#include <fstream>
#include <iterator>
#include <system_error>

#include <nlohmann/json.hpp>

#include "engine/core/json_fields.hpp"
#include "engine/core/utf8_path.hpp"

namespace engine::pack {

namespace {

namespace fs = std::filesystem;

constexpr std::uintmax_t k_max_provenance_bytes = 16ULL << 20;
constexpr std::string_view k_provenance = "provenance.json";

[[nodiscard]] std::string lower_extension(std::string_view path) {
    const std::size_t slash = path.rfind('/');
    const std::size_t dot = path.rfind('.');
    if (dot == std::string_view::npos || (slash != std::string_view::npos && dot < slash)) return {};
    std::string ext(path.substr(dot + 1));
    for (char& c : ext) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return ext;
}

// Whether the provenance.json at `file` declares the import redistributable.
// Untrusted: read through JsonFields; anything unreadable is restricted.
[[nodiscard]] bool declares_redistributable(const fs::path& file) {
    std::error_code ec;
    const std::uintmax_t size = fs::file_size(file, ec);
    if (ec || size > k_max_provenance_bytes) return false;
    std::ifstream in(file, std::ios::binary);
    if (!in) return false;
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    const nlohmann::json doc = nlohmann::json::parse(text, nullptr, /*allow_exceptions=*/false);
    if (doc.is_discarded() || !doc.is_object()) return false;
    bool redistributable = true; // imports before #338 have only open licences
    core::JsonFields f(doc, "provenance.json", /*strict=*/false);
    f.boolean("redistributable", redistributable);
    return f.finish().has_value() && redistributable;
}

} // namespace

std::optional<std::string> ImportLicences::folder_state(const std::string& folder) {
    if (const auto hit = folders_.find(folder); hit != folders_.end()) return hit->second;
    std::optional<std::string> state;
    const fs::path provenance = root_ / core::path_from_utf8(folder) / core::path_from_utf8(k_provenance);
    std::error_code ec;
    if (fs::is_regular_file(provenance, ec)) {
        // The nearest import decides; an open one ends the search.
        if (!declares_redistributable(provenance)) state = folder;
    } else if (const std::size_t slash = folder.rfind('/'); slash != std::string::npos) {
        state = folder_state(folder.substr(0, slash));
    }
    folders_.emplace(folder, state);
    return state;
}

std::optional<std::string> ImportLicences::restricted_import(std::string_view path) {
    const std::size_t slash = path.rfind('/');
    if (slash == std::string_view::npos) return std::nullopt;
    return folder_state(std::string(path.substr(0, slash)));
}

bool is_runtime_format(std::string_view path) {
    static constexpr std::array<std::string_view, 13> k_runtime{
        "gltf", "glb", "bin", "png", "jpg", "jpeg", "ktx2", "hdr", "exr", "wav", "ogg", "flac", "mp3"};
    const std::string ext = lower_extension(path);
    for (const std::string_view r : k_runtime) {
        if (ext == r) return true;
    }
    return false;
}

} // namespace engine::pack
