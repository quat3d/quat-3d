#pragma once

// The decals' control surface (ROADMAP R24.1), shared by the remote decal.*
// methods (src/remote/world/decal_commands.cpp, and the quat-mcp tools on
// them) and the Lua `decals` table (src/script/api/decals.cpp), so all of
// them place, edit, report and find decals alike. Parameters are untrusted
// and read through core::JsonFields; every call is all or nothing. The
// shapes are documented in docs/remote-control.md ("Decals").
//
// A decal is an entity with a Transform and a Decal (engine/scene/decal.hpp).
// Placement describes its box in world space the way one places a sticker:
// `position` (the box centre, on the surface), `normal` (the surface's
// normal: the box's +Y, the direction the decal projects from), `size`
// [width, height] in metres, `depth` (how far the box reaches either side
// of the surface) and `rotation_deg` (a turn about the normal). With no
// turn the texture's top edge faces -Z on floors and ceilings, and up (+Y)
// on walls (|normal.y| < 0.7).

#include <cstddef>
#include <expected>
#include <filesystem>
#include <utility>
#include <vector>

#include <entt/entity/fwd.hpp>
#include <glm/glm.hpp>
#include <nlohmann/json_fwd.hpp>

#include "engine/core/error.hpp"

namespace engine::scene {

class Scene;

// The roots decal texture paths are checked against, as the renderer loads
// them (DecalTextures): the project first, then the engine's data root for
// built-in decals (core::find_file_in_roots). An empty project root turns the
// check off.
struct DecalTextureRoots {
    std::filesystem::path project;
    std::filesystem::path engine;

    DecalTextureRoots() = default;
    DecalTextureRoots(std::filesystem::path project_root, std::filesystem::path engine_root = {})
        : project(std::move(project_root)), engine(std::move(engine_root)) {}
};

struct DecalPlacement {
    glm::vec3 position{0.0F};
    glm::vec3 normal{0.0F, 1.0F, 0.0F};
    glm::vec2 size{1.0F};
    float     depth = 0.5F;
    float     rotation_deg = 0.0F;
};

// The world matrix of a placement (normal normalised; a zero normal is +Y).
[[nodiscard]] glm::mat4 decal_placement_matrix(const DecalPlacement& p);
// The placement a world matrix describes (its inverse, up to mirroring).
[[nodiscard]] DecalPlacement decal_placement_of(const glm::mat4& world);

// decal.place {position, normal?, size?, depth?, rotation_deg?, name?, and
// any `decal` component field}: creates a root entity (named `name`, else
// "decal") carrying the decal. With a project root in `texture_roots`, texture
// paths must name PNG / JPEG / KTX2 files the renderer would find there (or
// in the engine's data root).
[[nodiscard]] std::expected<entt::entity, core::Error>
place_decal(Scene& scene, const nlohmann::json& params,
            const DecalTextureRoots& texture_roots = {});

// decal.edit: the placement fields (each optional; the others keep their
// value) and any `decal` field, on entity `e`, which must carry a Decal.
[[nodiscard]] std::expected<void, core::Error>
edit_decal(Scene& scene, entt::entity e, const nlohmann::json& params,
           const DecalTextureRoots& texture_roots = {});

// {name, position, normal, size, depth, rotation_deg, decal: {fields}} of a
// decal entity (the caller adds its own entity reference).
[[nodiscard]] nlohmann::json decal_report(const entt::registry& registry, entt::entity e);

// decal.query {at?: [x, y, z], near?: [x, y, z], radius?: m, limit?}: the
// decal entities in draw order (sort_order, then entity order): those whose
// box contains `at`, or lies within `radius` (default 10 m) of `near`, or
// every one; at most `limit` (default 256, at most 4096). `total` receives
// how many matched before the limit.
[[nodiscard]] std::expected<std::vector<entt::entity>, core::Error>
query_decals(const entt::registry& registry, const nlohmann::json& params,
             std::size_t* total = nullptr);

} // namespace engine::scene
