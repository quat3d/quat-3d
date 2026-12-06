#pragma once

// Entity views the frame's render-side runtimes gather from (E8.4b3), kept
// in one place so the Hidden filter is testable without a device. Private
// app header; the SDK's scene.hpp cannot include the fog volume header
// (it is not installed).

#include <entt/entity/registry.hpp>

#include "engine/scene/components.hpp"
#include "engine/scene/fog_volume.hpp"

namespace quat::app {

// The fog volumes the frame draws: Hidden ones (own or inherited) are left out.
[[nodiscard]] inline auto visible_fog_volumes(const entt::registry& registry) {
    return registry.view<const engine::scene::Transform, const engine::scene::FogVolume>(
        entt::exclude<engine::scene::Hidden>);
}

} // namespace quat::app
