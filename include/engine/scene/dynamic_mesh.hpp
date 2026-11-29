#pragma once

// Runtime-generated meshes (ROADMAP R23.2; design: docs/design/cozy-builder.md
// §4.4, user guide: docs/geometry.md).
//
// A game (or a remote tool, or a script) submits CPU geometry::MeshData to the
// DynamicMeshStore under a string id; entities show it with a DynamicMesh
// component naming that id. The store uploads new versions in the background
// through a staging ring with a per-frame byte budget; the previous version
// keeps drawing until the new one is resident, then the swap happens at a
// frame boundary and the old buffers are freed once no frame in flight uses
// them. Resolved DynamicMeshes get an ordinary MeshRenderer, so batching,
// shadows, motion vectors, culling, bounds and picking treat them like any
// other mesh.
//
// This header is graphics-API free (SDK stable set); the GPU side lives in
// the renderer and the frame loop.

#include <array>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <entt/entity/registry.hpp>
#include <glm/glm.hpp>
#include <nlohmann/json.hpp>

#include "engine/asset/mesh_types.hpp"
#include "engine/core/error.hpp"
#include "engine/geometry/mesh_data.hpp"
#include "engine/scene/components.hpp"

namespace engine::physics {
class PhysicsWorld;
}

namespace engine::scene {

// Collision built from the mesh (static bodies only, CLAUDE.md
// collider_mesh). The body's owner is the entity, so ray casts map back.
enum class DynamicCollider : std::uint8_t { none, mesh };

struct DynamicMesh {
    std::string mesh;          // id in the DynamicMeshStore
    // Optional generator spec (scene/geometry_spec.hpp). When set and the
    // store has no mesh under `mesh`, the spec is run and its output
    // submitted, so scene files regenerate what they show. Editing it
    // regenerates the mesh.
    nlohmann::json generator;
    Primitive material{};      // flat material: colour, metallic, roughness, emissive_nits, shader
    DynamicCollider collider = DynamicCollider::none;
};

// Engine bookkeeping of one DynamicMesh entity (not serialised, not part of
// the component a game sees): what its MeshRenderer and body were built
// from, so edits and new versions are picked up. Created on demand by
// resolve_dynamic_meshes and dynamic_mesh_collider_system; the codec resets
// it when the component is edited and removes it with the component.
struct DynamicMeshRuntime {
    std::uint64_t resolved_version = 0;
    std::uint64_t resolved_material = 0;
    std::uint64_t generated_hash = 0;
    std::uint64_t collider_version = 0;
    std::uint64_t collider_seen = 0;  // newest key seen while the body is older
    std::uint32_t collider_wait = 0;  // steps that key has held
    std::uint32_t body = 0xFFFFFFFFU; // physics body id, or none
};

// What the store knows about one mesh.
struct DynamicMeshInfo {
    std::string id;
    std::uint64_t version = 0;          // latest submitted
    std::uint64_t resident_version = 0; // drawn now (0: nothing yet)
    std::size_t vertices = 0;
    std::size_t triangles = 0;
    std::size_t bytes = 0;              // GPU bytes of the latest version
    asset::Aabb bounds{};
    std::uint64_t hash = 0;             // geometry::mesh_hash of the latest version
};

struct DynamicMeshStats {
    std::size_t meshes = 0;
    std::size_t pending_uploads = 0;
    std::size_t pending_bytes = 0;
    std::size_t uploaded_bytes_last_frame = 0;
    std::size_t resident_bytes = 0;
    std::size_t total_bytes = 0;        // latest versions of every mesh (Config::max_total_bytes)
};

class DynamicMeshStore {
public:
    struct Config {
        // Bytes copied to the GPU per frame at most (the staging ring holds
        // this much per frame in flight). Larger meshes upload over several
        // frames.
        std::size_t frame_byte_budget = std::size_t{8} << 20;
        std::uint32_t frames_in_flight = 2;
        std::size_t max_mesh_bytes = std::size_t{256} << 20;
        // All meshes' latest versions together (GPU bytes; the CPU copies are
        // the same size): a submit that would exceed it is refused.
        std::size_t max_total_bytes = std::size_t{1} << 30;
    };

    DynamicMeshStore();
    explicit DynamicMeshStore(const Config& config);
    DynamicMeshStore(DynamicMeshStore&&) noexcept;
    DynamicMeshStore& operator=(DynamicMeshStore&&) noexcept;
    ~DynamicMeshStore();

    // Stores `mesh` under `id` (validated: geometry::validate) and queues its
    // upload. Returns the new version (1, 2, ...). Ids are 1-128 printable
    // ASCII characters. An upload that has started is never dropped: it
    // finishes and is drawn, and the newest version queues behind it (one
    // queued version per id, the latest), so submitting every frame still
    // advances what is drawn, a frame or two behind.
    [[nodiscard]] std::expected<std::uint64_t, core::Error> submit(std::string_view id, geometry::MeshData mesh);

    // Replaces vertices [first, first + vertices.size()) of the latest
    // version, keeping the topology. Only the changed byte range is staged;
    // the rest is copied on the GPU from the previous version when that is
    // resident (else the whole mesh is uploaded).
    [[nodiscard]] std::expected<std::uint64_t, core::Error>
    update_vertices(std::string_view id, std::uint32_t first, std::span<const asset::Vertex> vertices);

    bool remove(std::string_view id);
    void clear();

    // The meshes at one moment, sharing their data (no copies): play mode
    // takes one at Play and restores it at Stop, so meshes a play session
    // added, changed or removed (from scripts too) are back as they were.
    struct Snapshot {
        std::vector<std::pair<std::string, std::shared_ptr<const geometry::MeshData>>> meshes;
    };
    [[nodiscard]] Snapshot snapshot() const;
    // Removes meshes the snapshot lacks and resubmits those that differ
    // from it (a new version each, uploaded like any other).
    void restore(const Snapshot& snapshot);

    [[nodiscard]] bool contains(std::string_view id) const;
    [[nodiscard]] const geometry::MeshData* mesh(std::string_view id) const; // latest version
    [[nodiscard]] std::optional<DynamicMeshInfo> info(std::string_view id) const;
    [[nodiscard]] std::vector<DynamicMeshInfo> list() const;
    [[nodiscard]] DynamicMeshStats stats() const;
    [[nodiscard]] const Config& config() const;

    // Implementation (GPU slots, upload queue): see src/scene/dynamic_mesh_store_impl.hpp.
    struct Impl;
    [[nodiscard]] Impl& impl() { return *impl_; }
    [[nodiscard]] const Impl& impl() const { return *impl_; }

private:
    // Stores an already validated version (submit and restore).
    std::uint64_t store_version(std::string_view id, std::shared_ptr<const geometry::MeshData> data);

    std::unique_ptr<Impl> impl_;
};

// Keeps the static mesh bodies of DynamicMesh components (collider = mesh)
// in step with their meshes and transforms: built from the latest CPU
// version (physics does not wait for the GPU upload), removed with the
// component or when the collider is turned off. The first body is built at
// once; after a change of mesh or world transform the old body stays until
// the new state has held for k_dynamic_collider_settle_steps, so a wall
// regenerated every frame while dragged costs one BVH build when it settles,
// not one per frame. Run before physics_system each step.
inline constexpr std::uint32_t k_dynamic_collider_settle_steps = 6; // 50 ms at 120 Hz
void dynamic_mesh_collider_system(entt::registry& registry, physics::PhysicsWorld& world,
                                  const DynamicMeshStore& store);

// True for a valid store id.
[[nodiscard]] bool valid_dynamic_mesh_id(std::string_view id);

} // namespace engine::scene
