#pragma once

// The decisions frame_deform.cpp makes for each deformed entity (#302),
// kept free of the device so tests can check them.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <span>
#include <vector>

namespace quat::app {

// The weights to upload for a mesh with `targets` targets: `weights`
// padded with zeros or cut to that count, non-finite ones zero. Writes into
// `out` (reused across entities, so the frame allocates nothing in steady
// state).
inline void morph_weights_for(std::span<const float> weights, std::uint32_t targets,
                              std::vector<float>& out) {
    out.assign(targets, 0.0F);
    for (std::size_t t = 0; t < out.size() && t < weights.size(); ++t) {
        out[t] = std::isfinite(weights[t]) ? weights[t] : 0.0F;
    }
}

// Whether the morph pass must run: the shape this frame or last differs from
// the base mesh. With every weight zero in both, the base vertices are the
// morphed ones and the previous positions too, so the draw uses the mesh.
[[nodiscard]] inline bool morph_needed(std::span<const float> now, std::span<const float> prev) {
    const auto zero = [](float w) { return w == 0.0F; };
    return !std::all_of(now.begin(), now.end(), zero) || !std::all_of(prev.begin(), prev.end(), zero);
}

// Erases the entries of `map` (values with a `used_frame`) that frame
// `frame` did not use: buffers of entities no longer drawn deformed.
template <typename Map>
void prune_unused(Map& map, std::uint64_t frame) {
    std::erase_if(map, [frame](const auto& kv) { return kv.second.used_frame != frame; });
}

} // namespace quat::app
