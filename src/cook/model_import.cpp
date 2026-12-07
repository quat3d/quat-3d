#include "engine/cook/model_import.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdlib>

#include "engine/asset_db/asset_meta.hpp"
#include "engine/core/confined_file.hpp"
#include "engine/core/utf8_path.hpp"

namespace engine::cook {

namespace {

namespace fs = std::filesystem;
using nlohmann::json;

constexpr std::size_t k_max_models = 100'000;

[[nodiscard]] bool is_model_file(const fs::path& p) {
    const std::string ext = core::path_to_utf8(p.extension());
    return ext == ".gltf" || ext == ".glb";
}

// A flag's float the way a stored one is written (the shortest decimal that reads back as
// the same float, as asset_db's canonical_import does), so --lod-ratio 0.3 equals a stored
// 0.3 instead of a float's 0.30000001192...
[[nodiscard]] json as_stored(const json& v) {
    if (v.is_array()) {
        json out = json::array();
        for (const json& item : v) out.push_back(as_stored(item));
        return out;
    }
    if (!v.is_number_float()) return v;
    std::array<char, 32> buf{};
    const auto           r = std::to_chars(buf.data(), buf.data() + buf.size(), static_cast<float>(v.get<double>()));
    return json(std::strtod(std::string(buf.data(), r.ptr).c_str(), nullptr));
}

} // namespace

std::expected<json, core::Error> read_stored_import(const fs::path& project_root, std::string_view asset_path) {
    const std::string meta_path = std::string(asset_path) + ".meta";
    auto              bytes = core::read_confined(project_root, meta_path, asset_db::k_meta_max_bytes);
    if (!bytes) return json::object(); // no meta: defaults
    const asset_db::AssetType type{asset::asset_kind_from_extension(core::path_from_utf8(std::string(asset_path))), false};
    auto                      meta = asset_db::parse_meta(*bytes, type);
    if (!meta) return std::unexpected(core::Error{meta_path + ": " + meta.error().message});
    return meta->import;
}

std::expected<EffectiveImport, core::Error>
overlay_model_import(const json& stored, const json& flags_in, std::string_view meta_path, std::vector<std::string>& overridden) {
    json flags = json::object();
    for (const auto& [key, value] : flags_in.items()) flags[key] = as_stored(value);
    json merged = stored.is_object() ? stored : json::object();
    for (const auto& [key, value] : flags.items()) {
        const auto it = merged.find(key);
        if (it != merged.end() && *it != value) {
            overridden.push_back("--" + key + " " + value.dump() + " overrides import." + key + " " + it->dump() + " stored in " +
                                 std::string(meta_path));
        }
        merged[key] = value;
    }
    auto import = asset_db::parse_model_import(merged);
    if (!import) return std::unexpected(import.error());
    return EffectiveImport{*import, asset_db::effective_import(asset_db::AssetType{asset::AssetKind::model, false}, merged)};
}

void apply_model_import(const asset_db::ModelImport& import, CookOptions& options) {
    options.scene.scale = import.scale;
    options.scene.z_up = import.up_axis == asset_db::UpAxis::z;
    options.meshes.simplify_ratio = import.simplify;
    options.meshes.lod_count = static_cast<std::size_t>(import.lods);
    for (std::size_t i = 0; i < import.lod_ratio.size(); ++i) options.meshes.lod_ratio[i + 1] = import.lod_ratio[i];
    options.materials.blend_to_mask_cutoff = import.blend_to_mask;
}

std::expected<CookedModelState, core::Error> check_cooked_model(const fs::path& project_root, std::string_view asset_path) {
    CookedModelState out;
    out.path = std::string(asset_path);
    const fs::path cooked = asset_db::cooked_path(project_root, asset_path);
    std::error_code ec;
    if (!fs::is_regular_file(cooked, ec)) return out; // uncooked
    auto stored = read_stored_import(project_root, asset_path);
    if (!stored) return std::unexpected(stored.error());
    auto import = asset_db::parse_model_import(*stored);
    if (!import) return std::unexpected(core::Error{std::string(asset_path) + ".meta: " + import.error().message});
    auto stamp = asset_db::model_cook_stamp(project_root, asset_path, asset_db::effective_import(
        asset_db::AssetType{asset::AssetKind::model, false}, *stored));
    if (!stamp) {
        out.state = asset_db::CookState::stale;
        out.reason = stamp.error().message;
        return out;
    }
    out.state = asset_db::cook_state(cooked, *stamp);
    if (out.state == asset_db::CookState::stale) out.reason = "the source, its files or its import settings changed since the cook";
    return out;
}

std::expected<std::vector<CookedModelState>, core::Error> check_cooked_models(const fs::path& project_root) {
    std::vector<std::string> paths;
    const fs::path           dir = project_root / "cooked";
    std::error_code          ec;
    if (fs::is_directory(dir, ec)) {
        fs::recursive_directory_iterator it(dir, fs::directory_options::none, ec);
        for (const fs::recursive_directory_iterator end; !ec && it != end; it.increment(ec)) {
            if (paths.size() >= k_max_models) break;
            if (!it->is_regular_file(ec) || !is_model_file(it->path())) continue;
            paths.push_back(core::path_to_generic_utf8(fs::relative(it->path(), dir, ec)));
        }
    }
    std::sort(paths.begin(), paths.end());
    std::vector<CookedModelState> out;
    for (const std::string& path : paths) {
        auto state = check_cooked_model(project_root, path);
        if (!state) {
            out.push_back({path, asset_db::CookState::stale, state.error().message});
            continue;
        }
        out.push_back(std::move(*state));
    }
    return out;
}

} // namespace engine::cook
