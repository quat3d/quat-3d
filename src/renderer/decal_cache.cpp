// See include/engine/renderer/decal_cache.hpp.

#include "engine/renderer/decal_cache.hpp"

namespace engine::renderer {

const DecalGpu* DecalGpuCache::get(std::uint32_t key, const glm::mat4& world, const DecalLook& look) {
    auto [it, fresh] = entries_.try_emplace(key);
    Entry& e = it->second;
    if (fresh || e.world != world || e.look != look) {
        e.world = world;
        e.look = look;
        e.gpu = make_decal_gpu(world, look);
        ++rebuilt_;
    } else {
        ++reused_;
    }
    e.seen = true;
    return e.gpu ? &*e.gpu : nullptr;
}

void DecalGpuCache::end_frame() {
    for (auto it = entries_.begin(); it != entries_.end();) {
        if (it->second.seen) {
            it->second.seen = false;
            ++it;
        } else {
            it = entries_.erase(it);
        }
    }
    rebuilt_ = 0;
    reused_ = 0;
}

} // namespace engine::renderer
