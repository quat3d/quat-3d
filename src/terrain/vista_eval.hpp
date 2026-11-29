#pragma once

// Private: evaluation of the vista refinement (include/engine/terrain/
// vista_synth.hpp) for the CPU generator.

#include <glm/glm.hpp>

#include "engine/terrain/vista_synth.hpp"
#include "engine/terrain/world_map.hpp"
#include "noise.hpp"

namespace engine::terrain::detail {

// A refined texel: height (m) and its analytic gradient (m / m), plus the
// world drainage the flow map starts from.
struct VistaTexel {
    float     height = 0.0F;
    glm::vec2 grad{0.0F};
    float     drainage = 0.0F;
};

// Pre-erosion height at world texel lattice index `g` (world_texel()).
[[nodiscard]] VistaTexel vista_height(const GradientNoise& noise, const VistaShape& shape,
                                      const WorldMap& world, glm::ivec2 g);

// The same at an arbitrary point: `gf` the (fractional) tile-lattice index,
// `local` its metres from the anchor (far-field lattices).
[[nodiscard]] VistaTexel vista_height_at(const GradientNoise& noise, const VistaShape& shape,
                                         const WorldMap& world, glm::vec2 gf, glm::vec2 local);

} // namespace engine::terrain::detail
