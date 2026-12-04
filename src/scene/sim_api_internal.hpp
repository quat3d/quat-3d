#pragma once

// Helpers shared by the simulation API's files (sim_api.cpp,
// sim_units_api.cpp).

#include <expected>
#include <string>

#include <entt/entity/registry.hpp>

#include "engine/core/json_fields.hpp"
#include "engine/scene/sim_api.hpp"

namespace engine::scene {
class SimSession;
}

namespace engine::scene::sim_api_detail {

[[nodiscard]] std::unexpected<SimApiError> fail(SimApiFailure kind, std::string message);
[[nodiscard]] std::unexpected<SimApiError> invalid(std::string message);
// The running session, or `unavailable` saying how to start one.
[[nodiscard]] std::expected<SimSession*, SimApiError> session(entt::registry& registry);
// A JsonFields error as `invalid`.
[[nodiscard]] std::expected<void, SimApiError> finish(const core::JsonFields& fields);

} // namespace engine::scene::sim_api_detail
