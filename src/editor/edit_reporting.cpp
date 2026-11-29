// Environment snapshots for report_environment_edits (A11.2).

#include "edit_reporting.hpp"

#include <string>

#include <entt/entity/registry.hpp>

#include "engine/scene/component_json.hpp"

namespace engine::editor {

nlohmann::json environment_snapshot(const entt::registry& registry) {
    nlohmann::json out = nlohmann::json::array();
    for (const scene::EnvironmentPart& p : scene::environment_parts(registry)) {
        const std::string only[] = {std::string(p.component)};
        out.push_back(scene::encode_components(registry, p.entity, {.only = only}));
    }
    return out;
}

} // namespace engine::editor
