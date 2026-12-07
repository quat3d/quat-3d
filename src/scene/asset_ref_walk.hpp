#pragma once

// Where scene JSON names an asset (private to src/scene): the one table the
// migration and the referrer search walk. A field the codec reads through
// detail::asset_ref_field (component_json_internal.hpp) belongs here too, so
// the migration rewrites it.

#include <functional>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace engine::scene {

struct AssetRefSite {
    std::string          where;  // "entities[3] 'Player' audio_source.clip" / "environment.hdri"
    std::string_view     prefix; // folder the field's path is relative to ("assets/scripts/" for scripts)
    nlohmann::ordered_json* slot = nullptr; // the field's value: a string or an object
};

// Visits every non-empty string or object reference slot of a scene document.
void for_each_asset_ref(nlohmann::ordered_json& scene, const std::function<void(AssetRefSite&)>& visit);

} // namespace engine::scene
