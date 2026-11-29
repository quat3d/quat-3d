// engine::game::DynamicMeshes over scene::DynamicMeshStore (R23.2 / G17.1):
// see engine/game/dynamic_meshes.hpp.

#include "engine/game/dynamic_meshes.hpp"

#include <memory>
#include <utility>

#include "engine/game/dynamic_meshes_store.hpp"
#include "engine/scene/dynamic_mesh.hpp"

namespace engine::game {

namespace {

// Forwards the stable calls to a store it does not own.
class StoreView final : public DynamicMeshes {
public:
    explicit StoreView(scene::DynamicMeshStore& store) : store_(&store) {}

    std::expected<std::uint64_t, core::Error> submit(std::string_view id, geometry::MeshData mesh) override {
        return store_->submit(id, std::move(mesh));
    }
    std::expected<std::uint64_t, core::Error> update_vertices(std::string_view id, std::uint32_t first,
                                                              std::span<const asset::Vertex> vertices) override {
        return store_->update_vertices(id, first, vertices);
    }
    bool remove(std::string_view id) override { return store_->remove(id); }
    bool contains(std::string_view id) const override { return store_->contains(id); }
    std::optional<DynamicMeshInfo> info(std::string_view id) const override {
        const std::optional<scene::DynamicMeshInfo> i = store_->info(id);
        if (!i) return std::nullopt;
        return DynamicMeshInfo{.version = i->version,
                               .resident_version = i->resident_version,
                               .vertices = i->vertices,
                               .triangles = i->triangles,
                               .bytes = i->bytes,
                               .bounds = i->bounds,
                               .hash = i->hash};
    }

private:
    scene::DynamicMeshStore* store_;
};

// Owns a store no renderer uploads from.
class Headless final : public DynamicMeshes {
public:
    std::expected<std::uint64_t, core::Error> submit(std::string_view id, geometry::MeshData mesh) override {
        return view_.submit(id, std::move(mesh));
    }
    std::expected<std::uint64_t, core::Error> update_vertices(std::string_view id, std::uint32_t first,
                                                              std::span<const asset::Vertex> vertices) override {
        return view_.update_vertices(id, first, vertices);
    }
    bool remove(std::string_view id) override { return view_.remove(id); }
    bool contains(std::string_view id) const override { return view_.contains(id); }
    std::optional<DynamicMeshInfo> info(std::string_view id) const override { return view_.info(id); }

private:
    scene::DynamicMeshStore store_;
    StoreView               view_{store_};
};

} // namespace

std::unique_ptr<DynamicMeshes> make_dynamic_meshes(scene::DynamicMeshStore& store) {
    return std::make_unique<StoreView>(store);
}

std::unique_ptr<DynamicMeshes> make_headless_dynamic_meshes() { return std::make_unique<Headless>(); }

} // namespace engine::game
