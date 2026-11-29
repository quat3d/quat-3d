#pragma once

// Engine-internal (not installed): the engine::game::DynamicMeshes a running
// application hands to modules, over the renderer's scene::DynamicMeshStore.
// See engine/game/dynamic_meshes.hpp.

#include <memory>

#include "engine/game/dynamic_meshes.hpp"

namespace engine::scene {
class DynamicMeshStore;
}

namespace engine::game {

// A non-owning view of `store`, which must outlive it. Exposes only the
// stable calls: never clear, snapshot or restore, which are the frame loop's
// and play mode's.
[[nodiscard]] std::unique_ptr<DynamicMeshes> make_dynamic_meshes(scene::DynamicMeshStore& store);

} // namespace engine::game
