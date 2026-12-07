#include "scene/asset_ref_walk.hpp"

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
// are nested one level further: handled below.)
constexpr std::array<Field, 9> k_fields = {{
    {"mesh", "gltf", ""},
    {"model_node", "gltf", ""},
    {"instanced_mesh", "gltf", ""},
    {"audio_source", "clip", ""},
    {"decal", "albedo", ""},
    {"decal", "normal_map", ""},
    {"decal", "orm", ""},
    {"particle_emitter", "texture", ""},
    {"script", "path", "assets/scripts/"},
}};

[[nodiscard]] bool is_slot(const ordered_json& v) {
    return v.is_object() || (v.is_string() && !v.get_ref<const std::string&>().empty());
}

[[nodiscard]] std::string label(std::size_t i, const ordered_json& entity) {
    std::string out = "entities[" + std::to_string(i) + "]";
    if (const auto it = entity.find("name"); it != entity.end() && it->is_string()) {
        out += " '" + it->get_ref<const std::string&>().substr(0, 64) + "'";
    }
    return out;
}

} // namespace

void for_each_asset_ref(ordered_json& scene, const std::function<void(AssetRefSite&)>& visit) {
    if (!scene.is_object()) return;
    const auto entities = scene.find("entities");
    if (entities != scene.end() && entities->is_array()) {
        for (std::size_t i = 0; i < entities->size(); ++i) {
            ordered_json& entity = (*entities)[i];
            if (!entity.is_object()) continue;
            const std::string who = label(i, entity);
            for (const Field& f : k_fields) {
                const auto comp = entity.find(f.component);
                if (comp == entity.end() || !comp->is_object()) continue;
                const auto slot = comp->find(f.key);
                if (slot == comp->end() || !is_slot(*slot)) continue;
                AssetRefSite site{who + " " + std::string(f.component) + "." + std::string(f.key), f.prefix, &*slot};
                visit(site);
            }
            // terrain.material.layers[].texture (a material may also be a preset name).
            const auto terrain = entity.find("terrain");
            if (terrain == entity.end() || !terrain->is_object()) continue;
            const auto material = terrain->find("material");
            if (material == terrain->end() || !material->is_object()) continue;
            const auto layers = material->find("layers");
            if (layers == material->end() || !layers->is_array()) continue;
            for (std::size_t l = 0; l < layers->size(); ++l) {
                if (!(*layers)[l].is_object()) continue;
                const auto slot = (*layers)[l].find("texture");
                if (slot == (*layers)[l].end() || !is_slot(*slot)) continue;
                AssetRefSite site{who + " terrain.material.layers[" + std::to_string(l) + "].texture", "", &*slot};
                visit(site);
            }
        }
    }
    const auto env = scene.find("environment");
    if (env != scene.end() && env->is_object()) {
        const auto slot = env->find("hdri");
        if (slot != env->end() && is_slot(*slot)) {
            AssetRefSite site{"environment.hdri", "", &*slot};
            visit(site);
        }
    }
}

} // namespace engine::scene
