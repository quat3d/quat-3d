#include "scene/asset_ref_walk.hpp"

#include <algorithm>
#include <array>
#include <utility>

namespace engine::scene {

namespace {

using nlohmann::ordered_json;

struct Field {
    std::string_view component;
    std::string_view key;
    std::string_view prefix;
};

// Component fields that name an asset, as component_json_internal's
// asset_ref_field call sites spell them. (A terrain material's layer textures
// are nested deeper: handled in asset_ref_prefix.)
constexpr std::array<Field, 10> k_fields = {{
    {"mesh", "gltf", ""},
    {"model_node", "gltf", ""},
    {"instanced_mesh", "gltf", ""},
    {"audio_source", "clip", ""},
    {"decal", "albedo", ""},
    {"decal", "normal_map", ""},
    {"decal", "orm", ""},
    {"particle_emitter", "texture", ""},
    {"script", "path", "assets/scripts/"},
    {"sim_world", "map", ""},
}};

constexpr std::size_t k_max_depth = 24; // a scene is a few levels deep

[[nodiscard]] bool is_slot(const ordered_json& v) {
    return v.is_object() || (v.is_string() && !v.get_ref<const std::string&>().empty());
}

[[nodiscard]] std::string entity_label(std::size_t i, std::string_view name) {
    std::string out = "entities[" + std::to_string(i) + "]";
    if (!name.empty()) out += " '" + std::string(name.substr(0, 64)) + "'";
    return out;
}

[[nodiscard]] bool is_index(std::string_view s) {
    return !s.empty() && s.size() <= 9 && s.find_first_not_of("0123456789") == std::string_view::npos;
}

// The entity index of a position that asset_ref_prefix accepted (0 for the environment).
[[nodiscard]] std::size_t entity_index(std::span<const std::string> path) {
    return path[0] == "entities" ? static_cast<std::size_t>(std::stoul(path[1])) : 0; // is_index checked
}

// "where" for a position that asset_ref_prefix accepted.
[[nodiscard]] std::string where_of(std::span<const std::string> path, std::string_view entity_name) {
    if (path.size() == 2) return path[0] + "." + path[1]; // environment.hdri
    std::string out = entity_label(entity_index(path), entity_name);
    if (path.size() == 4) return out + " " + path[2] + "." + path[3];
    if (path.size() == 6 && path[2] == "biome") return out + " biome.recipes[" + path[4] + "].gltf_path";
    return out + " terrain.material.layers[" + path[5] + "].texture";
}

} // namespace

std::optional<std::string_view> asset_ref_prefix(std::span<const std::string> path) {
    if (path.size() == 2 && path[0] == "environment" && path[1] == "hdri") return std::string_view();
    if (path.size() < 4 || path[0] != "entities" || !is_index(path[1])) return std::nullopt;
    if (path.size() == 4) {
        for (const Field& f : k_fields) {
            if (path[2] == f.component && path[3] == f.key) return f.prefix;
        }
        return std::nullopt;
    }
    // biome.recipes[r].gltf_path
    if (path.size() == 6 && path[2] == "biome" && path[3] == "recipes" && is_index(path[4]) && path[5] == "gltf_path") {
        return std::string_view();
    }
    // terrain.material.layers[l].texture (a material may also be a preset name).
    if (path.size() == 7 && path[2] == "terrain" && path[3] == "material" && path[4] == "layers" && is_index(path[5]) &&
        path[6] == "texture") {
        return std::string_view();
    }
    return std::nullopt;
}

namespace {

// May a slot be below `path`? (Only these places are descended into.)
[[nodiscard]] bool leads_to_ref(std::span<const std::string> path) {
    if (path.empty()) return true;
    if (path[0] == "environment") return path.size() == 1;
    if (path[0] != "entities") return false;
    if (path.size() <= 2) return path.size() == 1 || is_index(path[1]);
    if (!is_index(path[1])) return false;
    if (path.size() == 3) {
        if (path[2] == "terrain" || path[2] == "biome") return true;
        return std::any_of(k_fields.begin(), k_fields.end(), [&](const Field& f) { return f.component == path[2]; });
    }
    if (path[2] == "biome") {
        if (path.size() == 4) return path[3] == "recipes";
        return path.size() == 5 && is_index(path[4]);
    }
    if (path[2] != "terrain") return false;
    if (path.size() == 4) return path[3] == "material";
    if (path.size() == 5) return path[4] == "layers";
    return path.size() == 6 && is_index(path[5]);
}

} // namespace

void for_each_asset_ref(ordered_json& scene, const std::function<void(AssetRefSite&)>& visit) {
    if (!scene.is_object()) return;
    std::vector<std::string> path;
    const std::function<void(ordered_json&, std::string_view)> walk = [&](ordered_json& v, std::string_view name) {
        if (const auto prefix = asset_ref_prefix(path); prefix && is_slot(v)) {
            AssetRefSite site{where_of(path, name), *prefix, &v};
            visit(site);
            return;
        }
        if (path.size() > k_max_depth || !leads_to_ref(path)) return;
        if (v.is_object()) {
            std::string_view entity_name = name;
            if (path.size() == 2 && path[0] == "entities") {
                const auto n = v.find("name");
                entity_name = n != v.end() && n->is_string() ? std::string_view(n->get_ref<const std::string&>()) : std::string_view();
            }
            for (auto it = v.begin(); it != v.end(); ++it) {
                path.push_back(it.key());
                walk(it.value(), entity_name);
                path.pop_back();
            }
        } else if (v.is_array()) {
            for (std::size_t i = 0; i < v.size(); ++i) {
                path.push_back(std::to_string(i));
                walk(v[i], name);
                path.pop_back();
            }
        }
    };
    walk(scene, {});
}

namespace {

// A forward JSON scanner that records the byte spans the migration edits.
class Scanner {
public:
    explicit Scanner(std::string_view text) : t_(text) {}

    std::expected<SceneTextScan, std::string> run() {
        skip();
        if (i_ >= t_.size() || t_[i_] != '{') return std::unexpected("not a JSON object");
        out_.root_open = i_ + 1;
        if (auto ok = value(); !ok) return std::unexpected(ok.error());
        skip();
        if (i_ != t_.size()) return std::unexpected("text after the JSON value");
        if (!entities_) return std::unexpected("not a scene file (no \"entities\" array)");
        // Entity names may come after the fields that need them: labelled now.
        for (Pending& p : pending_) {
            const std::string_view name = p.entity < names_.size() ? std::string_view(names_[p.entity]) : std::string_view();
            out_.refs[p.index].where = where_of(p.path, name);
        }
        return std::move(out_);
    }

private:
    struct Pending {
        std::size_t              index = 0;
        std::size_t              entity = 0;
        std::vector<std::string> path;
    };

    void skip() {
        while (i_ < t_.size() && (t_[i_] == ' ' || t_[i_] == '\t' || t_[i_] == '\n' || t_[i_] == '\r')) ++i_;
    }

    // Reads a string at i_ (the opening quote); `raw` is its content without quotes.
    std::expected<void, std::string> string(std::string_view& raw) {
        ++i_;
        const std::size_t start = i_;
        while (i_ < t_.size() && t_[i_] != '"') i_ += (t_[i_] == '\\') ? 2 : 1;
        if (i_ >= t_.size()) return std::unexpected("unterminated string");
        raw = t_.substr(start, i_ - start);
        ++i_;
        return {};
    }

    std::expected<void, std::string> value() {
        if (path_.size() > k_max_depth) return std::unexpected("nested too deeply for a scene");
        skip();
        if (i_ >= t_.size()) return std::unexpected("unexpected end of text");
        const std::size_t begin = i_;
        const char        c = t_[i_];
        const auto        prefix = asset_ref_prefix(path_);
        const bool        slot = prefix && (c == '"' || c == '{');
        const bool        version = path_.size() == 1 && path_[0] == "version" && (c >= '0' && c <= '9');
        if (c == '{') {
            ++i_;
            skip();
            if (i_ < t_.size() && t_[i_] == '}') {
                ++i_;
            } else {
                for (;;) {
                    skip();
                    if (i_ >= t_.size() || t_[i_] != '"') return std::unexpected("expected a key");
                    std::string_view key;
                    if (auto ok = string(key); !ok) return ok;
                    skip();
                    if (i_ >= t_.size() || t_[i_] != ':') return std::unexpected("expected ':'");
                    ++i_;
                    path_.emplace_back(key);
                    if (path_.size() == 1 && key == "entities") {
                        skip();
                        entities_ = i_ < t_.size() && t_[i_] == '[';
                    }
                    const bool is_name = path_.size() == 3 && path_[0] == "entities" && key == "name" && is_index(path_[1]);
                    skip();
                    const std::size_t value_at = i_;
                    if (auto ok = value(); !ok) return ok;
                    if (is_name && t_[value_at] == '"') {
                        const std::size_t idx = static_cast<std::size_t>(std::stoul(path_[1]));
                        if (names_.size() <= idx) names_.resize(idx + 1);
                        names_[idx] = std::string(t_.substr(value_at + 1, i_ - value_at - 2));
                    }
                    path_.pop_back();
                    skip();
                    if (i_ < t_.size() && t_[i_] == ',') {
                        ++i_;
                        continue;
                    }
                    if (i_ < t_.size() && t_[i_] == '}') {
                        ++i_;
                        break;
                    }
                    return std::unexpected("expected ',' or '}'");
                }
            }
        } else if (c == '[') {
            ++i_;
            skip();
            if (i_ < t_.size() && t_[i_] == ']') {
                ++i_;
            } else {
                for (std::size_t n = 0;; ++n) {
                    path_.push_back(std::to_string(n));
                    if (auto ok = value(); !ok) return ok;
                    path_.pop_back();
                    skip();
                    if (i_ < t_.size() && t_[i_] == ',') {
                        ++i_;
                        continue;
                    }
                    if (i_ < t_.size() && t_[i_] == ']') {
                        ++i_;
                        break;
                    }
                    return std::unexpected("expected ',' or ']'");
                }
            }
        } else if (c == '"') {
            std::string_view raw;
            if (auto ok = string(raw); !ok) return ok;
        } else {
            // number, true, false, null
            while (i_ < t_.size() && t_[i_] != ',' && t_[i_] != '}' && t_[i_] != ']' && t_[i_] != ' ' && t_[i_] != '\n' &&
                   t_[i_] != '\r' && t_[i_] != '\t') {
                ++i_;
            }
            if (i_ == begin) return std::unexpected("unexpected character");
        }
        if (slot) {
            const bool empty_string = c == '"' && i_ - begin == 2;
            if (!empty_string) {
                Pending p;
                p.index = out_.refs.size();
                p.path = path_;
                p.entity = entity_index(path_);
                pending_.push_back(std::move(p));
                out_.refs.push_back({std::string(), *prefix, begin, i_});
            }
        }
        if (version) out_.version = std::pair{begin, i_};
        return {};
    }

    std::string_view         t_;
    std::size_t              i_ = 0;
    std::vector<std::string> path_;
    std::vector<std::string> names_;
    std::vector<Pending>     pending_;
    bool                     entities_ = false;
    SceneTextScan            out_;
};

} // namespace

std::expected<SceneTextScan, std::string> scan_scene_text(std::string_view text) { return Scanner(text).run(); }

} // namespace engine::scene
