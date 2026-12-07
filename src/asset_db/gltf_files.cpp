#include "engine/asset_db/gltf_files.hpp"

#include <set>

#include <nlohmann/json.hpp>

#include "engine/asset_db/meta_layout.hpp"
#include "engine/core/confined_file.hpp"
#include "engine/core/utf8_path.hpp"

namespace engine::asset_db {

namespace fs = std::filesystem;

namespace {
constexpr std::uint64_t k_max_gltf_bytes = 256ULL << 20U; // a .gltf is JSON; its buffers are other files
constexpr std::size_t   k_max_files = 4096;
} // namespace

std::vector<std::string> gltf_external_files(const fs::path& project_root, std::string_view asset_path) {
    const auto normal = normalize_asset_path(asset_path);
    if (!normal || fs::path(*normal).extension() != ".gltf") return {};
    auto bytes = core::read_confined(project_root, *normal, k_max_gltf_bytes);
    if (!bytes) return {};
    const char*          text = reinterpret_cast<const char*>(bytes->data());
    const nlohmann::json doc = nlohmann::json::parse(text, text + bytes->size(), nullptr, /*allow_exceptions=*/false);
    if (!doc.is_object()) return {};
    const fs::path        dir = core::path_from_utf8(*normal).parent_path();
    std::set<std::string> out;
    for (const char* list : {"buffers", "images"}) {
        const auto it = doc.find(list);
        if (it == doc.end() || !it->is_array()) continue;
        for (const nlohmann::json& item : *it) {
            if (out.size() >= k_max_files) break;
            if (!item.is_object()) continue;
            const auto uri = item.find("uri");
            if (uri == item.end() || !uri->is_string()) continue;
            const std::string& u = uri->get_ref<const std::string&>();
            if (u.empty() || u.starts_with("data:") || u.find("://") != std::string::npos) continue;
            out.insert(core::path_to_generic_utf8((dir / core::path_from_utf8(u)).lexically_normal()));
        }
    }
    return {out.begin(), out.end()};
}

} // namespace engine::asset_db
