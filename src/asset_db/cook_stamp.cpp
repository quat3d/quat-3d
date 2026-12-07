#include "engine/asset_db/cook_stamp.hpp"

#include <algorithm>
#include <cstdio>
#include <set>
#include <vector>

#include "engine/asset_db/meta_layout.hpp"
#include "engine/core/confined_file.hpp"
#include "engine/core/utf8_path.hpp"
#include "engine/core/xxhash64.hpp"

namespace engine::asset_db {

namespace {

namespace fs = std::filesystem;
using nlohmann::json;

constexpr std::uint64_t k_max_source_bytes = 2ULL << 30U; // a model plus its buffers fit well below
constexpr std::size_t   k_max_files = 4096;               // external files one glTF may name

[[nodiscard]] std::string hex16(std::uint64_t v) {
    char buf[17];
    std::snprintf(buf, sizeof buf, "%016llx", static_cast<unsigned long long>(v));
    return buf;
}

// "<hash> <bytes>", or "missing" for a file that cannot be read.
[[nodiscard]] std::string file_line(const fs::path& root, const std::string& path) {
    auto bytes = core::read_confined(root, path, k_max_source_bytes);
    if (!bytes) return "missing";
    return hex16(core::xxhash64(*bytes)) + " " + std::to_string(bytes->size());
}

// The relative files a .gltf names (buffers and images; not data: URIs).
[[nodiscard]] std::set<std::string> external_files(std::span<const std::byte> gltf_bytes, std::string_view asset_path) {
    std::set<std::string> out;
    const char*           text = reinterpret_cast<const char*>(gltf_bytes.data());
    const json            doc = json::parse(text, text + gltf_bytes.size(), nullptr, /*allow_exceptions=*/false);
    if (!doc.is_object()) return out;
    const fs::path dir = core::path_from_utf8(std::string(asset_path)).parent_path();
    for (const char* list : {"buffers", "images"}) {
        const auto it = doc.find(list);
        if (it == doc.end() || !it->is_array()) continue;
        for (const json& item : *it) {
            if (out.size() >= k_max_files) return out;
            if (!item.is_object()) continue;
            const auto uri = item.find("uri");
            if (uri == item.end() || !uri->is_string()) continue;
            const std::string& u = uri->get_ref<const std::string&>();
            if (u.empty() || u.starts_with("data:") || u.find("://") != std::string::npos) continue;
            out.insert(core::path_to_utf8((dir / core::path_from_utf8(u)).lexically_normal().generic_string()));
        }
    }
    return out;
}

} // namespace

std::string_view to_string(CookState state) {
    switch (state) {
    case CookState::uncooked: return "uncooked";
    case CookState::cooked: return "cooked";
    case CookState::stale: return "stale";
    }
    return "uncooked";
}

fs::path cooked_path(const fs::path& project_root, std::string_view asset_path) {
    return project_root / "cooked" / core::path_from_utf8(std::string(asset_path));
}

fs::path cook_stamp_path(const fs::path& cooked_file) {
    fs::path out = cooked_file;
    out += ".cook-stamp";
    return out;
}

std::expected<std::string, core::Error> model_cook_stamp(const fs::path& project_root, std::string_view asset_path,
                                                         const json& settings, const json& extra) {
    const auto normal = normalize_asset_path(asset_path);
    if (!normal) return std::unexpected(core::Error{"path: " + normal.error()});
    auto source = core::read_confined(project_root, *normal, k_max_source_bytes);
    if (!source) return std::unexpected(core::Error{"cannot read '" + *normal + "': " + source.error().message});
    std::string out = "quat model cook\ncook_version " + std::to_string(k_model_cook_version) + "\nsource " + *normal +
                      " " + hex16(core::xxhash64(*source)) + " " + std::to_string(source->size()) + "\n";
    if (fs::path(*normal).extension() == ".gltf") {
        for (const std::string& file : external_files(*source, *normal)) {
            out += "file " + file + " " + file_line(project_root, file) + "\n";
        }
    }
    const auto dump = [](const json& j) { return j.dump(-1, ' ', false, json::error_handler_t::replace); };
    out += "settings " + dump(settings) + "\n";
    if (!extra.is_null()) out += "extra " + dump(extra) + "\n";
    return out;
}

std::expected<void, core::Error> write_cook_stamp(const fs::path& cooked_file, const std::string& stamp) {
    const fs::path path = cook_stamp_path(cooked_file);
    // Written beside and renamed over (a link at the stamp's path is replaced).
    const fs::path tmp = path.string() + ".tmp";
    std::error_code ec;
    fs::remove(tmp, ec);
    {
        std::FILE* f = std::fopen(core::path_to_utf8(tmp).c_str(), "wb");
        if (f == nullptr) return std::unexpected(core::Error{"cannot write " + core::path_to_utf8(tmp)});
        const bool ok = std::fwrite(stamp.data(), 1, stamp.size(), f) == stamp.size();
        if (std::fclose(f) != 0 || !ok) {
            fs::remove(tmp, ec);
            return std::unexpected(core::Error{"cannot write " + core::path_to_utf8(tmp)});
        }
    }
    fs::rename(tmp, path, ec);
    if (ec) {
        fs::remove(tmp, ec);
        return std::unexpected(core::Error{"cannot write " + core::path_to_utf8(path)});
    }
    return {};
}

CookState cook_state(const fs::path& cooked_file, const std::string& stamp) {
    std::error_code ec;
    if (!fs::is_regular_file(cooked_file, ec)) return CookState::uncooked;
    std::FILE* f = std::fopen(core::path_to_utf8(cook_stamp_path(cooked_file)).c_str(), "rb");
    if (f == nullptr) return CookState::stale;
    std::string recorded;
    char        buf[4096];
    std::size_t n = 0;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0 && recorded.size() <= stamp.size() + 1) recorded.append(buf, n);
    std::fclose(f);
    return recorded == stamp ? CookState::cooked : CookState::stale;
}

} // namespace engine::asset_db
