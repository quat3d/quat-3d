#pragma once

// Probe-spacing advice for the tier-0 GI (R15, #442). The radiance cache is
// only as good as the probes between a floor and its ceiling: with fewer
// than four rows of probes across the free height, irradiance falls off
// toward corners and wall tops faster than the probes resolve, and the cache
// reads up to 1.2 to 1.9 times the path-traced light (#442's measurements).
// Spacing stays a per-scene setting (the owner's decision on #442); this
// measures the free height at the camera from the frame's draws and says when
// the spacing leaves too few rows, once per spacing and scene, so the
// engine log names the setting to change.

#include <cstddef>
#include <optional>
#include <span>
#include <string>

#include <glm/glm.hpp>

#include "engine/renderer/draw_batching.hpp"

namespace engine::renderer {

// The rule of thumb: at least this many probe rows between floor and ceiling.
inline constexpr float k_gi_min_probe_rows = 4.0F;

struct GiSpacingAdvice {
    bool  measured = false;      // a floor below and a ceiling above the camera were found
    float free_height_m = 0.0F;  // ceiling's underside minus floor's top, at the camera column
    float rows = 0.0F;           // free_height_m / probe_spacing_m
    bool  too_coarse = false;    // measured and rows < k_gi_min_probe_rows
};

// The free height at `camera`'s column from the draws' world bounds: the
// highest top at or below the camera and the lowest underside at or above it,
// among boxes that cover the camera's x and z and are at least one probe
// spacing across in both (a floor, a ceiling: not a lamp or a pillar).
// Unmeasured (no warning) when either is missing: an open sky or terrain
// has no ceiling to measure against.
[[nodiscard]] GiSpacingAdvice gi_spacing_advice(std::span<const DrawItem> items,
                                                const glm::vec3& camera, float probe_spacing_m);

// Decides when to say so: once per probe spacing, when the spacing is too
// coarse for the free height at the camera. Re-measures when the spacing or
// the number of draws changes (a scene load, a setting change) and every
// k_recheck_frames otherwise, never per frame: the check is O(draws).
class GiSpacingMonitor {
public:
    static constexpr unsigned k_recheck_frames = 120;

    // The warning text the first time `probe_spacing_m` is found too coarse
    // for the free height at `camera`; nullopt otherwise.
    [[nodiscard]] std::optional<std::string> check(std::span<const DrawItem> items,
                                                   const glm::vec3& camera, float probe_spacing_m);

private:
    float       measured_spacing_ = 0.0F;
    std::size_t measured_draws_ = 0;
    unsigned    since_measured_ = 0;
    float       warned_spacing_ = 0.0F;
};

} // namespace engine::renderer
