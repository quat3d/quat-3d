#pragma once

// The boxes the frame hands the radiance cache for what it shades from the
// cache but the GI voxel scene does not hold (#572, #598): blended draws, the
// ocean's surface band and the precipitation volume. Probes within one
// spacing of one stay active (gi_probe_relocate.slang), so those read real
// directional irradiance in open air instead of black.

#include <cstddef>
#include <span>
#include <vector>

#include <glm/glm.hpp>

#include "engine/renderer/probe_volume.hpp"

namespace engine::renderer {

struct PrecipitationFrame;

// The distance from `point` to the box (0 inside it).
[[nodiscard]] float lit_box_distance(const GiLitBox& box, const glm::vec3& point);

// `candidates` cut to the `cap` boxes nearest `point` (ties and the order of
// the survivors keep the input order). `truncated` is set when boxes were
// dropped. The cache takes at most gi_max_lit_boxes; the nearest matter most
// since the camera sees them in the most detail and they are the ones whose
// absence shows as a black band.
[[nodiscard]] std::vector<GiLitBox> nearest_lit_boxes(std::span<const GiLitBox> candidates,
                                                      const glm::vec3& point, std::size_t cap,
                                                      bool* truncated = nullptr);

// The ocean's surface band: its elevation is sea_level plus or minus the
// waves' extent over the probe volume's XZ footprint (`volume_min` and
// `volume_max`, world metres). The surface is not a draw, so nothing else
// would keep the probes around it on.
[[nodiscard]] GiLitBox ocean_lit_box(float sea_level, float wave_extent_m,
                                     const glm::vec3& volume_min, const glm::vec3& volume_max);

// The two precipitation layers' boxes (the near and the far one, each
// camera-relative) for a frame that draws precipitation (intensity above 0);
// none otherwise.
[[nodiscard]] std::vector<GiLitBox> precipitation_lit_boxes(const PrecipitationFrame& frame);

} // namespace engine::renderer
