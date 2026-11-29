#pragma once

// Runtime meshes for game modules (ROADMAP R23.2 / G17.1, docs/geometry.md,
// docs/game-modules.md "Services").
//
// A module submits CPU geometry::MeshData under a string id, and every
// entity with a `dynamic_mesh` component naming that id draws it (and builds
// its mesh collider from it). New versions upload in the background, and the
// previous version keeps drawing until the new one is resident.
//
// This is the stable, graphics-free face of the engine's dynamic mesh store.
// The store's renderer-side machinery (play-mode snapshots, frame-boundary
// release, upload budgets) stays inside the engine.
//
// Rules:
// - Main thread only, like the registry: call it from systems and method
//   handlers.
// - The pointer in Services is valid for the duration of the call. Do not
//   cache it across frames.
// - Writes made during Play are undone at Stop: meshes a module submits,
//   changes or removes in Play are back as they were in edit mode.
// - Writes are gameplay, so they are not reported to the scene change log
//   (engine/scene/scene_changes.hpp), like script and physics writes.

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <span>
#include <string_view>

#include "engine/asset/mesh_types.hpp"
#include "engine/core/error.hpp"
#include "engine/geometry/mesh_data.hpp"

namespace engine::game {

// What the store knows about one mesh.
struct DynamicMeshInfo {
    std::uint64_t version = 0;          // latest submitted (1, 2, ...)
    std::uint64_t resident_version = 0; // drawn now (0: nothing yet)
    std::size_t   vertices = 0;
    std::size_t   triangles = 0;
    std::size_t   bytes = 0;            // GPU bytes of the latest version
    asset::Aabb   bounds{};
    std::uint64_t hash = 0;             // geometry::mesh_hash of the latest version
};

// Only the engine implements it; games call it. ABI: new virtual functions
// are appended after the existing ones, never inserted or reordered, so the
// vtable layout games were built against stays valid within a minor release.
class DynamicMeshes {
public:
    DynamicMeshes() = default;
    DynamicMeshes(const DynamicMeshes&) = delete;
    DynamicMeshes& operator=(const DynamicMeshes&) = delete;
    virtual ~DynamicMeshes() = default;

    // Stores `mesh` under `id` (validated: geometry::validate; ids are 1-128
    // printable ASCII characters without spaces) and queues its upload.
    // Returns the new version. Submitting every frame still advances what is
    // drawn, a frame or two behind.
    [[nodiscard]] virtual std::expected<std::uint64_t, core::Error> submit(std::string_view id,
                                                                         geometry::MeshData mesh) = 0;

    // Replaces vertices [first, first + vertices.size()) of the latest
    // version, keeping the topology; only the changed bytes are uploaded.
    // Returns the new version.
    [[nodiscard]] virtual std::expected<std::uint64_t, core::Error>
    update_vertices(std::string_view id, std::uint32_t first, std::span<const asset::Vertex> vertices) = 0;

    // Removes `id`; entities showing it stop drawing it. False when absent.
    virtual bool remove(std::string_view id) = 0;

    [[nodiscard]] virtual bool contains(std::string_view id) const = 0;
    [[nodiscard]] virtual std::optional<DynamicMeshInfo> info(std::string_view id) const = 0;
};

// A store with no renderer: meshes are kept and versioned but never drawn.
// For tests and headless tools; a running game gets the renderer's through
// Services::dynamic_meshes.
[[nodiscard]] std::unique_ptr<DynamicMeshes> make_headless_dynamic_meshes();

} // namespace engine::game
