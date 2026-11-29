#pragma once

#include <cstdint>

namespace engine::rhi {

// The push-constant budget the renderer's blocks are laid out against.
// Vulkan guarantees only maxPushConstantsSize >= 128; every driver the
// engine targets reports at least 256: NVIDIA, AMD, Intel and Mesa (lavapipe
// included) give 256, and MoltenVK gives 4096. Device selection rejects
// anything below this, and every push-constant block static_asserts it fits.
// A block that would outgrow it moves its per-material data into the
// material buffer, not into more push constants.
inline constexpr std::uint32_t required_push_constant_bytes = 256;

} // namespace engine::rhi
