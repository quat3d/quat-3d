#pragma once

// Private helpers shared by the world-command translation units
// (src/remote/world/*.cpp). See include/engine/remote/world_commands.hpp.

#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_set>

#include <entt/entity/registry.hpp>
#include <glm/glm.hpp>

#include "engine/asset/mesh_asset.hpp" // Aabb
#include "engine/core/json_fields.hpp"
#include "engine/physics/physics_world.hpp"
#include "engine/remote/rpc_server.hpp"
#include "engine/remote/world_commands.hpp"

namespace engine::core {
struct Event;
}

namespace engine::scene {
class Scene;
}

namespace engine::terrain {
struct TerrainMaterial;
}

namespace engine::remote::world {

// State every handler shares. Captured by shared_ptr so the handlers own it.
struct Context {
    RpcServer*     server = nullptr;
    scene::Scene*  scene = nullptr;
    WorldServices  services;
    // debug.step requests parked in services.when_stepped (capped).
    std::size_t    step_waits = 0;
};
using ContextPtr = std::shared_ptr<Context>;

// ---- Errors ----------------------------------------------------------------

[[nodiscard]] inline std::unexpected<RpcError> bad_params(std::string message) {
    return rpc_fail(rpc_code::invalid_params, std::move(message));
}
// `what` names the capability, e.g. "the view camera".
[[nodiscard]] std::unexpected<RpcError> unavailable(std::string_view what);
// A JsonFields error (or other decode error) as invalid_params.
[[nodiscard]] std::expected<void, RpcError> finish(const core::JsonFields& fields);

// ---- Entity references -------------------------------------------------------

// The integer id clients see (entt's full identifier, version included, so a
// stale id never aliases a recycled entity).
[[nodiscard]] Json entity_json(entt::entity e);

// Resolves `ref` (integer id or exact unique name) to a live entity.
// `field` names the parameter in error messages.
[[nodiscard]] std::expected<entt::entity, RpcError>
resolve_entity(const entt::registry& registry, const Json& ref, std::string_view field);

// An entity reference that may name a destroyed entity (log and event
// filters): an integer id in [0, 0xFFFFFFFE] is taken as is, live or not;
// anything else goes through resolve_entity (a unique live name).
[[nodiscard]] std::expected<std::uint32_t, RpcError>
entity_id_ref(const entt::registry& registry, const Json& ref, std::string_view field);

// As resolve_entity, but JSON null means "no parent" (returns entt::null).
[[nodiscard]] std::expected<entt::entity, RpcError>
resolve_parent(const entt::registry& registry, const Json& ref, std::string_view field);

// Reads a required entity reference field from `fields`.
[[nodiscard]] std::expected<entt::entity, RpcError>
required_entity(core::JsonFields& fields, const entt::registry& registry, std::string_view key);

// ---- Hierarchy / transforms ----------------------------------------------------

[[nodiscard]] entt::entity parent_of(const entt::registry& registry, entt::entity e);

// World matrix composed from the local transforms up the parent chain — exact
// even before the next TransformSystem tick.
[[nodiscard]] glm::mat4 world_matrix(const entt::registry& registry, entt::entity e);

// Recomputes Transform::world for `e` and its descendants, so reads in the
// same frame (scene.get, camera.frame) see edits immediately.
void refresh_world(entt::registry& registry, entt::entity e);
// After an edit moved `e`'s world transform (call refresh_world first):
// moves the rigid bodies and character controllers of `e` and everything
// under it there, as Lua's set_position does, so the next physics step does
// not write their old poses back (#305). No-op without a physics world.
void teleport_subtree(const Context& ctx, entt::registry& registry, entt::entity e);

// `e` and all of its descendants (pre-order; cycle-safe).
[[nodiscard]] std::vector<entt::entity> subtree(const entt::registry& registry, entt::entity e);

// ---- Components ------------------------------------------------------------------

// Validates `components` (an object of codec components) against a scratch copy
// of `existing` (or a fresh entity when entt::null) without touching the
// scene, then applies it to `target` in the same order. The dry run makes
// create/update atomic: a bad field anywhere leaves the entity unchanged.
[[nodiscard]] std::expected<void, RpcError>
apply_components_atomic(entt::registry& registry, entt::entity target, const Json& components);

// ---- Terrain -----------------------------------------------------------------------

// The terrain the runtime drives: the first entity with a Terrain component
// (the one the frame loop generates), anchored at its current world position.
struct TerrainRef {
    entt::entity entity = entt::null;
    glm::vec3    anchor{0.0F};
    bool         streaming = false;
    // A shape edit not yet picked up by the runtime: the loaded tiles are
    // stale until it regenerates them.
    bool         regenerating = false;
};
[[nodiscard]] std::optional<TerrainRef> find_terrain(const entt::registry& registry);

// World-space terrain height at (x, z), nullopt where no tile is loaded, or
// while the terrain regenerates (a pending shape edit, or a single tile whose
// generation job is running). Needs services.terrain_height.
[[nodiscard]] std::optional<float> terrain_height_at(const Context& ctx, const TerrainRef& terrain,
                                                     float x, float z);

// ---- Bounds and surfaces (issue #40) ----------------------------------------------

// World-space bounds of what `e` and its descendants draw, through exact world
// matrices (world_matrix). With `include_terrain`, the loaded terrain tiles
// count for the Terrain entity. nullopt when nothing draws.
[[nodiscard]] std::optional<asset::Aabb> subtree_world_bounds(const Context& ctx, entt::entity e,
                                                              bool include_terrain);
// The same drawables in `e`'s own frame (its model space; terrain excluded).
[[nodiscard]] std::optional<asset::Aabb> subtree_local_bounds(const Context& ctx, entt::entity e);
// {min, max}, or null.
[[nodiscard]] Json bounds_json(const std::optional<asset::Aabb>& box);

// A surface found below a point: its height and normal, what it is
// ("terrain", "collider", "body", "character", "static_world") and the
// entity it belongs to (entt::null for ownerless physics bodies).
struct Surface {
    float        y = 0.0F;
    glm::vec3    normal{0.0F, 1.0F, 0.0F};
    const char*  kind = "";
    entt::entity entity = entt::null;
};
// What lies below (x, z): the ground (terrain, ownerless static bodies) and
// the highest object surface (other entities' colliders, physics bodies)
// whose top is below `top_y`. Entities in `ignore` (the one being placed)
// are skipped. surface_query.cpp has the rules.
struct SurfaceSample {
    std::optional<Surface> ground;
    std::optional<Surface> object;
};
[[nodiscard]] SurfaceSample sample_surfaces(const Context& ctx,
                                            const std::optional<TerrainRef>& terrain,
                                            const std::unordered_set<entt::entity>& ignore,
                                            float x, float z, float top_y);

// ---- Misc ----------------------------------------------------------------------

[[nodiscard]] inline Json vec3_json(const glm::vec3& v) { return Json::array({v.x, v.y, v.z}); }

// Path parameter `key` (required) confined to the project root: returns the
// absolute path and writes the normalized project-relative form to `relative`.
[[nodiscard]] std::expected<std::filesystem::path, RpcError>
project_path(const Context& ctx, core::JsonFields& fields, std::string_view key,
             std::string& relative);

// ---- Writing project files (#335) ---------------------------------------------------

// The open game's folder: the only place remote edits write project files
// (never the engine's own data root). Fails, naming QUAT_GAME, when no game
// is open.
[[nodiscard]] std::expected<std::filesystem::path, RpcError> open_game_root(const Context& ctx);

// Replaces `relative` under `root` with `text` through core::write_confined:
// the path is walked from the root, never re-opened by name after a check
// (#385), and replaced durably (a fresh O_EXCL temporary, fsync, rename,
// directory fsync). `what` names the file in the error.
[[nodiscard]] std::expected<void, RpcError> write_project_file(const std::filesystem::path& root,
                                                               std::string_view relative,
                                                               std::string_view text, std::string_view what);


// ---- Events -------------------------------------------------------------------------

// An event of either ring as events.poll reports it (physics_commands.cpp).
[[nodiscard]] Json event_json(const entt::registry& registry, const core::Event& event);

// ---- Terrain texture sets (terrain_texture_sets.cpp, #295) ---------------------

// {name, builtin, state?, error?}: a set's cooked state in the project.
[[nodiscard]] Json texture_set_json(const Context& ctx, const std::string& name);
// Every project set the material names exists and is cooked or has valid
// sources; the error names the layer, the set and what is missing.
[[nodiscard]] std::expected<void, RpcError>
check_material_texture_sets(const Context& ctx, const terrain::TerrainMaterial& material);

// ---- Debug overlays (#277) ---------------------------------------------------

// A list of overlay names (colliders, navmesh, joints, routes) as the
// overlays it turns on: render.screenshot's `overlays`, debug.shapes' `kinds`.
// The error names `field` and lists the known names.
[[nodiscard]] std::expected<scene::DebugOverlays, RpcError> overlay_list(const Json& names,
                                                                         std::string_view field);

// ---- Registration ------------------------------------------------------------

// Every command module: one file per domain, src/remote/world/<name>_commands.cpp,
// defining register_<file stem>(RpcServer&, const ContextPtr&). The calls are
// generated from the directory (command_modules.cpp.in, ROADMAP S9): a new
// module is a new file, with no list to edit. File names matching
// *_command*.cpp are reserved for modules: helpers go in other names.
void register_command_modules(RpcServer& server, const ContextPtr& ctx);
// The file stems the build generated calls for, sorted (for tests).
[[nodiscard]] std::span<const std::string_view> command_module_sources();

// {paused, time_scale, pending_steps, steps_run, sim_frames, sim_time_s}.
[[nodiscard]] Json sim_clock_json(const core::SimClock& clock);

// ---- Physics (A10.1) -------------------------------------------------------------

// The running physics world (services.physics_control), or `unavailable`
// with a hint to start play mode.
[[nodiscard]] std::expected<physics::PhysicsWorld*, RpcError> running_physics(const Context& ctx);

// "static" / "dynamic" / "character" / "trigger" / "sensor".
[[nodiscard]] std::string_view layer_name(physics::Layer layer);

// Parses a `layers` parameter (array of layer names) into a physics layer
// mask; absent / null keeps `mask`.
[[nodiscard]] std::expected<void, RpcError> read_layer_mask(const Json* layers,
                                                            std::uint32_t& mask);

// {entity, name} of a body / character owner (entity null for unowned
// bodies such as terrain).
void put_owner(const entt::registry& registry, std::uint32_t owner, Json& out);

} // namespace engine::remote::world
